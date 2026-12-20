#include "Mg2Gpu.h"
#include <cfloat>
#include <algorithm>
#include <cstring>
#include <cmath>
#include <cstdio>
#include <bit>
#include <cstddef>
#include <chrono>
#include <numeric>
#include <limits>
#include <stdexcept>
namespace OASIS::MG2 {
namespace {
const auto Read=D3D12_RESOURCE_STATES(D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE|D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
constexpr auto Uav=D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
constexpr auto As=D3D12_RESOURCE_STATE_RAYTRACING_ACCELERATION_STRUCTURE;
constexpr auto Dst=D3D12_RESOURCE_STATE_COPY_DEST;
constexpr auto Src=D3D12_RESOURCE_STATE_COPY_SOURCE;
const auto IndirectRead=D3D12_RESOURCE_STATES(D3D12_RESOURCE_STATE_INDIRECT_ARGUMENT|Read);
void Check(bool b,const char* why){if(!b)throw std::runtime_error(why);}
UINT64 Address(ID3D12Resource* p){Check(p!=nullptr,"mg2 missing resource");return p->GetGPUVirtualAddress();}
ComPtr<ID3D12Resource> Buffer(ID3D12Device* device,uint64_t bytes,D3D12_RESOURCE_STATES state,
    D3D12_HEAP_TYPE type=D3D12_HEAP_TYPE_DEFAULT,bool writable=false){
    D3D12_HEAP_PROPERTIES heap{};heap.Type=type;heap.CreationNodeMask=heap.VisibleNodeMask=1;
    D3D12_RESOURCE_DESC d{};d.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;d.Width=std::max<uint64_t>(bytes,256);
    d.Height=1;d.DepthOrArraySize=d.MipLevels=1;d.SampleDesc.Count=1;d.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    if(writable)d.Flags=D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
    ComPtr<ID3D12Resource> result;Hr(device->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&d,state,nullptr,
        IID_PPV_ARGS(&result)),"MG2 buffer");return result;
}
void State(ID3D12GraphicsCommandList4* l,ID3D12Resource* p,D3D12_RESOURCE_STATES a,D3D12_RESOURCE_STATES b){
    if(a==b)return;
    D3D12_RESOURCE_BARRIER bar{};bar.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    bar.Transition={p,D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,a,b};l->ResourceBarrier(1,&bar);
}
void Order(ID3D12GraphicsCommandList4* l){
    D3D12_RESOURCE_BARRIER bar{};bar.Type=D3D12_RESOURCE_BARRIER_TYPE_UAV;bar.UAV.pResource=nullptr;l->ResourceBarrier(1,&bar);
}
ComPtr<ID3D12Resource> Upload(ID3D12Device* device,const void* data,size_t bytes){
    Check(bytes!=0,"mg2 empty upload");
    auto out=Buffer(device,bytes,D3D12_RESOURCE_STATE_GENERIC_READ,D3D12_HEAP_TYPE_UPLOAD);
    void* p{};D3D12_RANGE noRead{};Hr(out->Map(0,&noRead,&p),"mg2 upload map");
    if(data)std::memcpy(p,data,bytes);else std::memset(p,0,bytes);
    D3D12_RANGE written{0,bytes};out->Unmap(0,&written);return out;
}
void Copy(ID3D12Device* d,ID3D12GraphicsCommandList4* l,Publication& p,ID3D12Resource* target,
    uint64_t offset,const void* data,size_t bytes){
    auto up=Upload(d,data,bytes);l->CopyBufferRegion(target,offset,up.Get(),0,bytes);p.uploads.push_back(std::move(up));
}
ComputePasses Pipeline(ID3D12Device* device,const ShaderLoader& shader,uint32_t srv,uint32_t uav,bool allocator,
    bool extra,std::initializer_list<const wchar_t*> entries){
    std::vector<D3D12_ROOT_PARAMETER> params(srv+uav+1u+uint32_t(extra));
    for(uint32_t i=0;i<srv;++i){params[i].ParameterType=D3D12_ROOT_PARAMETER_TYPE_SRV;params[i].Descriptor.ShaderRegister=i;}
    for(uint32_t i=0;i<uav;++i){params[srv+i].ParameterType=D3D12_ROOT_PARAMETER_TYPE_UAV;params[srv+i].Descriptor.ShaderRegister=i;}
    auto& cb=params[srv+uav];
    if(allocator){cb.ParameterType=D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;cb.Constants={0,0,8};}
    else {cb.ParameterType=D3D12_ROOT_PARAMETER_TYPE_CBV;cb.Descriptor.ShaderRegister=0;}
    if(extra){auto& p=params.back();p.ParameterType=D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;p.Constants={1,0,5};}
    D3D12_ROOT_SIGNATURE_DESC desc{};desc.NumParameters=UINT(params.size());desc.pParameters=params.data();
    ComPtr<ID3DBlob> blob,error;Hr(D3D12SerializeRootSignature(&desc,D3D_ROOT_SIGNATURE_VERSION_1,&blob,&error),"mg2 root signature serialization");
    ComputePasses out;Hr(device->CreateRootSignature(0,blob->GetBufferPointer(),blob->GetBufferSize(),IID_PPV_ARGS(&out.root)),"mg2 root signature");
    for(auto name:entries){
        auto code=shader(name);D3D12_COMPUTE_PIPELINE_STATE_DESC p{};p.pRootSignature=out.root.Get();p.CS={code.data(),code.size()};
        ComPtr<ID3D12PipelineState> state;Hr(device->CreateComputePipelineState(&p,IID_PPV_ARGS(&state)),"mg2 compute pipeline");out.pso.push_back(std::move(state));
    }
    return out;
}
void Bind(ID3D12GraphicsCommandList4* l,const ComputePasses& p,std::initializer_list<ID3D12Resource*> srvs,
    std::initializer_list<ID3D12Resource*> uavs,UINT64 cb){
    l->SetComputeRootSignature(p.root.Get());uint32_t n=0;
    for(auto* b:srvs)l->SetComputeRootShaderResourceView(n++,Address(b));
    for(auto* b:uavs)l->SetComputeRootUnorderedAccessView(n++,Address(b));
    l->SetComputeRootConstantBufferView(n,cb);
}
}
ClasBuffers Engine::Clas()const{
    return {vertices_.Get(),indices_.Get(),temporary_.Get(),scratch_.Get(),sizes_.Get(),
        temporaryAddresses_.Get(),clasAddresses_.Get(),ranges_.Get(),gaps_.Get(),arena_.Resource()};
}
Publication Engine::Initialize(ID3D12Device5* device,ID3D12CommandQueue* queue,ID3D12GraphicsCommandList4* l,
    const SceneData& scene,std::shared_ptr<const Population> population,const ShaderLoader& shader){
    Check(!device_,"mg2 already initialized");device_=device;
    catalog_=BuildCatalog(scene);
    residency_.Init(catalog_.groups,catalog_.clusters,uint32_t(catalog_.vertices.size()),uint32_t(catalog_.indices.size()));
    cuts_=BuildCuts(catalog_,residency_);
    source_=std::move(population);
    Check(bool(source_),"mg2 source population");
    population_=BuildPartitions(*source_,cuts_,0x1000000u);

    for(const auto& [id,pose]:source_->orientations)SetOrientation(source_->handles.Handle(id),pose.yaw,pose.pitch,pose.roll);
    dirtyPoses_.clear();
    acceleration_=PlanAcceleration(device_,catalog_,cuts_);
    ptlas_=PlanPtlas(device_,population_);
    arena_.Init(device_,acceleration_.arenaUnits);
    const uint32_t ng=uint32_t(catalog_.groups.size()),nc=uint32_t(catalog_.clusters.size()),
        nv=uint32_t(cuts_.variants.size()),ni=uint32_t(population_.instances.size());
    hitCut_.resize(ng);residency_.CompleteDemand(hitCut_);
    sharedBlas_.resize(nv);
    Publication out;
    auto init=[&](uint64_t bytes,const void* data,D3D12_RESOURCE_STATES state,bool writable){
        auto b=Buffer(device_,bytes,Dst,D3D12_HEAP_TYPE_DEFAULT,writable);
        Copy(device_,l,out,b.Get(),0,data,size_t(bytes));State(l,b.Get(),Dst,state);return b;
    };
    auto immutable=[&](const auto& v){return init(v.size()*sizeof(v.front()),v.data(),Read,false);};
    auto zero=[&](uint64_t bytes,D3D12_RESOURCE_STATES state=Uav){return init(bytes,nullptr,state,true);};
    auto scratch=[&](uint64_t bytes,D3D12_RESOURCE_STATES state=Uav){return Buffer(device_,bytes,state,D3D12_HEAP_TYPE_DEFAULT,true);};
    geometry_=immutable(catalog_.geometry);groups_=immutable(catalog_.groups);clusters_=immutable(catalog_.clusters);
    nodes_=immutable(catalog_.nodes);instances_=immutable(population_.instances);groupGeometry_=immutable(cuts_.groupGeometry);
    links_=immutable(BuildHitLinks(catalog_));
    vertexArena_.Init(device_,uint64_t(residency_.VertexCapacity())*sizeof(Vertex),Read,D3D12_RESOURCE_FLAG_NONE);
    indexArena_.Init(device_,uint64_t(residency_.IndexCapacity())*sizeof(uint32_t),Read,D3D12_RESOURCE_FLAG_NONE);
    vertices_=vertexArena_.Resource();indices_=indexArena_.Resource();
    resident_=immutable(residency_.Table());
    metadata_=immutable(cuts_.Metadata());
    partitions_=init(population_.partitions.size()*sizeof(Partition),population_.partitions.data(),Uav,true);
    temporary_=scratch(acceleration_.temporaryStride*32,As);scratch_=scratch(acceleration_.scratchBytes);
    sizes_=zero(uint64_t(nc)*4);temporaryAddresses_=zero(uint64_t(nc)*8);clasAddresses_=zero(uint64_t(nc)*8);
    ranges_=zero(16ull+uint64_t(ng)*8);gaps_=scratch(uint64_t(ng+1)*8);
    uint32_t maxRefs=1;for(const auto& model:cuts_.models){
        uint64_t count=0;for(auto g:model.groups)count+=catalog_.groups[g].clusterCount;
        Check(count<=UINT32_MAX,"mg2 shared BLAS reference range");maxRefs=std::max(maxRefs,uint32_t(count));
    }
    auto maxBlas=QueryCluster(device_,BlasInput(maxRefs));
    refs_=Buffer(device_,uint64_t(maxRefs)*8,Dst);
    blasScratch_=scratch(maxBlas.scratchDataSizeInBytes);blasAddresses_=zero(uint64_t(nv)*8);blasSizes_=zero(uint64_t(nv)*4);
    blocks_=scratch(uint64_t(population_.blocks)*16);dispatch_=zero(16);status_=zero(16);
    const uint64_t demandWords=(uint64_t(ng)+31u)/32u;
    assignments_=scratch(uint64_t(ni)*4);groupDemand_=zero((uint64_t(ng)+demandWords)*4);speciesDemand_=zero(ModelSlots*4);
    mergedDemand_=scratch(uint64_t(population_.blocks)*demandWords*4);
    previous_=scratch(uint64_t(ni)*8);
    ptlasStorage_=scratch(ptlas_.requirements.resultDataMaxSizeInBytes,As);ptlasScratch_=scratch(ptlas_.requirements.scratchDataSizeInBytes);
    operations_=zero(80);
    samples_=scratch(uint64_t(ng)*4);history_=zero(uint64_t(ng)*32);eligible_=zero(uint64_t(ng)*4);
    allocator_=Pipeline(device_,shader,2,3,true,false,{L"Mg2ClasAllocate"});
    select_=Pipeline(device_,shader,6,8,false,false,{L"Mg2Clear",L"Mg2PartitionSetup",L"Mg2DispatchShape",L"Mg2Select",L"Mg2PartitionAggregate",L"Mg2ResolveMergedDemand"});
    assign_=Pipeline(device_,shader,6,3,false,true,{L"Mg2PtlasReset",L"Mg2AssignBlas",L"Mg2PtlasFinalize"});
    hit_=Pipeline(device_,shader,5,3,false,false,{L"Mg2HitClear",L"Mg2HitPropagate",L"Mg2HitResolve"});
    D3D12_INDIRECT_ARGUMENT_DESC arg{};arg.Type=D3D12_INDIRECT_ARGUMENT_TYPE_DISPATCH;
    D3D12_COMMAND_SIGNATURE_DESC signature{12,1,&arg,0};
    Hr(device_->CreateCommandSignature(&signature,nullptr,IID_PPV_ARGS(&dispatchSignature_)),"mg2 dispatch indirect signature");
    auto first=Publish(queue,l,0);
    out.uploads.insert(out.uploads.end(),std::make_move_iterator(first.uploads.begin()),std::make_move_iterator(first.uploads.end()));
    out.forceClassification=true;return out;
}
Publication Engine::Publish(ID3D12CommandQueue* queue,ID3D12GraphicsCommandList4* l,uint32_t highWater){
    Publication out;
    const auto& table=residency_.Table();
    const auto changed=RefreshMergedCuts(catalog_,cuts_,residency_,hitCut_);
    const auto invalidate=[&](uint32_t i,bool retiring){
        const auto& v=cuts_.variants[i];const auto& m=cuts_.models[v.species];
        if(v.merged){out.changedMergedModels|=1u<<v.species;return;}

        if(retiring&&i==m.first){out.forceClassification=true;return;}
        auto& from=out.changedFixedFrom[v.species];
        from=from?std::min(from,i+1u):i+1u;
    };
    for(auto i:changed)invalidate(i,false);
    for(uint32_t i=0;i<sharedBlas_.size();++i){
        auto& b=sharedBlas_[i];
        const auto& v=cuts_.variants[i];
        if(b&&(std::find(changed.begin(),changed.end(),i)!=changed.end()||
            std::any_of(v.groups.begin(),v.groups.end(),[&](uint32_t g){return !table[g].Loaded();}))){
            out.retiredBlas.push_back(std::move(b));invalidate(i,true);
        }
    }
    const auto backed=arena_.EnsureBacking(device_,queue,highWater,residency_.Pending(),acceleration_);
    const AllocatorPipeline allocator{allocator_.root.Get(),allocator_.pso[0].Get()};
    cutChanged_=false;
    const auto& pending=residency_.Pending();
    if(!pending.empty()){
        uint64_t vertexEnd=0,indexEnd=0;
        for(const auto& t:pending){
            vertexEnd=std::max(vertexEnd,(uint64_t(t.mapping.vertexBase)+t.vertices)*sizeof(Vertex));
            indexEnd=std::max(indexEnd,(uint64_t(t.mapping.indexBase)+t.indices)*sizeof(uint32_t));
        }
        vertexArena_.EnsureBytes(device_,queue,vertexEnd);indexArena_.EnsureBytes(device_,queue,indexEnd);
        State(l,vertices_.Get(),Read,Dst);State(l,indices_.Get(),Read,Dst);
        for(const auto& t:pending){
            Copy(device_,l,out,vertices_.Get(),uint64_t(t.mapping.vertexBase)*sizeof(Vertex),
                catalog_.vertices.data()+t.mapping.vertexSource,size_t(t.vertices)*sizeof(Vertex));
            Copy(device_,l,out,indices_.Get(),uint64_t(t.mapping.indexBase)*4,
                catalog_.indices.data()+t.mapping.indexSource,size_t(t.indices)*4);
        }
        State(l,vertices_.Get(),Dst,Read);State(l,indices_.Get(),Dst,Read);
        for(size_t i=0;i<pending.size();i+=32){
            auto batch=std::span<const Residency::Transfer>(pending).subspan(i,std::min<size_t>(32,pending.size()-i));
            auto uploads=RecordClasBatch(device_,l,catalog_,cuts_,acceleration_,batch,Clas(),allocator,backed);
            out.uploads.insert(out.uploads.end(),std::make_move_iterator(uploads.begin()),std::make_move_iterator(uploads.end()));
        }
    }
    auto meta=cuts_.Metadata();
    if(source_->populate)for(size_t i=0;i<cuts_.variants.size();++i){
        uint32_t triangles=0;
        for(auto id:cuts_.variants[i].clusters)triangles+=catalog_.clusters[id].indexCount/3;
        meta[2*cuts_.models.size()+i][3]=triangles;
    }
    for(uint32_t i=0;i<sharedBlas_.size();++i){
        const auto& v=cuts_.variants[i];const auto& m=cuts_.models[v.species];

        const bool allowed=!v.groups.empty()&&std::all_of(v.groups.begin(),v.groups.end(),[&](uint32_t g){return table[g].Loaded()&&(sharedBlas_[i]||hitCut_[g]);});
        if(!allowed)continue;
        if(!v.merged&&m.mergedIndex!=Invalid&&i==m.first+m.count-1)continue;
        if(!sharedBlas_[i]){
            auto size=QueryCluster(device_,BlasInput(uint32_t(v.clusters.size())));
            sharedBlas_[i]=Buffer(device_,size.resultDataMaxSizeInBytes,As,D3D12_HEAP_TYPE_DEFAULT,true);
            out.uploads.push_back(RecordSharedBlas(device_,l,v,clasAddresses_.Get(),refs_.Get(),sharedBlas_[i].Get(),
                blasScratch_.Get(),blasAddresses_.Get(),blasSizes_.Get(),i));
            invalidate(i,false);
        }
        meta[cuts_.models.size()*2+i][1]=1;
    }
    for(const auto& m:cuts_.models)Check(sharedBlas_[m.first]&&meta[cuts_.models.size()*2+m.first][1],"mg2 persistent BLAS unavailable");

    if(residency_.Dirty()){
        State(l,resident_.Get(),Read,Dst);Copy(device_,l,out,resident_.Get(),0,table.data(),table.size()*sizeof(ResidentGroup));State(l,resident_.Get(),Dst,Read);
    }
    if(meta!=publishedBlasMetadata_){
        State(l,metadata_.Get(),Read,Dst);Copy(device_,l,out,metadata_.Get(),0,meta.data(),meta.size()*sizeof(meta.front()));State(l,metadata_.Get(),Dst,Read);
        publishedBlasMetadata_=std::move(meta);
    }
    residency_.Published();return out;
}
bool Engine::SetOrientation(uint32_t id,float yaw,float pitch,float roll){
    if(!source_||!id||!std::isfinite(yaw)||!std::isfinite(pitch)||!std::isfinite(roll))return false;
    const auto* it=source_->Find(id);
    if(!it)return false;
    const auto index=population_.SortedIndex(*it);
    if(index==Invalid)return false;
    auto& instance=population_.instances[index];
    const uint32_t partition=InstancePartition(instance);
    if(instance.yaw==yaw&&instance.pitch==pitch&&instance.roll==roll)return true;
    instance.yaw=yaw;instance.pitch=pitch;instance.roll=roll;
    source_->orientations.insert_or_assign(source_->handles.Address(id).value(),InstanceOrientation(instance));

    const auto& bounds=cuts_.models[instance.species].bounds;
    float radius2=0.f;
    for(unsigned d=0;d<3;++d){
        const float scale=instance.scale;
        const float extent=scale*std::max(std::abs(bounds.lo[d]),std::abs(bounds.hi[d]));
        radius2+=extent*extent;
    }
    const float radius=std::sqrt(radius2)+.02f;
    auto& p=population_.partitions[partition];
    const float anchor[3]{instance.x,instance.y,instance.z};
    for(unsigned d=0;d<3;++d){
        p.lo[d]=std::min(p.lo[d],anchor[d]-radius);
        p.hi[d]=std::max(p.hi[d],anchor[d]+radius);
    }
    dirtyPoses_.push_back(index);return true;
}
void Engine::PublishPoses(ID3D12GraphicsCommandList4* l,Publication& p){
    if(dirtyPoses_.empty())return;
    std::sort(dirtyPoses_.begin(),dirtyPoses_.end());
    dirtyPoses_.erase(std::unique(dirtyPoses_.begin(),dirtyPoses_.end()),dirtyPoses_.end());
    struct Mutation {Instance instance;float lo[4]{},hi[4]{};uint32_t dirty=1,zero[2]{};};
    std::vector<Mutation> mutations;mutations.reserve(dirtyPoses_.size());
    for(uint32_t index:dirtyPoses_){
        Mutation m{};m.instance=population_.instances[index];
        const auto& part=population_.partitions[InstancePartition(m.instance)];
        std::copy_n(part.lo,4,m.lo);std::copy_n(part.hi,4,m.hi);
        mutations.push_back(m);
    }
    auto upload=Upload(device_,mutations.data(),mutations.size()*sizeof(Mutation));
    State(l,instances_.Get(),Read,Dst);
    State(l,previous_.Get(),Uav,Dst);
    State(l,partitions_.Get(),Uav,Dst);
    uint32_t lastPartition=Invalid;
    for(size_t j=0;j<mutations.size();++j){
        const uint32_t index=dirtyPoses_[j],partition=InstancePartition(mutations[j].instance);
        const uint64_t base=uint64_t(j)*sizeof(Mutation);
        l->CopyBufferRegion(instances_.Get(),uint64_t(index)*sizeof(Instance),upload.Get(),base, sizeof(Instance));

        l->CopyBufferRegion(previous_.Get(),uint64_t(index)*8,upload.Get(),base+offsetof(Mutation,zero),8);
        if(partition!=lastPartition){
            const uint64_t target=uint64_t(partition)*sizeof(Partition);
            l->CopyBufferRegion(partitions_.Get(),target,upload.Get(),base+offsetof(Mutation,lo),32);

            l->CopyBufferRegion(partitions_.Get(),target+offsetof(Partition,state),upload.Get(),base+offsetof(Mutation,dirty),4);
            lastPartition=partition;
        }
    }
    State(l,partitions_.Get(),Dst,Uav);
    State(l,previous_.Get(),Dst,Uav);
    State(l,instances_.Get(),Dst,Read);
    p.uploads.push_back(std::move(upload));
    dirtyPoses_.clear();
}
void Engine::SelectAndBuild(ID3D12GraphicsCommandList4* l,const Mg2Frame& supplied,Publication& p){
    Mg2Frame frame=supplied;
    frame.counts[0]=uint32_t(population_.instances.size());frame.counts[1]=uint32_t(catalog_.geometry.size());
    frame.counts[2]=uint32_t(catalog_.groups.size());frame.counts[3]=uint32_t(cuts_.models.size());
    frame.params[2]=built_?0.f:1.f;
    frame.params[3]=!built_||p.forceClassification||supplied.params[3]!=0?1.f:0.f;
    std::copy(p.changedFixedFrom.begin(),p.changedFixedFrom.end(),frame.changedFixedFrom);
    frame.changedMergedModels[0]=p.changedMergedModels;
    frame.ptlas[0]=uint32_t(cuts_.variants.size());
    frame.ptlas[2]=uint32_t(population_.partitions.size());

    const uint64_t slots=std::max<uint64_t>(1,p.operationSlots);
    const uint64_t writes=std::min(slots,std::max<uint64_t>(1,p.writeSlots));
    const uint64_t bytes=writes*sizeof(PtlasWrite)+(slots-writes)*sizeof(PtlasUpdate);
    constexpr uint64_t granularity=D3D12_DEFAULT_RESOURCE_PLACEMENT_ALIGNMENT;
    const auto aligned=(bytes+granularity-1)/granularity*granularity;
    if(!ptlasArgs_||ptlasArgs_->GetDesc().Width<aligned){
        if(ptlasArgs_)p.uploads.push_back(std::move(ptlasArgs_));
        ptlasArgs_=Buffer(device_,aligned,Uav,D3D12_HEAP_TYPE_DEFAULT,true);
    }
    frame.params[1]=float(ptlasArgs_->GetDesc().Width/granularity);
    auto cb=Upload(device_,&frame,sizeof(frame));auto address=Address(cb.Get());p.uploads.push_back(std::move(cb));

    auto bindSelect=[&](bool indirect){
        Bind(l,select_,{geometry_.Get(),nodes_.Get(),instances_.Get(),metadata_.Get(),indirect?dispatch_.Get():links_.Get(),p.renderCenters.Get()},
            {partitions_.Get(),blocks_.Get(),indirect?status_.Get():dispatch_.Get(),status_.Get(),assignments_.Get(),groupDemand_.Get(),speciesDemand_.Get(),mergedDemand_.Get()},address);
    };
    bindSelect(false);l->SetPipelineState(select_.pso[0].Get());l->Dispatch((std::max({frame.counts[2],frame.counts[3],4u})+127)/128,1,1);Order(l);
    l->SetPipelineState(select_.pso[1].Get());l->Dispatch((frame.ptlas[2]+127)/128,1,1);Order(l);
    l->SetPipelineState(select_.pso[2].Get());l->Dispatch(1,1,1);Order(l);
    State(l,dispatch_.Get(),Uav,IndirectRead);
    bindSelect(true);l->SetPipelineState(select_.pso[3].Get());l->ExecuteIndirect(dispatchSignature_.Get(),1,dispatch_.Get(),0,nullptr,0);Order(l);
    l->SetPipelineState(select_.pso[4].Get());l->Dispatch((frame.ptlas[2]+127)/128,1,1);Order(l);
    l->SetPipelineState(select_.pso[5].Get());l->Dispatch((frame.counts[2]+127)/128,1,1);Order(l);
    State(l,blocks_.Get(),Uav,Read);State(l,assignments_.Get(),Uav,Read);State(l,blasAddresses_.Get(),Uav,Read);
    Bind(l,assign_,{instances_.Get(),assignments_.Get(),blasAddresses_.Get(),metadata_.Get(),blocks_.Get(),dispatch_.Get()},
        {previous_.Get(),ptlasArgs_.Get(),operations_.Get()},address);
    const UINT64 args=Address(ptlasArgs_.Get()),translations=p.traceTranslations?Address(p.traceTranslations.Get()):0;
    const uint32_t words[]{uint32_t(args),uint32_t(args>>32),uint32_t(translations),uint32_t(translations>>32),p.translationCount};
    l->SetComputeRoot32BitConstants(10,5,words,0);
    l->SetPipelineState(assign_.pso[0].Get());l->Dispatch(1,1,1);Order(l);
    l->SetPipelineState(assign_.pso[1].Get());l->ExecuteIndirect(dispatchSignature_.Get(),1,dispatch_.Get(),0,nullptr,0);Order(l);
    l->SetPipelineState(assign_.pso[2].Get());l->Dispatch(1,1,1);Order(l);
    State(l,ptlasArgs_.Get(),Uav,Read);State(l,operations_.Get(),Uav,Read);
    RecordPtlas(l,ptlas_,!built_,ptlasStorage_.Get(),ptlasScratch_.Get(),operations_.Get());built_=true;
    State(l,ptlasArgs_.Get(),Read,Uav);State(l,operations_.Get(),Read,Uav);
    if(writes==slots&&p.operationSlots)p.uploads.push_back(std::move(ptlasArgs_));
    State(l,dispatch_.Get(),IndirectRead,Uav);State(l,blocks_.Get(),Read,Uav);
    State(l,assignments_.Get(),Read,Uav);State(l,blasAddresses_.Get(),Read,Uav);
}

void Engine::CollectFrame(FrameWork& f){

    population_.Recycle(f.publication.retiredBlocks);
    source_->Published(f.publication.requested);
    f.publication={};

    CollectFeedback(f);

    f.publishDue=residency_.Dirty()||cutChanged_;
}
void Engine::CollectFeedback(FrameWork& f){
    if(!f.readbackPending)return;
    f.readbackPending=false;
    const bool stale=f.serial<=lastFeedbackSerial_||f.serial<lastPublicationSerial_;
    const uint32_t ng=uint32_t(catalog_.groups.size());
    const uint64_t bytes=uint64_t(8+ModelSlots+2*ng)*4;
    void* mapped{};D3D12_RANGE range{0,SIZE_T(bytes)};
    Hr(f.feedback->Map(0,&range,&mapped),"mg2 feedback map");
    const auto* data=static_cast<const uint32_t*>(mapped);

    const uint32_t failure=data[1]|data[5];
    f.selected=data[4];
    if(stale&&!failure){f.feedback->Unmap(0,nullptr);return;}
    highWater_=data[2];
    if(failure){f.feedback->Unmap(0,nullptr);throw std::runtime_error("MG2 GPU allocator or selection overflow");}
    const auto feedback=ApplyFeedback(cuts_,residency_,{data+8,ModelSlots},{data+8+ModelSlots,ng},{data+8+ModelSlots+ng,ng},hitCut_);
    cutChanged_|=feedback.cutChanged;
    f.feedback->Unmap(0,nullptr);
    lastFeedbackSerial_=f.serial;
}
void Engine::AdvancePages(Publication& pub,WorldPoint player,const Mg2RayFrame& ray){
    const auto remove=[&](GpuTileKey,const ObjectPage& page){
        population_.Remove(page,pub.retiredBlocks);
    };
    const auto add=[&](GpuTileKey key,const ObjectPage& page){
        population_.Add(page,cuts_.models);
        const auto& poses=source_->orientations;
        for(auto it=poses.lower_bound({key,0});it!=poses.end()&&it->first.page==key;++it){
            const auto& a=it->second;
            SetOrientation(source_->handles.Handle(it->first),a.yaw,a.pitch,a.roll);
        }
    };

    double reach=0;
    for(size_t i=0;i<cuts_.models.size();++i){
        const auto& sphere=cuts_.models[i].sphere;
        const double scale=source_->maxScale;
        reach=std::max(reach,scale*(std::hypot(double(sphere[0]),double(sphere[1]),double(sphere[2]))+sphere[3]));
    }
    ObjectView view(ray.vp);
    view.Configure(source_->stock,player,reach+std::sqrt(3.)*source_->stock.step);
    if(ray.sunPosition[3]>0.f||ray.illumination[0]>0.f){
        const auto& s=ray.sunPosition;
        pub.lightSpan=float(view.IncludeLight(source_->stock.body,player,{s[0],s[1],s[2]}));
    }

    const auto demandView=source_->residentRadius>0.?std::optional<ObjectView>{}:std::optional<ObjectView>{view};
    pub.requested=source_->Advance(player,remove,add,demandView,population_.Available(),&population_);
    if(source_->populate)source_->populate(*source_,population_,cuts_,pub.retiredBlocks);
    if(population_.changed.empty())return;
    auto& changed=population_.changed;
    std::sort(changed.begin(),changed.end());
    changed.erase(std::unique(changed.begin(),changed.end()),changed.end());
    if(population_.instances.size()<=ptlas_.input.instanceCount)return;

    ptlas_=PlanPtlas(device_,population_);
    const auto replace=[&](auto& buffer,uint64_t bytes,D3D12_RESOURCE_STATES state,bool writable=true){
        pub.uploads.push_back(std::move(buffer));
        buffer=Buffer(device_,bytes,state,D3D12_HEAP_TYPE_DEFAULT,writable);
    };
    const uint64_t n=population_.instances.size();
    pub.previousInstances=instances_;pub.previousPartitions=partitions_;
    replace(instances_,n*sizeof(Instance),Dst,false);
    replace(partitions_,population_.partitions.size()*sizeof(Partition),Dst);

    replace(mergedDemand_,uint64_t(population_.blocks)*((uint64_t(catalog_.groups.size())+31u)/32u)*4,Uav);
    replace(blocks_,uint64_t(population_.blocks)*16,Uav);
    replace(assignments_,n*4,Uav);replace(previous_,n*8,Uav);
    replace(ptlasStorage_,ptlas_.requirements.resultDataMaxSizeInBytes,As);
    replace(ptlasScratch_,ptlas_.requirements.scratchDataSizeInBytes,Uav);
    built_=false;
}

void Engine::PublishPages(ID3D12GraphicsCommandList4* l,Publication& pub){
    auto& changed=population_.changed;
    if(changed.empty())return;
    const bool grown=bool(pub.previousInstances);
    constexpr uint64_t count=PartitionedPopulation::BlockSize;
    uint32_t retained=population_.blocks;
    if(grown){

        const auto extend=[&](ID3D12Resource* old,ID3D12Resource* next,
                              D3D12_RESOURCE_STATES state,const auto* data,uint64_t stride){
            State(l,old,state,Src);
            const uint64_t bytes=retained*stride;
            l->CopyBufferRegion(next,0,old,0,bytes);
            const auto tail=size_t(next->GetDesc().Width-bytes);
            Copy(device_,l,pub,next,bytes,data?data+bytes/sizeof(*data):nullptr,tail);
        };
        retained=uint32_t(pub.previousPartitions->GetDesc().Width/sizeof(Partition));
        extend(pub.previousInstances.Get(),instances_.Get(),Read,population_.instances.data(),count*sizeof(Instance));
        extend(pub.previousPartitions.Get(),partitions_.Get(),Uav,population_.partitions.data(),sizeof(Partition));
    }else{
        State(l,instances_.Get(),Read,Dst);State(l,partitions_.Get(),Uav,Dst);
        State(l,previous_.Get(),Uav,Dst);
    }
    auto zero=Upload(device_,nullptr,count*16);
    for(size_t j=0;j<changed.size();){
        const auto first=changed[j++];
        while(j<changed.size()&&changed[j]==changed[j-1]+1)++j;
        if(first>=retained)break;
        const auto end=std::min(retained,changed[j-1]+1u);
        const auto start=uint64_t(first)*count;
        Copy(device_,l,pub,instances_.Get(),start*sizeof(Instance),population_.instances.data()+start,
            (end-first)*count*sizeof(Instance));
        Copy(device_,l,pub,partitions_.Get(),uint64_t(first)*sizeof(Partition),population_.partitions.data()+first,
            (end-first)*sizeof(Partition));
        for(auto part=first;part<end;++part){
            const uint64_t offset=part*count;
            if(!grown)l->CopyBufferRegion(previous_.Get(),offset*8,zero.Get(),0,count*8);
        }
    }
    pub.uploads.push_back(std::move(zero));
    State(l,instances_.Get(),Dst,Read);State(l,partitions_.Get(),Dst,Uav);
    if(!grown)State(l,previous_.Get(),Dst,Uav);
    changed.clear();
}

bool Engine::PrepareFrame(FrameWork& work,const Mg2RayFrame& ray,WorldPoint player){
    AdvancePages(work.publication,player,ray);

    if(!population_.live&&population_.changed.empty())return false;
    WorldFrame origins{player,accelerationOrigin_};
    const auto delta=origins.RayOrigin();
    const float distance=std::max({std::abs(delta.x),std::abs(delta.y),std::abs(delta.z)});
    const float nearPixel=ray.params[3]/std::max(ray.eyes[0][3],ray.eyes[1][3]);
    const bool rebase=!built_||std::nextafter(distance,FLT_MAX)-distance>nearPixel;
    if(rebase||!population_.changed.empty()){
        if(rebase)accelerationOrigin_=origins.acceleration=player;
        std::vector<PtlasTranslation> shifts(rebase?population_.centers.size():population_.changed.size());
        for(uint32_t j=0;j<shifts.size();++j){
            const auto id=rebase?j:population_.changed[j];
            const auto t=origins.Trace(population_.centers[id]);
            shifts[j]={id,{t.x,t.y,t.z}};
        }
        work.publication.translationCount=uint32_t(shifts.size());
        work.publication.traceTranslations=Upload(device_,shifts.data(),shifts.size()*sizeof(PtlasTranslation));
    }
    std::vector<RelativePoint> centers;
    centers.reserve(population_.centers.size());
    for(const auto center:population_.centers)centers.push_back(origins.Render(center));
    work.publication.renderCenters=Upload(device_,centers.data(),centers.size()*sizeof(RelativePoint));
    if(!work.feedback)work.feedback=Buffer(device_,uint64_t(8+ModelSlots+2*catalog_.groups.size())*4,Dst,D3D12_HEAP_TYPE_READBACK);
    Mg2Frame frame{};
    std::memcpy(frame.vp,ray.vp,sizeof(frame.vp));std::memcpy(frame.eyes,ray.eyes,sizeof(frame.eyes));
    frame.counts[0]=uint32_t(population_.instances.size());frame.counts[1]=uint32_t(catalog_.geometry.size());
    frame.counts[2]=uint32_t(catalog_.groups.size());frame.counts[3]=uint32_t(cuts_.models.size());
    frame.params[0]=ray.params[0];
    frame.ptlas[0]=uint32_t(cuts_.variants.size());frame.ptlas[2]=uint32_t(population_.partitions.size());
    frame.ptlas[3]=ray.dimensions[3];
    auto cb=Upload(device_,&frame,sizeof(frame));work.hitConstants=Address(cb.Get());
    work.publication.uploads.push_back(std::move(cb));
    auto rayData=ray;
    rayData.params[1]=work.publication.lightSpan;
    const auto origin=origins.RayOrigin();
    rayData.traceOrigin[0]=origin.x;rayData.traceOrigin[1]=origin.y;rayData.traceOrigin[2]=origin.z;
    auto rayUpload=Upload(device_,&rayData,sizeof(rayData));work.rayConstants=Address(rayUpload.Get());
    work.publication.uploads.push_back(std::move(rayUpload));work.serial=ray.dimensions[3];
    return true;
}
void Engine::BeginFrame(ID3D12CommandQueue* queue,ID3D12GraphicsCommandList4* l,FrameWork& work,
    const Mg2RayFrame& ray){

    if(work.publishDue){
        auto pub=Publish(queue,l,highWater_);
        work.publication.uploads.insert(work.publication.uploads.end(),std::make_move_iterator(pub.uploads.begin()),std::make_move_iterator(pub.uploads.end()));
        work.publication.retiredBlas=std::move(pub.retiredBlas);
        work.publication.forceClassification=pub.forceClassification;
        work.publication.changedFixedFrom=pub.changedFixedFrom;
        work.publication.changedMergedModels=pub.changedMergedModels;
        lastPublicationSerial_=ray.dimensions[3];
        work.publishDue=false;
    }
    Mg2Frame frame{};
    std::memcpy(frame.vp,ray.vp,sizeof(frame.vp));std::memcpy(frame.eyes,ray.eyes,sizeof(frame.eyes));
    frame.params[0]=ray.params[0];frame.params[3]=lastError_!=frame.params[0]?1.f:0.f;
    std::memcpy(frame.fogAir,ray.fogAir,sizeof(frame.fogAir));
    std::memcpy(frame.fogOptics,ray.fogOptics,sizeof(frame.fogOptics));

    uint64_t operations=population_.live,rewrites=dirtyPoses_.size();
    for(auto id:population_.changed){
        const auto live=population_.partitions[id].range[2];
        if(!live)operations+=PartitionedPopulation::BlockSize;
        rewrites+=live?live:PartitionedPopulation::BlockSize;
    }
    work.publication.operationSlots=built_?operations:population_.instances.size();
    work.publication.writeSlots=(!built_)?work.publication.operationSlots:rewrites;
    lastError_=frame.params[0];frame.ptlas[3]=ray.dimensions[3];

    PublishPages(l,work.publication);
    PublishPoses(l,work.publication);
    SelectAndBuild(l,frame,work.publication);
    Bind(l,hit_,{groups_.Get(),clusters_.Get(),resident_.Get(),links_.Get(),links_.Get()},{samples_.Get(),history_.Get(),eligible_.Get()},work.hitConstants);
    l->SetPipelineState(hit_.pso[0].Get());l->Dispatch((uint32_t(catalog_.groups.size())+127)/128,1,1);Order(l);
}
void Engine::BindRay(ID3D12GraphicsCommandList4* l,FrameWork& work,ID3D12RootSignature* root,
    D3D12_GPU_DESCRIPTOR_HANDLE extension){
    l->SetGraphicsRootSignature(root);
    ID3D12Resource* resources[]{ptlasStorage_.Get(),geometry_.Get(),groups_.Get(),clusters_.Get(),resident_.Get(),
        vertices_.Get(),indices_.Get(),instances_.Get(),groupGeometry_.Get(),work.publication.renderCenters.Get()};
    for(uint32_t i=0;i<10;++i)l->SetGraphicsRootShaderResourceView(i,Address(resources[i]));
    l->SetGraphicsRootUnorderedAccessView(10,Address(samples_.Get()));
    l->SetGraphicsRootConstantBufferView(11,work.rayConstants);

    l->SetGraphicsRootDescriptorTable(12,extension);
    l->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
}
void Engine::FinishFrame(ID3D12GraphicsCommandList4* l,FrameWork& work){
    Order(l);State(l,groupDemand_.Get(),Uav,Read);
    Bind(l,hit_,{groups_.Get(),clusters_.Get(),resident_.Get(),links_.Get(),groupDemand_.Get()},
        {samples_.Get(),history_.Get(),eligible_.Get()},work.hitConstants);
    const uint32_t ng=uint32_t(catalog_.groups.size());
    l->SetPipelineState(hit_.pso[1].Get());l->Dispatch((ng+127)/128,1,1);Order(l);
    l->SetPipelineState(hit_.pso[2].Get());l->Dispatch((ng+127)/128,1,1);Order(l);
    State(l,groupDemand_.Get(),Read,Uav);
    struct Readback {ID3D12Resource* resource;uint64_t bytes;};
    const Readback items[]={{ranges_.Get(),16},{status_.Get(),16},{speciesDemand_.Get(),ModelSlots*4},
        {groupDemand_.Get(),uint64_t(ng)*4},{eligible_.Get(),uint64_t(ng)*4}};
    uint64_t offset=0;
    for(const auto& item:items){
        State(l,item.resource,Uav,Src);
        l->CopyBufferRegion(work.feedback.Get(),offset,item.resource,0,item.bytes);
        State(l,item.resource,Src,Uav);offset+=item.bytes;
    }
    work.readbackPending=true;
}

}
