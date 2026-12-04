#include "GraphicsInternal.h"
#include <set>
#include <nvapi.h>
#include <cstddef>

namespace OASIS {
    namespace {
        constexpr uint64_t TerritoryRayOwner=4u;
        using PtlasWrite=NVAPI_D3D12_BUILD_RAYTRACING_PARTITIONED_TLAS_OP_ARG_WRITE_INSTANCE;
        static_assert(sizeof(PtlasWrite)==104);
        static_assert(offsetof(PtlasWrite,accelerationStructure)==96);
        using PtlasUpdate=NVAPI_D3D12_BUILD_RAYTRACING_PARTITIONED_TLAS_OP_ARG_UPDATE_INSTANCE;
        static_assert(sizeof(PtlasUpdate)==16);
        static_assert(offsetof(PtlasUpdate,accelerationStructure)==8);
        NVAPI_D3D12_BUILD_RAYTRACING_PARTITIONED_TLAS_INDIRECT_INPUTS PtlasInputs(uint32_t capacity){
            NVAPI_D3D12_BUILD_RAYTRACING_PARTITIONED_TLAS_INDIRECT_INPUTS input{};
            input.flags=NVAPI_D3D12_RAYTRACING_PARTITIONED_TLAS_FLAG_FAST_TRACE;
            input.instanceCount=capacity;
            input.partitionCount=(capacity+255u)/256u;
            input.maxInstancePerPartitionCount=std::min(256u,capacity);
            input.maxInstanceInGlobalPartitionCount=0;
            return input;
        }
    }
    namespace {
        constexpr uint32_t RaySlotLimit=1u<<24,PartitionSize=256u;
        constexpr uint32_t PartitionBegin(uint32_t slot){return slot&~(PartitionSize-1u);}
        constexpr uint32_t PartitionEnd(uint32_t slot){return (slot+PartitionSize-1u)&~(PartitionSize-1u);}

        // A batch indexes free intervals by address (growth in place) and
        // length (new leases). Both indexes are updated when an interval splits.
        struct RayFreeRanges {
            std::map<uint32_t,uint32_t> byFirst;
            std::set<std::pair<uint32_t,uint32_t>> bySize;

            void Add(uint32_t first,uint32_t count){
                if(!count)return;
                uint32_t end=first+count;
                auto it=byFirst.lower_bound(first);
                if(it!=byFirst.begin()){
                    const auto prev=std::prev(it);
                    if(prev->first+prev->second>=first)it=prev;
                }
                while(it!=byFirst.end()&&it->first<=end){
                    first=std::min(first,it->first);
                    end=std::max(end,it->first+it->second);
                    bySize.erase({it->second,it->first});
                    it=byFirst.erase(it);
                }
                byFirst.emplace(first,end-first);
                bySize.emplace(end-first,first);
            }

            uint32_t Available(uint32_t first)const{
                auto it=byFirst.upper_bound(first);
                if(it==byFirst.begin())return 0;
                --it;
                const uint32_t end=it->first+it->second;
                return first<end?end-first:0u;
            }

            bool Take(uint32_t first,uint32_t count){
                if(!count)return true;
                if(Available(first)<count)return false;
                const auto it=std::prev(byFirst.upper_bound(first));
                const uint32_t begin=it->first,end=begin+it->second;
                bySize.erase({it->second,begin});
                byFirst.erase(it);
                Add(begin,first-begin);
                Add(first+count,end-first-count);
                return true;
            }

            uint32_t Best(uint32_t count)const{
                const auto it=bySize.lower_bound({count,0u});
                return it==bySize.end()?Invalid:it->second;
            }
        };
    }

    D3D12_RAYTRACING_ACCELERATION_STRUCTURE_PREBUILD_INFO Graphics::Impl::PtlasPrebuild(uint32_t capacity){
        auto input=PtlasInputs(capacity);
        NVAPI_D3D12_BUILD_RAYTRACING_PARTITIONED_TLAS_INDIRECT_PREBUILD_INFO result{};
        NVAPI_GET_BUILD_RAYTRACING_PARTITIONED_TLAS_INDIRECT_PREBUILD_INFO_PARAMS params{
            NVAPI_GET_BUILD_RAYTRACING_PARTITIONED_TLAS_INDIRECT_PREBUILD_INFO_PARAMS_VER,&input,&result};
        if(NvAPI_D3D12_GetRaytracingPartitionedTlasIndirectPrebuildInfo(device.Get(),&params)!=NVAPI_OK)
            Fail("NVAPI PTLAS prebuild failed");
        return {result.resultDataMaxSizeInBytes,result.scratchDataSizeInBytes,result.scratchDataSizeInBytes};
    }
    Graphics::Impl::PtlasDispatch Graphics::Impl::PreparePtlasDispatch(Frame& f,uint32_t writes,uint32_t updates){
        if(!writes&&!updates)return {};
        if(uint64_t(writes)+updates>f.ptlasCapacity)Fail("PTLAS operation capacity");
        struct Upload {uint32_t count{},pad{};NVAPI_D3D12_BUILD_RAYTRACING_PARTITIONED_TLAS_OP ops[2]{};};
        Upload upload{};
        const auto args=f.ptlasWriteArgs->GetGPUVirtualAddress();
        if(writes){
            auto& op=upload.ops[upload.count++];
            op.type=NVAPI_D3D12_BUILD_RAYTRACING_PARTITIONED_TLAS_OP_WRITE_INSTANCE;
            op.count=writes;op.data={args,sizeof(PtlasWrite)};
        }
        if(updates){
            auto& op=upload.ops[upload.count++];
            op.type=NVAPI_D3D12_BUILD_RAYTRACING_PARTITIONED_TLAS_OP_UPDATE_INSTANCE;
            const uint64_t offset=(uint64_t(writes)*sizeof(PtlasWrite)+15u)&~uint64_t(15u);
            op.count=updates;op.data={args+offset,sizeof(PtlasUpdate)};
        }
        const auto offset=Reserve(f,sizeof(Upload),alignof(Upload));
        std::memcpy(f.uploadGeneration->mapped+offset,&upload,sizeof(upload));
        const auto base=f.uploadGeneration->resource->GetGPUVirtualAddress()+offset;
        return {base+offsetof(Upload,count),base+offsetof(Upload,ops)};
    }
    void Graphics::Impl::BuildPtlas(Frame& f,ID3D12GraphicsCommandList7* list,bool update,const PtlasDispatch& dispatch){
        if(!dispatch.count)return;
        NVAPI_D3D12_BUILD_RAYTRACING_PARTITIONED_TLAS_INDIRECT_DESC desc{};
        desc.inputs=PtlasInputs(f.ptlasCapacity);
        desc.destAccelerationStructureData=f.tlas->GetGPUVirtualAddress();
        desc.srcAccelerationStructureData=update?desc.destAccelerationStructureData:0;
        desc.scratchAccelerationStructureData=f.scratch->GetGPUVirtualAddress();
        desc.indirectOpCount=dispatch.count;desc.indirectOps=dispatch.ops;
        NVAPI_BUILD_RAYTRACING_PARTITIONED_TLAS_INDIRECT_PARAMS params{
            NVAPI_BUILD_RAYTRACING_PARTITIONED_TLAS_INDIRECT_PARAMS_VER,&desc};
        if(NvAPI_D3D12_BuildRaytracingPartitionedTlasIndirect(list,&params)!=NVAPI_OK)
            Fail("NVAPI PTLAS build failed");
    }

    uint32_t Graphics::Impl::ReserveRaySlots(const RaySlotOwner& owner,uint32_t count){
        constexpr uint32_t limit=1u<<24;
        auto& lease=raySlotLeases[owner];
        if(count<=lease.capacity)return lease.first;
        if(count>limit)Fail("DXR InstanceID is 24 bits: ray slot capacity exceeded");
        // Keep stable ray IDs and the slot>>8 shader ABI, but allocate
        // hardware partitions to spatial/temporal cohorts, not arbitrary
        // neighbours in allocation order. Canopy has dense 4x4 ownership
        // pages: a 2x2 group of those pages is one locality cohort. Sparse
        // territorial layers can share a wider 16x16-cell cohort.
        // Neither size limits residence, visibility, or instances per cohort.
        constexpr uint32_t partitionSize=256u;
        const bool spatial=partitionedTlas&&(owner[0]==1u||owner[0]==TerritoryRayOwner);
        const uint32_t granularity=partitionedTlas&&!spatial?partitionSize:1u;
        const auto round=[&](uint32_t n){return std::min(limit,(n+granularity-1u)&~(granularity-1u));};
        const auto cohort=[](const RaySlotOwner& key){
            const int64_t width=key[0]==TerritoryRayOwner?Mg2TerritoryBlockCells:
                key[3]==uint64_t(ExpansionCanopyTileLayer)?2*ExpansionCanopyPageCells:16;
            const auto origin=[&](uint64_t value){
                const auto cell=static_cast<int64_t>(value);
                const auto remainder=cell%width;
                return cell-(remainder<0?remainder+width:remainder);
            };
            return std::array<int64_t,3>{origin(key[1]),origin(key[2]),static_cast<int64_t>(key[3])};
        };
        const auto target=spatial?cohort(owner):std::array<int64_t,3>{};
        const uint32_t wanted=round(std::min(limit,count+count/4u));
        std::vector<RaySlotLease> live;
        for(const auto& [key,span]:raySlotLeases){
            if(key==owner||!span.capacity)continue;
            if(spatial&&(key[0]!=owner[0]||cohort(key)!=target)){
                // Reserve the entire hardware partition against a foreign
                // cohort, even if its actual lease only occupies a few slots.
                const auto first=span.first&~(partitionSize-1u);
                const auto end=(span.first+span.capacity+partitionSize-1u)&~(partitionSize-1u);
                live.push_back({first,end-first});
            }else live.push_back(span);
        }
        std::sort(live.begin(),live.end(),[](auto a,auto b){return a.first<b.first;});
        auto find=[&](uint32_t capacity){
            uint32_t first=0,fallback=Invalid;
            for(auto used:live){
                if(used.first>=first&&used.first-first>=capacity){
                    if(!spatial)return first;
                    if(fallback==Invalid)fallback=first;
                    // A non-aligned gap edge can only belong to this cohort.
                    // Pack there before opening another hardware partition.
                    if(first%partitionSize)return first;
                    if(used.first%partitionSize)return used.first-capacity;
                }
                first=std::max(first,round(used.first+used.capacity));
            }
            if(limit-first>=capacity){
                if(!spatial||first%partitionSize||fallback==Invalid)return first;
            }
            return fallback;
        };
        // Prefer growing in place, with the same partition ownership rule.
        auto fits=[&](uint32_t first,uint32_t capacity){
            if(first%granularity||capacity>limit-first)return false;
            return std::ranges::none_of(live,[&](auto used){
                return first<used.first+used.capacity&&used.first<first+capacity;
            });
        };
        auto capacity=wanted;
        auto first=lease.capacity&&fits(lease.first,capacity)?lease.first:find(capacity);
        if(first==Invalid){
            capacity=round(count);
            first=lease.capacity&&fits(lease.first,capacity)?lease.first:find(capacity);
        }
        if(first==Invalid)Fail("DXR InstanceID is 24 bits: ray slot capacity exceeded");
        // Also validate the chosen gap after rounding foreign leases: no
        // partition may mix territorial cohorts or overlap a live slot.
        if(partitionedTlas&&!fits(first,capacity))Fail("A15 PTLAS spatial lease overlap");
        if(partitionedTlas&&lease.capacity&&first!=lease.first)++forestStatus.tracePtlasLeaseRelocations;
        lease={first,capacity};
        raySlotCount=std::max(raySlotCount,first+capacity);
        return first;
    }

    std::shared_ptr<const Graphics::Impl::TerritoryRayLayout> Graphics::Impl::PrepareTerritoryRayLayout(
        const std::shared_ptr<const ForestTerritoryInstances>& instances){
        if(residentTerritoryRayLayout&&residentTerritoryRayLayout->instances==instances)
            return residentTerritoryRayLayout;
        const auto ownerFor=[](GpuTileKey key){
            return RaySlotOwner{TerritoryRayOwner,uint64_t(key.x),uint64_t(key.z),uint64_t(uint32_t(key.layer))};
        };
        if(residentTerritoryRayLayout)
            for(const auto& old:residentTerritoryRayLayout->byKey)
                if(!instances||!instances->Tile(old.key))raySlotLeases.erase(ownerFor(old.key));
        if(!instances){
            residentTerritoryRayLayout.reset();
            return {};
        }

        const auto cohort=[](RaySlotOwner owner){
            for(size_t axis=1;axis<=2;++axis){
                const int64_t cell=static_cast<int64_t>(owner[axis]);
                const int64_t rest=cell%Mg2TerritoryBlockCells;
                owner[axis]=uint64_t(cell-(rest<0?rest+Mg2TerritoryBlockCells:rest));
            }
            return owner;
        };
        auto layout=std::make_shared<TerritoryRayLayout>();
        layout->instances=instances;
        layout->byKey.reserve(instances->tileCount);
        layout->bySlot.reserve(instances->tileCount);

        // Create the interval inventory at most once for this publication.
        // Ordinary leases keep their existing allocator and remain occupied.
        RayFreeRanges global;
        std::map<RaySlotOwner,RayFreeRanges> cohortFree;
        bool inventoried=false;
        const auto inventory=[&]{
            RayFreeRanges reserved;
            for(const auto& [owner,lease]:raySlotLeases){
                if(!lease.capacity)continue;
                const uint32_t begin=partitionedTlas?PartitionBegin(lease.first):lease.first;
                const uint32_t end=partitionedTlas?PartitionEnd(lease.first+lease.capacity):lease.first+lease.capacity;
                reserved.Add(begin,end-begin);
                if(partitionedTlas&&owner[0]==TerritoryRayOwner)
                    cohortFree[cohort(owner)].Add(begin,end-begin);
            }
            global.Add(0,RaySlotLimit);
            for(const auto& [first,count]:reserved.byFirst)
                if(!global.Take(first,count))Fail("DXR territory partition inventory");
            if(partitionedTlas)for(const auto& [owner,lease]:raySlotLeases)
                if(owner[0]==TerritoryRayOwner&&lease.capacity&&
                   !cohortFree.at(cohort(owner)).Take(lease.first,lease.capacity))
                    Fail("DXR territory lease inventory");
            inventoried=true;
        };
        uint32_t relative=0;
        instances->ForTiles([&](const GpuResidentTile& tile){
            const auto owner=ownerFor(tile.key);
            const uint32_t count=uint32_t(tile.objects.size());
            auto& lease=raySlotLeases[owner];
            if(count>lease.capacity){
                if(count>RaySlotLimit)Fail("DXR territory instance capacity");
                if(!inventoried)inventory();
                auto& local=partitionedTlas?cohortFree[cohort(owner)]:global;
                const auto grow=[&](uint32_t wanted){
                    if(!lease.capacity)return false;
                    const uint32_t end=lease.first+lease.capacity,delta=wanted-lease.capacity;
                    const uint32_t available=local.Available(end);
                    if(available<delta){
                        const uint32_t boundary=end+available;
                        if(!partitionedTlas||boundary%PartitionSize)return false;
                        const uint32_t extra=PartitionEnd(delta-available);
                        if(!global.Take(boundary,extra))return false;
                        local.Add(boundary,extra);
                    }
                    if(!local.Take(end,delta))Fail("DXR territory lease growth");
                    lease.capacity=wanted;
                    return true;
                };
                const auto allocate=[&](uint32_t wanted){
                    uint32_t first=local.Best(wanted);
                    if(first==Invalid&&partitionedTlas){
                        const auto reserved=PartitionEnd(wanted);
                        first=global.Best(reserved);
                        if(first!=Invalid){
                            if(!global.Take(first,reserved))Fail("DXR territory partition reservation");
                            local.Add(first,reserved);
                        }
                    }
                    if(first!=Invalid&&!local.Take(first,wanted))Fail("DXR territory slot reservation");
                    return first;
                };
                uint32_t wanted=std::min(RaySlotLimit,count+count/4u);
                if(!grow(wanted)&&!(wanted!=count&&grow(count))){
                    auto first=allocate(wanted);
                    if(first==Invalid&&wanted!=count){
                        wanted=count;
                        first=allocate(wanted);
                    }
                    if(first==Invalid)Fail("DXR territory stable slot address space exhausted");
                    if(lease.capacity){
                        local.Add(lease.first,lease.capacity);
                        if(partitionedTlas)++forestStatus.tracePtlasLeaseRelocations;
                    }
                    lease={first,wanted};
                }
                raySlotCount=std::max(raySlotCount,lease.first+lease.capacity);
            }
            layout->byKey.push_back({tile.key,lease.first,count,&tile});
            layout->bySlot.push_back({lease.first,count,relative,owner,0u,tile.topologyGeneration});
            relative+=count;
        });
        if(relative!=instances->count)Fail("DXR territory range coverage");
        std::sort(layout->byKey.begin(),layout->byKey.end(),
            [](const auto& a,const auto& b){return a.key<b.key;});
        std::ranges::sort(layout->bySlot,{},&RayMapSegment::compactFirst);
        residentTerritoryRayLayout=layout;
        return layout;
    }

    Graphics::Impl::RayFrameData Graphics::Impl::PrepareRayScene(
        Frame& f,const GpuSceneCache* tileCatalog,uint32_t frameSlot,bool campusVisible) {
        RayFrameData result;
        const auto* tiles=tileCatalog?&tileCatalog->ResidentTiles():nullptr;
        auto& rayTileAcks=result.acks;
        // Collect acknowledgements in the existing ordered route traversal.
        // Each frame slot retains its independent revision acknowledgement.
        const auto collectRayAck=[&](GpuTileKey key,const GpuResidentTile& tile){
            const auto& indices=tile.rayModifiedIndices[frameSlot];
            if(indices.empty())return;
            RayTileAck ack{};
            ack.key=key;
            ack.topologyGeneration=tile.topologyGeneration;
            ack.updates.reserve(indices.size());
            for(uint32_t index:indices){
                if(index>=tile.objects.size())
                    Fail("Resident tile ray update index out of range");
                ack.updates.emplace_back(index,tile.objects[index].revision);
            }
            rayTileAcks.push_back(std::move(ack));
        };


        auto ownerOf=[](const auto& bound){
            const auto* physical=PhysicalRayMetadata(bound.publication);
            return RaySlotOwner{2u,bound.publication.sourceOwner,
                physical?physical->sceneIdentity:0u,uint64_t(bound.publication.domain)};
        };
        std::set<RaySlotOwner> owners;
        const uint32_t staticCount=sceneCache.StaticCount();
        const uint32_t worldCount=staticCount+f.snapshotCount;
        if(partitionedTlas){
            if(staticCount)owners.insert({0,0,0,0});
            if(f.snapshotCount)owners.insert({3,0,0,0});
        }else if(worldCount)owners.insert({0,0,0,0});
        if(tiles)for(const auto& [key,tile]:*tiles)
            owners.insert({1,uint64_t(key.x),uint64_t(key.z),uint64_t(uint32_t(key.layer))});
        for(const auto& bound:meshDomain->Bindings())
            if(PhysicalRayMetadata(bound.publication))owners.insert(ownerOf(bound));
        for(auto it=raySlotLeases.begin();it!=raySlotLeases.end()&&it->first[0]<TerritoryRayOwner;){
            if(!owners.contains(it->first))it=raySlotLeases.erase(it);
            else ++it;
        }
        auto& ordinary=f.nextOrdinaryRayRanges;
        ordinary.clear();
        const auto addSegment=[&](uint32_t first,uint32_t count,uint32_t render,
                const RaySlotOwner& owner,uint32_t sourceFirst=0u,uint64_t topology=0u){
            if(count)ordinary.push_back({first,count,render,owner,sourceFirst,topology});
        };
        const bool forestChanged=f.forestRaster!=f.forestTlas||f.forestRayReset;
        const uint32_t lodRayMask=(prismSceneMask&16u)?(prismSceneMask&15u):15u;
        const uint32_t maskDelta=forestTerritory?(f.lodRayMask^lodRayMask):0u;
        const auto maskChanged=[&](uint32_t flags){return (maskDelta&OASIS_PRISM_CATEGORY(flags))!=0u;};
        const auto dynamicDirty=[&](uint32_t mesh,uint32_t flags){
            if(!partitionedTlas||!(flags&DeformedObject)||(flags&NoRayTracing)||mesh>=meshDynamicIndex.size())return false;
            const auto index=meshDynamicIndex[mesh];
            return std::ranges::find(f.blasWork.Active(),index)!=f.blasWork.Active().end();
        };
        const auto addForestDirty=[&](uint32_t slot,bool addressOnly=false){
            ++forestStatus.traceForestRayDirty;
            result.forestAddressesChanged=true;
            auto& ranges=addressOnly?result.blasDirty:result.cpuDirty;
            if(!ranges.empty()&&ranges.back().first+ranges.back().count==slot)
                ++ranges.back().count;
            else ranges.push_back({slot,1u});
        };
        uint32_t firstStatic=0,firstMoving=0;
        if(worldCount){
            if(partitionedTlas){
                if(staticCount){
                    firstStatic=ReserveRaySlots({0,0,0,0},staticCount);
                    addSegment(firstStatic,staticCount,0u,{0,0,0,0});
                }
                if(f.snapshotCount){
                    firstMoving=ReserveRaySlots({3,0,0,0},f.snapshotCount);
                    addSegment(firstMoving,f.snapshotCount,staticCount,{3,0,0,0});
                }
            }else{
                firstStatic=ReserveRaySlots({0,0,0,0},worldCount);
                firstMoving=firstStatic+staticCount;
                addSegment(firstStatic,worldCount,0u,{0,0,0,0});
            }
            const auto slotFor=[&](uint32_t i){return i<staticCount?firstStatic+i:firstMoving+i-staticCount;};
            const bool dynamicWork=partitionedTlas&&!f.blasWork.Empty();
            const bool staticWork=dynamicWork&&std::ranges::any_of(staticDeformedRtMeshes,[&](uint32_t index){
                return std::ranges::find(f.blasWork.Active(),index)!=f.blasWork.Active().end();
            });
            if(f.forestRayReset||dynamicWork||maskDelta){
                const auto statics=sceneCache.StaticInstances();
                const uint32_t start=(f.forestRayReset||staticWork||maskDelta)?0u:staticCount;
                for(uint32_t i=start;i<worldCount;++i){
                    const auto& object=i<statics.size()?statics[i]:f.objects[i-statics.size()];
                    if(f.forestRayReset)addForestDirty(slotFor(i));
                    if(maskChanged(object.flags)||dynamicDirty(object.mesh,object.flags))
                        result.cpuDirty.push_back({slotFor(i),1u});
                }
            }
        }
        uint32_t tileFirst=worldCount;
        if(tiles)for(const auto& [key,tile]:*tiles){
            const uint32_t count=uint32_t(tile.objects.size());
            if(campusVisible||key.layer<64)collectRayAck(key,tile);
            if(count&&(campusVisible||key.layer<64)){
                const RaySlotOwner owner{1,uint64_t(key.x),uint64_t(key.z),uint64_t(uint32_t(key.layer))};
                const uint32_t first=ReserveRaySlots(owner,count);
                addSegment(first,count,tileFirst,owner,0u,tile.topologyGeneration);
                if(f.forestRayReset)addForestDirty(first);
                if(f.forestRayReset&&count>1u){
                    // Reset is exceptional: retain the full existing rebuild.
                    forestStatus.traceForestRayDirty+=count-1u;
                    result.cpuDirty.push_back({first+1u,count-1u});
                }
                const bool tileBlasWork=partitionedTlas&&!f.blasWork.Empty()&&
                    std::ranges::any_of(tile.deformableMeshes,[&](const auto& use){
                        const auto mesh=use.first;
                        return use.second.ray&&mesh<meshDynamicIndex.size()&&
                            std::ranges::find(f.blasWork.Active(),meshDynamicIndex[mesh])!=f.blasWork.Active().end();
                    });
                // Existing tile usage metadata identifies relevant meshes without
                // a per-instance walk of the entire immutable forest.
                if(tileBlasWork||maskDelta)for(uint32_t i=0;i<count;++i){
                    const auto& object=tile.objects[i];
                    if(object.enabled&&(maskChanged(object.flags)||dynamicDirty(object.mesh,object.flags)))
                        result.cpuDirty.push_back({first+i,1u});
                }
            }
            tileFirst+=count;
        }
        const uint32_t territoryBase=tileFirst;
        const auto layout=PrepareTerritoryRayLayout(f.territoryRaster);
        const auto& oldLayout=f.committedTerritoryRayLayout;
        const auto ranges=[](const std::shared_ptr<const TerritoryRayLayout>& value){
            return value?std::span<const TerritoryRayLayout::Range>(value->byKey):
                std::span<const TerritoryRayLayout::Range>{};
        };
        const auto nextTerritory=ranges(layout),oldTerritory=ranges(oldLayout);
        if(uint64_t(territoryBase)+(layout?layout->instances->count:0u)!=f.cpuCount)
            Fail("DXR resident source ranges");
        const auto dirtyTerritory=[&](const TerritoryRayLayout::Range& range){
            result.cpuDirty.push_back({range.slot,range.count});
            result.forestAddressesChanged=true;
            forestStatus.traceForestRayDirty+=range.count;
        };
        // Compare against this frame slot's actual committed addresses.
        // In particular, the old span may have no counterpart in the new cut
        // or may have been reused at the same render ordinal by another tile.
        if(layout!=oldLayout){
            size_t priorIndex=0,nextIndex=0;
            while(priorIndex<oldTerritory.size()||nextIndex<nextTerritory.size()){
                if(nextIndex==nextTerritory.size()||
                   (priorIndex<oldTerritory.size()&&oldTerritory[priorIndex].key<nextTerritory[nextIndex].key)){
                    dirtyTerritory(oldTerritory[priorIndex++]);
                }else if(priorIndex==oldTerritory.size()||nextTerritory[nextIndex].key<oldTerritory[priorIndex].key){
                    dirtyTerritory(nextTerritory[nextIndex++]);
                }else{
                    const auto& prior=oldTerritory[priorIndex++];
                    const auto& next=nextTerritory[nextIndex++];
                    if(prior.slot!=next.slot||prior.tile!=next.tile){
                        dirtyTerritory(next);
                        if(prior.slot!=next.slot||prior.count>next.count)dirtyTerritory(prior);
                    }
                }
            }
        }
        const auto territorySlot=[](const ForestTerritoryInstances* instances,
                std::span<const TerritoryRayLayout::Range> ranges,const Mg2InstanceRoute& route){
            if(!instances)return Invalid;
            const uint64_t identity=uint64_t(route[0])|(uint64_t(route[1])<<32u);
            uint32_t index=0;
            const auto* tile=instances->Find(identity,index);
            if(!tile)return Invalid;
            const auto& object=tile->objects[index];
            if(!object.enabled||object.mesh!=(route[2]&Mg2MeshKeyMask)||
               (object.flags&(NoRayTracing|DeformedObject|AlphaBlendObject)))return Invalid;
            const auto range=std::lower_bound(ranges.begin(),ranges.end(),tile->key,
                [](const auto& candidate,const auto& key){return candidate.key<key;});
            return range!=ranges.end()&&range->key==tile->key&&index<range->count?range->slot+index:Invalid;
        };
        const auto residentSlot=[&](const Mg2InstanceRoute& route){
            if(route[2]&Mg2TerritoryKeyBit)return territorySlot(f.territoryRaster.get(),nextTerritory,route);
            if(!tileCatalog||!(route[2]&Mg2ResidentKeyBit))return Invalid;
            const uint64_t identity=uint64_t(route[0])|(uint64_t(route[1])<<32u);
            uint32_t index=0;
            const auto* tile=tileCatalog->FindResidentOwner(identity,index);
            if(!tile||(!campusVisible&&tile->key.layer>=64))return Invalid;
            const auto& object=tile->objects[index];
            if(!object.enabled||object.mesh!=(route[2]&Mg2MeshKeyMask)||
               (object.flags&(NoRayTracing|DeformedObject|AlphaBlendObject)))return Invalid;
            const auto& key=tile->key;
            const auto lease=raySlotLeases.find({1,uint64_t(key.x),uint64_t(key.z),uint64_t(uint32_t(key.layer))});
            if(lease==raySlotLeases.end()||index>=lease->second.capacity)return Invalid;
            return lease->second.first+index;
        };
        if(forestChanged&&!f.forestRayReset){
            std::vector<ForestGeneration::RayChange> fallback;
            std::span<const ForestGeneration::RayChange> changes;
            const auto previous=f.forestTlas?f.forestTlas->serial:0u;
            if(f.forestRaster&&f.forestRaster->rayChangeBase==previous)
                changes=f.forestRaster->rayChanges;
            else{
                // A frame slot can skip a publication. Compare its actual
                // retained generation, not a guessed one-generation delta.
                ForestGeneration::DiffRayRoutes(f.forestTlas.get(),f.forestRaster.get(),fallback);
                changes=fallback;
            }
            const auto statics=sceneCache.StaticInstances();
            for(const auto& change:changes){
                ++forestStatus.traceForestRayCompared;
                const auto& route=change.key;
                uint32_t slot=Invalid;
                if(route[2]&(Mg2ResidentKeyBit|Mg2TerritoryKeyBit))slot=residentSlot(route);
                else if(route[0]<worldCount){
                    const auto i=route[0];
                    const auto& object=i<statics.size()?statics[i]:f.objects[i-statics.size()];
                    if(object.id==route[1]&&object.mesh==route[2]&&
                       !(object.flags&(NoRayTracing|DeformedObject|AlphaBlendObject)))
                        slot=i<staticCount?firstStatic+i:firstMoving+i-staticCount;
                }
                if(route[2]&Mg2TerritoryKeyBit){
                    const auto oldSlot=territorySlot(f.territoryTlas.get(),oldTerritory,route);
                    if(oldSlot!=Invalid&&oldSlot!=slot)addForestDirty(oldSlot);
                }
                if(slot!=Invalid)addForestDirty(slot,partitionedTlas&&f.tlasBuilt&&change.addressOnly);
            }
        }
        if(forestChanged&&mg2Diagnostic&&f.forestRaster&&f.forestRaster->backend!=Mg2RayBackend::Standard)
            for(const auto& route:f.forestRaster->instanceRoutes){
                const auto slot=residentSlot(route);
                if(slot!=Invalid){
                    const auto& owner=f.forestRaster->geometryOwner?*f.forestRaster->geometryOwner:*f.forestRaster;
                    if(route[3]>=owner.blasEntries.size()||!owner.blasEntries[route[3]])continue;
                    const auto& address=owner.blasEntries[route[3]]->slot;
                    if(!address)continue;
                    result.forestProofSlot=slot;
                    result.forestProofAddressBuffer=address.buffer.Get();
                    result.forestProofAddressOffset=address.offset;
                    break;
                }
            }
        rayPublicationScratch.clear();rayPublicationRanges.clear();
        rayPublicationScratch.reserve(meshDomain->Bindings().size());
        rayPublicationRanges.reserve(meshDomain->Bindings().size());
        for(const auto& bound:meshDomain->Bindings()){
            const auto* physical=PhysicalRayMetadata(bound.publication);
            uint32_t physicalFirst=0,physicalCount=0;
            if(bound.publication.FindGroup(GpuMeshPublicationGroupId::PhysicsVisual)){
                if(!physical)Fail("Physical ray publication missing physical range metadata");
                const auto* source=bound.publication.Find(GpuMeshPublicationAbi::PhysicsInstances);
                if(physical->physicalCount&&(!source||
                    physical->sourceFirst>source->bytes/sizeof(GpuInstance)||
                    physical->physicalCount>source->bytes/sizeof(GpuInstance)-physical->sourceFirst))
                    Fail("Physical ray publication source range exceeds its storage");
                physicalFirst=physical->sourceFirst;physicalCount=physical->physicalCount;
            }
            if(physicalFirst>bound.capacity||physicalCount>bound.capacity-physicalFirst)
                Fail("Physical ray publication exceeds raster instance range");
            const auto owner=ownerOf(bound);
            const uint32_t compactFirst=physicalCount?ReserveRaySlots(owner,physicalCount):0u;
            addSegment(compactFirst,physicalCount,bound.base+physicalFirst,owner,physicalFirst);
            if(physicalCount&&(maskDelta||(partitionedTlas&&!f.blasWork.Empty())))
                result.cpuDirty.push_back({compactFirst,physicalCount});
            rayPublicationRanges.push_back({
                compactFirst,physicalCount,physicalCount?bound.base+physicalFirst:0u});


            uint64_t rayRevision=0;
            if(physicalCount){
                if(!physical->rayRevision)Fail("Physical ray publication missing revision");
                rayRevision=physical->rayRevision;
            }
            const uint64_t sourceOwner=physicalCount?bound.publication.sourceOwner:0;
            const uint64_t sceneIdentity=physicalCount&&physical?physical->sceneIdentity:0;
            rayPublicationScratch.push_back({rayRevision,sourceOwner,sceneIdentity,
                compactFirst,physicalCount,physicalFirst});
        }
        f.rayInstanceCount=raySlotCount;
        EnsureFrameInstanceCapacity(f,f.rayInstanceCount);
        const auto priorMapCapacity=f.rayMapCapacity;
        if(f.rayInstanceCount)EnsureRayInstanceMap(f,f.rayInstanceCount);

        auto& map=f.rayMapSegments;
        const bool ordinaryChanged=ordinary!=f.ordinaryRayRanges;
        if(ordinaryChanged||layout!=f.territoryRayLayout||
           (layout&&territoryBase!=f.territoryRayBase)||f.rayMapSlots!=f.rayInstanceCount||
           priorMapCapacity!=f.rayMapCapacity){
            // The territory already has a slot order and relative ordinals.
            auto& ordered=f.orderedOrdinaryRayRanges;
            if(ordinaryChanged){
                ordered.assign(ordinary.begin(),ordinary.end());
                std::ranges::sort(ordered,{},&RayMapSegment::compactFirst);
            }
            const auto derived=layout?std::span<const RayMapSegment>(layout->bySlot):
                std::span<const RayMapSegment>{};
            map.clear();
            uint32_t end=0;
            const auto append=[&](const RayMapSegment& segment){
                if(segment.compactFirst<end)Fail("Overlapping DXR ray ranges");
                if(segment.compactFirst>end)map.push_back({end,segment.compactFirst-end,Invalid});
                map.push_back(segment);
                end=segment.compactFirst+segment.count;
            };
            size_t a=0,b=0;
            while(a<ordered.size()||b<derived.size()){
                if(b==derived.size()||(a<ordered.size()&&ordered[a].compactFirst<derived[b].compactFirst))
                    append(ordered[a++]);
                else{
                    auto segment=derived[b++];
                    segment.renderFirst+=territoryBase;
                    append(segment);
                }
            }
            if(end<f.rayInstanceCount)map.push_back({end,f.rayInstanceCount-end,Invalid});
            f.dirtyRayMapSegments.clear();
            f.rayBindingDirty.clear();
            const auto& committed=f.committedRayMapSegments;
            const auto overlapsCut=[&](uint32_t first,uint32_t count){
                return cutStaticFirst<cutStaticCount&&first!=Invalid&&
                    first<cutStaticCount&&uint64_t(first)+count>cutStaticFirst;
            };
            size_t oldIndex=0;
            for(const auto& segment:map){
                const uint32_t finish=segment.compactFirst+segment.count;
                uint32_t first=segment.compactFirst;
                while(first<finish){
                    while(oldIndex<committed.size()&&
                          committed[oldIndex].compactFirst+committed[oldIndex].count<=first)++oldIndex;
                    const auto* prior=oldIndex<committed.size()?&committed[oldIndex]:nullptr;
                    uint32_t next=finish;
                    const uint32_t currentOffset=first-segment.compactFirst;
                    const uint32_t render=segment.renderFirst==Invalid?Invalid:segment.renderFirst+currentOffset;
                    uint32_t oldRender=Invalid;
                    bool sameBinding=false;
                    if(prior&&first>=prior->compactFirst){
                        next=std::min(next,prior->compactFirst+prior->count);
                        const uint32_t oldOffset=first-prior->compactFirst;
                        oldRender=prior->renderFirst==Invalid?Invalid:prior->renderFirst+oldOffset;
                        sameBinding=(oldRender==Invalid&&render==Invalid)||
                            (oldRender!=Invalid&&render!=Invalid&&prior->owner==segment.owner&&
                             prior->topology==segment.topology&&
                             prior->sourceFirst+oldOffset==segment.sourceFirst+currentOffset);
                    }else if(prior)next=std::min(next,prior->compactFirst);
                    const uint32_t count=next-first;
                    const bool mappingChanged=oldRender!=render||!prior||first<prior->compactFirst;
                    if(mappingChanged)f.dirtyRayMapSegments.push_back({first,count,render});
                    // BASALT's static cut mask depends on the render ordinal.
                    if(!sameBinding||(mappingChanged&&(overlapsCut(render,count)||overlapsCut(oldRender,count))))
                        f.rayBindingDirty.push_back({first,count});
                    first=next;
                }
            }
            f.rayMapCommitPending=true;
            f.territoryRayLayout=layout;
            f.territoryRayBase=territoryBase;
            f.rayMapSlots=f.rayInstanceCount;
        }
        f.rayMapBuild=!f.dirtyRayMapSegments.empty();

        rayScene.StageTiles(frameSlot,f.snapshotCount,tileCatalog,campusVisible);
        rayScene.StagePublications(frameSlot,rayPublicationScratch);
        if(!f.blasWork.Empty())rayScene.MarkGeometryDirty(frameSlot);
        result.cpuDirty.insert(result.cpuDirty.end(),f.rayBindingDirty.begin(),f.rayBindingDirty.end());
        const auto pending=rayScene.PendingCpu(frameSlot);
        if(!pending.empty())for(const auto& segment:ordinary){
            if(segment.renderFirst>=f.cpuCount)continue;
            auto it=std::lower_bound(pending.begin(),pending.end(),segment.renderFirst,
                [](auto range,uint32_t first){return range.first+range.count<=first;});
            for(;it!=pending.end()&&it->first<segment.renderFirst+segment.count;++it){
                const uint32_t first=std::max(it->first,segment.renderFirst);
                const uint32_t end=std::min(it->first+it->count,segment.renderFirst+segment.count);
                result.cpuDirty.push_back({segment.compactFirst+(first-segment.renderFirst),end-first});
            }
        }
        f.ordinaryRayRanges.swap(ordinary);
        for(uint32_t index:rayScene.PendingPublications(frameSlot)){
            const auto& range=rayPublicationRanges[index];
            if(range.count)result.cpuDirty.push_back({range.compactFirst,range.count});
        }
        // Build each descriptor at most once, even if content and mapping both changed.
        auto merge=[](auto& dirty){
            std::sort(dirty.begin(),dirty.end(),[](auto a,auto b){return a.first<b.first;});
            size_t written=0;
            for(const auto range:dirty){
                if(written&&dirty[written-1].first+dirty[written-1].count>=range.first){
                    auto& previous=dirty[written-1];
                    previous.count=std::max(previous.count,range.first+range.count-previous.first);
                }else dirty[written++]=range;
            }
            dirty.resize(written);
        };
        auto& dirty=result.cpuDirty;
        merge(dirty);
        if(!f.tlasBuilt&&f.rayInstanceCount){
            dirty={{0u,f.rayInstanceCount}};result.blasDirty.clear();
        }else if(!result.blasDirty.empty()){
            // WRITE_INSTANCE takes precedence over UPDATE_INSTANCE. A slot
            // must never occur in both operations in the same PTLAS build.
            merge(result.blasDirty);
            std::vector<GpuRayDirtyRange> only;
            size_t i=0;
            for(auto range:result.blasDirty){
                uint32_t first=range.first;
                const uint32_t end=first+range.count;
                while(i<dirty.size()&&dirty[i].first+dirty[i].count<=first)++i;
                for(size_t j=i;j<dirty.size()&&dirty[j].first<end;++j){
                    if(dirty[j].first>first)only.push_back({first,dirty[j].first-first});
                    first=std::max(first,dirty[j].first+dirty[j].count);
                    if(first>=end)break;
                }
                if(first<end)only.push_back({first,end-first});
            }
            result.blasDirty=std::move(only);
        }
        if(partitionedTlas){
            // Count the union of dirty hardware partitions, without a bitset
            // proportional to world capacity or any GPU synchronization.
            size_t w=0,u=0;
            uint32_t last=0,count=0;
            while(w<dirty.size()||u<result.blasDirty.size()){
                const bool write=u==result.blasDirty.size()||
                    (w<dirty.size()&&dirty[w].first<=result.blasDirty[u].first);
                const auto range=write?dirty[w++]:result.blasDirty[u++];
                if(!range.count)continue;
                const uint32_t begin=range.first/256u,end=(range.first+range.count-1u)/256u+1u;
                if(end>last)count+=end-std::max(last,begin);
                last=std::max(last,end);
            }
            forestStatus.tracePtlasDirtyPartitions=count;
        }
        result.dirty=!result.cpuDirty.empty()||!result.blasDirty.empty()||
            (!partitionedTlas&&rayScene.GeometryDirty(frameSlot));
        return result;
    }
}
