#include "ForestRenderer.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <limits>

namespace OASIS::Forest {
namespace {
// NVIDIA vk_lod_clusters docs/blas_caching.md, docs/blas_sharing.md and
// scene_streaming.cpp at 5da505b45074243de8656f8f05ae63b64cec2211.
// Fully resident, rotationally invariant cuts of the cluster DAG are
// cached across frames. All instances compatible with a cut reuse its BLAS.
constexpr auto Build=VK_PIPELINE_STAGE_ACCELERATION_STRUCTURE_BUILD_BIT_KHR;
constexpr auto Read=VK_ACCESS_ACCELERATION_STRUCTURE_READ_BIT_KHR;
constexpr auto Write=VK_ACCESS_ACCELERATION_STRUCTURE_WRITE_BIT_KHR;
VkDeviceAddress Align(VkDeviceAddress a,VkDeviceSize alignment){
    if(!alignment)Fail("BLAS alignment unavailable");
    return (a+alignment-1)/alignment*alignment;
}
void Sync(VkCommandBuffer cmd,VkPipelineStageFlags src,VkPipelineStageFlags dst,VkAccessFlags from,VkAccessFlags to){
    VkMemoryBarrier m{VK_STRUCTURE_TYPE_MEMORY_BARRIER};m.srcAccessMask=from;m.dstAccessMask=to;
    vkCmdPipelineBarrier(cmd,src,dst,0,1,&m,0,nullptr,0,nullptr);
}
VkClusterAccelerationStructureInputInfoNV Input(VkClusterAccelerationStructureClustersBottomLevelInputNV& clusters){
    VkClusterAccelerationStructureInputInfoNV info{VK_STRUCTURE_TYPE_CLUSTER_ACCELERATION_STRUCTURE_INPUT_INFO_NV};
    info.maxAccelerationStructureCount=1;info.flags=VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT_KHR;
    info.opType=VK_CLUSTER_ACCELERATION_STRUCTURE_OP_TYPE_BUILD_CLUSTERS_BOTTOM_LEVEL_NV;
    info.opMode=VK_CLUSTER_ACCELERATION_STRUCTURE_OP_MODE_IMPLICIT_DESTINATIONS_NV;
    info.opInput.pClustersBottomLevel=&clusters;return info;
}
}
void Renderer::InitBlas(std::span<const Geometry> geos,std::span<const Group> groups,std::span<const Cluster> clusters){
    // ForestBake currently defines four species. Each tree's material
    // partitions are combined into one bottom-level AS per discrete cut.
    if(header_.speciesCount!=4)Fail("Forest BLAS species ABI");
    blasSpecies_.resize(header_.speciesCount);
    size_t maxRefs=0;VkDeviceSize maxScratch=0;
    for(uint32_t species=0;species<header_.speciesCount;++species){
        auto& sp=blasSpecies_[species];sp.first=uint32_t(blasVariants_.size());
        uint32_t depth=0;bool found=false;
        float lo[3]{1e30f,1e30f,1e30f},hi[3]{-1e30f,-1e30f,-1e30f};
        for(const auto& geo:geos)if(geo.species==species){
            found=true;
            for(int d=0;d<3;++d){lo[d]=std::min(lo[d],geo.center[d]-geo.radius);hi[d]=std::max(hi[d],geo.center[d]+geo.radius);}
            for(uint32_t g=geo.firstGroup;g<geo.firstGroup+geo.groupCount;++g){depth=std::max(depth,groups[g].depth);sp.groups.push_back(g);}
        }
        if(!found)Fail("BLAS species geometry missing");
        float radius2=0;
        for(int d=0;d<3;++d){const float e=(hi[d]-lo[d])*.5f;radius2+=e*e;}
        sp.sphere={(hi[0]+lo[0])*.5f,(hi[1]+lo[1])*.5f,(hi[2]+lo[2])*.5f,std::sqrt(radius2)};
        // A level cut is the actual DAG cut, not simply all clusters in
        // one depth. Retain terminal branches that stopped simplifying.
        // Coarse to fine; remove identical cuts.
        for(int level=int(depth)+1;level>=0;--level){
            BlasVariant v;v.species=species;v.level=uint32_t(level);
            for(const auto& geo:geos)if(geo.species==species){
                for(uint32_t g=geo.firstGroup;g<geo.firstGroup+geo.groupCount;++g){
                    const auto& group=groups[g];
                    if(group.depth<uint32_t(level)&&group.error!=std::numeric_limits<float>::max())continue;
                    bool used=false;
                    for(uint32_t j=0;j<group.clusterCount;++j){
                        const auto id=group.firstCluster+j;const auto& cluster=clusters[id];
                        if(cluster.refinedGroup!=Invalid){
                            const auto& generating=groups[cluster.refinedGroup];
                            if(generating.depth>=uint32_t(level)||generating.error==std::numeric_limits<float>::max())continue;
                            v.error=std::max(v.error,generating.error);
                        }
                        v.clusters.push_back(id);used=true;
                    }
                    if(used)v.groups.push_back(g);
                }
            }
            if(v.clusters.empty())Fail("Empty discrete cluster DAG cut");
            if(blasVariants_.size()>sp.first&&blasVariants_.back().clusters==v.clusters)continue;
            v.input={VK_STRUCTURE_TYPE_CLUSTER_ACCELERATION_STRUCTURE_CLUSTERS_BOTTOM_LEVEL_INPUT_NV};
            v.input.maxClusterCountPerAccelerationStructure=uint32_t(v.clusters.size());
            v.input.maxTotalClusterCount=uint32_t(v.clusters.size());
            auto input=Input(v.input);
            VkAccelerationStructureBuildSizesInfoKHR sizes{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR};
            clasGetSizes_(device_,&input,&sizes);
            if(!sizes.accelerationStructureSize)Fail("BLAS size query");
            v.storageBytes=sizes.accelerationStructureSize;
            maxRefs=std::max(maxRefs,v.clusters.size());maxScratch=std::max(maxScratch,sizes.buildScratchSize);
            blasVariants_.push_back(std::move(v));
        }
        sp.count=uint32_t(blasVariants_.size())-sp.first;
        if(!sp.count||blasVariants_.back().error!=0.f)Fail("BLAS reference cut missing");
        // All coarsest-cut groups have to be persistent at startup.
        for(auto g:blasVariants_[sp.first].groups)if(!residency_.Table()[g].Loaded())Fail("BLAS terminal cut not resident");
    }
    // NVIDIA BLAS Merging: one additional native BLAS per species. The
    // maximum sizing query covers every possible resident cut, not a chosen
    // number of distance levels. The actual references are filled at publish.
    for(uint32_t species=0;species<blasSpecies_.size();++species){
        auto& sp=blasSpecies_[species];if(sp.count<=1)continue;
        BlasVariant v;v.species=species;v.merged=true;
        uint32_t maximum=0;for(auto g:sp.groups)maximum+=groups[g].clusterCount;
        v.input={VK_STRUCTURE_TYPE_CLUSTER_ACCELERATION_STRUCTURE_CLUSTERS_BOTTOM_LEVEL_INPUT_NV};
        v.input.maxClusterCountPerAccelerationStructure=maximum;
        v.input.maxTotalClusterCount=maximum;
        auto input=Input(v.input);VkAccelerationStructureBuildSizesInfoKHR sizes{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR};
        clasGetSizes_(device_,&input,&sizes);
        if(!sizes.accelerationStructureSize)Fail("Merged BLAS size query");
        v.storageBytes=sizes.accelerationStructureSize;maxRefs=std::max(maxRefs,size_t(maximum));maxScratch=std::max(maxScratch,sizes.buildScratchSize);
        sp.mergedIndex=uint32_t(blasVariants_.size());blasVariants_.push_back(std::move(v));
    }
    VkPhysicalDeviceProperties props{};vkGetPhysicalDeviceProperties(xr_.PhysicalDevice(),&props);
    if(uint64_t(blasVariants_.size())*2+128>props.limits.maxMemoryAllocationCount)Fail("Forest BLAS allocation count");
    constexpr auto host=VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    constexpr auto local=VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
    constexpr auto address=VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;
    constexpr auto storage=VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
    constexpr auto buildInput=VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR;
    constexpr auto indirect=VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT;
    const auto count=VkDeviceSize(blasVariants_.size());
    blasInfos_=Create(count*sizeof(VkClusterAccelerationStructureBuildClustersBottomLevelInfoNV),address|storage|indirect|buildInput,host);
    blasRefs_=Create(VkDeviceSize(maxRefs)*sizeof(VkDeviceAddress),address|storage|buildInput|VK_BUFFER_USAGE_TRANSFER_DST_BIT,local);
    const auto tableUsage=address|storage|VK_BUFFER_USAGE_TRANSFER_DST_BIT|VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR;
    blasAddresses_=Create(count*sizeof(VkDeviceAddress),tableUsage,local);
    blasSizes_=Create(count*sizeof(uint32_t),tableUsage,local);
    blasScratch_=Create(std::max<VkDeviceSize>(1,maxScratch)+clasProps_.clusterScratchByteAlignment-1,address|storage,local);
    void* mapped{};Vk(vkMapMemory(device_,blasInfos_.memory,0,VK_WHOLE_SIZE,0,&mapped),"BLAS input map");
    blasInfoMap_=static_cast<VkClusterAccelerationStructureBuildClustersBottomLevelInfoNV*>(mapped);
    auto* infos=blasInfoMap_;
    for(uint32_t i=0;i<blasVariants_.size();++i){
        infos[i]={};infos[i].clusterReferencesCount=uint32_t(blasVariants_[i].clusters.size());
        infos[i].clusterReferencesStride=sizeof(VkDeviceAddress);infos[i].clusterReferences=blasRefs_.address;
    }
    // Mapped throughout the session; updated only after the prior frame fence.
    // Sphere and range per species, then variant metadata, then PTLAS bounds.
    buffers_[12]=Create((VkDeviceSize(blasSpecies_.size())*2+count)*16+VkDeviceSize(blasSpecies_.size())*sizeof(Bounds),storage,host);
    buffers_[13]=Create(VkDeviceSize(header_.instanceCount)*sizeof(uint32_t),storage|address,local);
    buffers_[14]=Create(VkDeviceSize(header_.speciesCount)*sizeof(uint32_t),storage|VK_BUFFER_USAGE_TRANSFER_DST_BIT|VK_BUFFER_USAGE_TRANSFER_SRC_BIT,local);
    mergeDemand_=Create(VkDeviceSize(header_.groupCount)*sizeof(uint32_t),storage|VK_BUFFER_USAGE_TRANSFER_DST_BIT|VK_BUFFER_USAGE_TRANSFER_SRC_BIT,local);
    Vk(vkMapMemory(device_,buffers_[12].memory,0,VK_WHOLE_SIZE,0,&mapped),"BLAS metadata map");
    blasMetaMap_=static_cast<uint32_t*>(mapped);
    for(uint32_t i=0;i<blasSpecies_.size();++i){
        const auto& sp=blasSpecies_[i];auto* p=blasMetaMap_+i*8;
        std::memcpy(p,&sp.sphere,16);p[4]=sp.first;p[5]=sp.count;p[6]=sp.mergedIndex;p[7]=0;
    }
    for(uint32_t i=0;i<blasVariants_.size();++i){
        const auto& v=blasVariants_[i];auto* p=blasMetaMap_+blasSpecies_.size()*8+i*4;
        p[0]=std::bit_cast<uint32_t>(v.error);p[1]=0;p[2]=v.level;p[3]=uint32_t(v.clusters.size());
    }
}
bool Renderer::RetireBlas(VkCommandBuffer cmd){
    bool changed=false;
    const auto& table=residency_.Table();
    for(uint32_t i=0;i<blasVariants_.size();++i){
        auto& v=blasVariants_[i];if(!v.storage.buffer)continue;
        if(std::all_of(v.groups.begin(),v.groups.end(),[&](uint32_t g){return table[g].Loaded();}))continue;
        // Called after the preceding render fence, before releasing the
        // corresponding CLAS. Future TLAS work must obey the same fence.
        blasAllocation_-=v.storage.allocated;--residentBlas_;if(v.merged)--residentMerged_;retiredBlas_.push_back(v.storage);v.storage={};
        auto& ready=blasMetaMap_[blasSpecies_.size()*8+i*4+1];
        changed|=ready!=0;
        ready=0;
        vkCmdFillBuffer(cmd,blasAddresses_.buffer,VkDeviceSize(i)*sizeof(VkDeviceAddress),sizeof(VkDeviceAddress),0);
        vkCmdFillBuffer(cmd,blasSizes_.buffer,VkDeviceSize(i)*sizeof(uint32_t),sizeof(uint32_t),0);
    }
    return changed;
}
void Renderer::RefreshMergedCuts(VkCommandBuffer cmd){
    // NVIDIA continuous merged cut, clamped by cone demand as well as
    // residency. Use the SAME open test on group and generating group.
    // CompleteDemand guarantees closure across the full DAG, including
    // groups with multiple parents. The persistent root cut is mandatory.
    const auto& table=residency_.Table();
    auto open=[&](uint32_t g){return table[g].Loaded()&&hitCut_[g]!=0u;};
    for(const auto& sp:blasSpecies_){
        if(sp.mergedIndex==Invalid)continue;
        auto& v=blasVariants_[sp.mergedIndex];
        std::vector<uint32_t> cut,used;float error=0.f;
        for(auto g:sp.groups){
            if(!open(g))continue;
            const auto& group=clasGroups_[g].group;bool included=false;
            for(uint32_t j=0;j<group.clusterCount;++j){
                uint32_t id=group.firstCluster+j;const auto& c=clasClusters_[id];
                if(c.refinedGroup!=Invalid){
                    if(open(c.refinedGroup))continue;
                    error=std::max(error,clasGroups_[c.refinedGroup].group.error);
                }
                cut.push_back(id);included=true;
            }
            if(included)used.push_back(g);
        }
        if(cut.empty())Fail("Merged BLAS empty resident DAG cut");
        if(v.storage.buffer&&v.clusters==cut)continue;
        // A changed cut gets a fresh address: incremental PTLAS assignments
        // detect it even if the former BLAS was used by the entire partition.
        if(v.storage.buffer){
            blasAllocation_-=v.storage.allocated;--residentBlas_;--residentMerged_;
            retiredBlas_.push_back(v.storage);v.storage={};
        }
        v.clusters=std::move(cut);v.groups=std::move(used);v.error=error;
        auto* meta=blasMetaMap_+blasSpecies_.size()*8+sp.mergedIndex*4;
        meta[0]=std::bit_cast<uint32_t>(error);meta[1]=0;meta[3]=uint32_t(v.clusters.size());
        blasInfoMap_[sp.mergedIndex].clusterReferencesCount=uint32_t(v.clusters.size());
    }
}
bool Renderer::PublishBlas(VkCommandBuffer cmd){
    RefreshMergedCuts(cmd);
    bool changed=false;
    const auto& table=residency_.Table();
    // CLAS addresses were produced by the NV build command, never estimated
    // on the CPU. Copy the requested address list entirely on-device.
    Sync(cmd,Build|VK_PIPELINE_STAGE_TRANSFER_BIT|VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,Write|VK_ACCESS_TRANSFER_WRITE_BIT|VK_ACCESS_SHADER_WRITE_BIT,VK_ACCESS_TRANSFER_READ_BIT|VK_ACCESS_TRANSFER_WRITE_BIT);
    for(uint32_t i=0;i<blasVariants_.size();++i){
        auto& v=blasVariants_[i];
        // Cached discrete cuts can be kept in memory while their selection
        // is disabled by cone demand. Never expose an incomplete cache cut.
        const bool allowed=std::all_of(v.groups.begin(),v.groups.end(),[&](uint32_t g){return table[g].Loaded()&&hitCut_[g]!=0u;});
        auto& ready=blasMetaMap_[blasSpecies_.size()*8+i*4+1];
        if(v.storage.buffer){
            const uint32_t next=allowed?1u:0u;
            changed|=ready!=next;
            ready=next;
            continue;
        }
        ready=0u;if(!allowed)continue;
        const auto& sp=blasSpecies_[v.species];
        // Highest-detail instances use the merged resident cut; no duplicate
        // finest discrete cache build. Keep its metadata as a classifier.
        if(!v.merged&&sp.mergedIndex!=Invalid&&i==sp.first+sp.count-1)continue;
        v.storage=Create(v.storageBytes+clasProps_.clusterBottomLevelByteAlignment-1,
            VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT|VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        blasAllocation_+=v.storage.allocated;++residentBlas_;++builtBlas_;if(v.merged){++residentMerged_;++builtMerged_;}
        std::vector<VkBufferCopy> copies;copies.reserve(v.clusters.size());
        for(uint32_t j=0;j<v.clusters.size();++j){
            const VkDeviceSize source=VkDeviceSize(v.clusters[j])*sizeof(VkDeviceAddress);
            const VkDeviceSize target=VkDeviceSize(j)*sizeof(VkDeviceAddress);
            if(!copies.empty()&&copies.back().srcOffset+copies.back().size==source&&copies.back().dstOffset+copies.back().size==target)
                copies.back().size+=sizeof(VkDeviceAddress);
            else copies.push_back({source,target,sizeof(VkDeviceAddress)});
        }
        vkCmdCopyBuffer(cmd,clasAddresses_.buffer,blasRefs_.buffer,uint32_t(copies.size()),copies.data());
        Sync(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,Build,VK_ACCESS_TRANSFER_WRITE_BIT,Read|Write|VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_INDIRECT_COMMAND_READ_BIT);
        VkClusterAccelerationStructureCommandsInfoNV info{VK_STRUCTURE_TYPE_CLUSTER_ACCELERATION_STRUCTURE_COMMANDS_INFO_NV};
        info.input=Input(v.input);info.scratchData=Align(blasScratch_.address,clasProps_.clusterScratchByteAlignment);
        info.dstImplicitData=Align(v.storage.address,clasProps_.clusterBottomLevelByteAlignment);
        constexpr auto stride=sizeof(VkClusterAccelerationStructureBuildClustersBottomLevelInfoNV);
        info.srcInfosArray={blasInfos_.address+VkDeviceSize(i)*stride,stride,stride};
        info.dstAddressesArray={blasAddresses_.address+VkDeviceSize(i)*sizeof(VkDeviceAddress),sizeof(VkDeviceAddress),sizeof(VkDeviceAddress)};
        info.dstSizesArray={blasSizes_.address+VkDeviceSize(i)*sizeof(uint32_t),sizeof(uint32_t),sizeof(uint32_t)};
        clasBuild_(cmd,&info);
        // Scratch and reference list are shared by consecutive builds.
        Sync(cmd,Build,Build|VK_PIPELINE_STAGE_TRANSFER_BIT,Read|Write|VK_ACCESS_SHADER_READ_BIT,
            Read|Write|VK_ACCESS_TRANSFER_WRITE_BIT|VK_ACCESS_TRANSFER_READ_BIT);
        blasMetaMap_[blasSpecies_.size()*8+i*4+1]=1;
        changed=true;
    }
    Sync(cmd,Build|VK_PIPELINE_STAGE_TRANSFER_BIT,Build|VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,Write|VK_ACCESS_TRANSFER_WRITE_BIT,Read|VK_ACCESS_SHADER_READ_BIT);
    for(const auto& sp:blasSpecies_)if(!blasVariants_[sp.first].storage.buffer||!blasMetaMap_[blasSpecies_.size()*8+sp.first*4+1])Fail("Persistent BLAS missing");
    return changed;
}
void Renderer::MarkBlasRequests(std::span<uint32_t> requests,std::span<const uint32_t> demand){
    for(uint32_t species=0;species<blasSpecies_.size();++species){
        const auto& sp=blasSpecies_[species];
        if(!demand[species])continue;
        const uint32_t desired=demand[species]-1;
        if(desired<sp.first||desired>=sp.first+sp.count)Fail("Invalid BLAS GPU demand");
        // All possible assigned cuts are no finer than the greatest request.
        // Preserve their CLAS and request the desired complete cut.
        for(uint32_t i=sp.first;i<=desired;++i)
            for(auto g:blasVariants_[i].groups)requests[g]=1;
    }
}
void Renderer::DestroyBlas(){
    for(auto& v:blasVariants_)Destroy(v.storage);
    if(blasMetaMap_)vkUnmapMemory(device_,buffers_[12].memory);
    if(blasInfoMap_)vkUnmapMemory(device_,blasInfos_.memory);
    Destroy(mergeDemand_);
    Destroy(blasInfos_);Destroy(blasRefs_);Destroy(blasAddresses_);Destroy(blasSizes_);Destroy(blasScratch_);
}
}
