#include "ForestGpu.h"
#include <algorithm>
#include <cstring>
#include <cmath>
#include <cstdio>
#include <bit>
#include <cstddef>
#include <chrono>
namespace OASIS {void DiagnosticLine(const char*) noexcept;}
#include <limits>
#include <stdexcept>
namespace OASIS::Forest {
namespace {
constexpr auto Read=D3D12_RESOURCE_STATES(D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE|D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
constexpr auto Uav=D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
constexpr auto As=D3D12_RESOURCE_STATE_RAYTRACING_ACCELERATION_STRUCTURE;
constexpr auto Dst=D3D12_RESOURCE_STATE_COPY_DEST;
constexpr auto Src=D3D12_RESOURCE_STATE_COPY_SOURCE;
constexpr auto IndirectRead=D3D12_RESOURCE_STATES(D3D12_RESOURCE_STATE_INDIRECT_ARGUMENT|Read);
void Check(bool b,const char* why){if(!b)throw std::runtime_error(why);}
UINT64 Address(ID3D12Resource* p){Check(p!=nullptr,"forest missing resource");return p->GetGPUVirtualAddress();}
ComPtr<ID3D12Resource> Buffer(ID3D12Device* device,uint64_t bytes,D3D12_RESOURCE_STATES state,
    D3D12_HEAP_TYPE type=D3D12_HEAP_TYPE_DEFAULT,bool writable=false){
    D3D12_HEAP_PROPERTIES heap{};heap.Type=type;heap.CreationNodeMask=heap.VisibleNodeMask=1;
    D3D12_RESOURCE_DESC d{};d.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;d.Width=std::max<uint64_t>(bytes,256);
    d.Height=1;d.DepthOrArraySize=d.MipLevels=1;d.SampleDesc.Count=1;d.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    if(writable)d.Flags=D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
    ComPtr<ID3D12Resource> result;Hr(device->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&d,state,nullptr,
        IID_PPV_ARGS(&result)),"continental forest buffer");return result;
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
    Check(bytes!=0,"forest empty upload");
    auto out=Buffer(device,bytes,D3D12_RESOURCE_STATE_GENERIC_READ,D3D12_HEAP_TYPE_UPLOAD);
    void* p{};D3D12_RANGE noRead{};Hr(out->Map(0,&noRead,&p),"forest upload map");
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
    if(extra){auto& p=params.back();p.ParameterType=D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;p.Constants={1,0,2};}
    D3D12_ROOT_SIGNATURE_DESC desc{};desc.NumParameters=UINT(params.size());desc.pParameters=params.data();
    ComPtr<ID3DBlob> blob,error;Hr(D3D12SerializeRootSignature(&desc,D3D_ROOT_SIGNATURE_VERSION_1,&blob,&error),"forest root signature serialization");
    ComputePasses out;Hr(device->CreateRootSignature(0,blob->GetBufferPointer(),blob->GetBufferSize(),IID_PPV_ARGS(&out.root)),"forest root signature");
    for(auto name:entries){
        auto code=shader(name);D3D12_COMPUTE_PIPELINE_STATE_DESC p{};p.pRootSignature=out.root.Get();p.CS={code.data(),code.size()};
        ComPtr<ID3D12PipelineState> state;Hr(device->CreateComputePipelineState(&p,IID_PPV_ARGS(&state)),"forest compute pipeline");out.pso.push_back(std::move(state));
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
ClasBuffers GpuForest::Clas()const{
    return {vertices_.Get(),indices_.Get(),temporary_.Get(),scratch_.Get(),sizes_.Get(),
        temporaryAddresses_.Get(),clasAddresses_.Get(),ranges_.Get(),gaps_.Get(),arena_.Resource()};
}
Publication GpuForest::Initialize(ID3D12Device5* device,ID3D12CommandQueue* queue,ID3D12GraphicsCommandList4* l,
    const SceneData& scene,std::shared_ptr<const Population> population,const ShaderLoader& shader){
    Check(!device_,"forest already initialized");device_=device;
    catalog_=BuildCatalog(scene);
    residency_.Init(catalog_.groups,catalog_.clusters,uint32_t(catalog_.vertices.size()),uint32_t(catalog_.indices.size()));
    cuts_=BuildCuts(catalog_,residency_);
    source_=std::move(population);
    Check(bool(source_),"forest source population");
    population_=BuildPartitions(*source_,cuts_,0x1000000u);
    // A renderer reconfiguration must not undo a session's mutations.
    for(const auto& [id,pose]:source_->orientations)SetOrientation(id,pose.yaw,pose.pitch,pose.roll);
    for(const auto& [id,height]:source_->crushedGrass)CrushGrass(id,height);
    dirtyPoses_.clear(); // the initial uploads below already contain the poses
    acceleration_=PlanAcceleration(device_,catalog_,cuts_);
    ptlas_=PlanPtlas(device_,population_);
    arena_.Init(device_,acceleration_.arenaUnits);
    const uint32_t ng=uint32_t(catalog_.groups.size()),nc=uint32_t(catalog_.clusters.size()),
        nv=uint32_t(cuts_.variants.size()),ni=uint32_t(population_.instances.size());
    hitCut_.resize(ng);residency_.CompleteDemand(hitCut_);
    loaded_.resize(ng);sharedBlas_.resize(nv);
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
    vertices_=Buffer(device_,uint64_t(residency_.VertexCapacity())*sizeof(Vertex),Read);
    indices_=Buffer(device_,uint64_t(residency_.IndexCapacity())*sizeof(uint32_t),Read);
    resident_=immutable(residency_.Table());
    metadata_=immutable(cuts_.Metadata());
    partitions_=init(population_.partitions.size()*sizeof(Partition),population_.partitions.data(),Uav,true);
    temporary_=scratch(acceleration_.temporaryStride*32,As);scratch_=scratch(acceleration_.scratchBytes);
    sizes_=zero(uint64_t(nc)*4);temporaryAddresses_=zero(uint64_t(nc)*8);clasAddresses_=zero(uint64_t(nc)*8);
    ranges_=zero(16ull+uint64_t(ng)*8);gaps_=scratch(uint64_t(ng+1)*8);
    uint32_t maxRefs=1;for(const auto& model:cuts_.models){
        uint64_t count=0;for(auto g:model.groups)count+=catalog_.groups[g].clusterCount;
        Check(count<=UINT32_MAX,"forest shared BLAS reference range");maxRefs=std::max(maxRefs,uint32_t(count));
    }
    auto maxBlas=QueryCluster(device_,BlasInput(maxRefs));
    refs_=Buffer(device_,uint64_t(maxRefs)*8,Dst);
    blasScratch_=scratch(maxBlas.scratchDataSizeInBytes);blasAddresses_=zero(uint64_t(nv)*8);blasSizes_=zero(uint64_t(nv)*4);
    blocks_=scratch(uint64_t(population_.blocks)*16);dispatch_=zero(16);status_=zero(16);
    assignments_=scratch(uint64_t(ni)*4);groupDemand_=zero(uint64_t(ng)*4);speciesDemand_=zero(ModelSlots*4);
    previous_=scratch(uint64_t(ni)*8);
    ptlasStorage_=scratch(ptlas_.requirements.resultDataMaxSizeInBytes,As);ptlasScratch_=scratch(ptlas_.requirements.scratchDataSizeInBytes);
    ptlasArgs_=scratch(ptlas_.initialArgsBytes+ptlas_.updateArgsBytes);operations_=zero(64);
    samples_=scratch(uint64_t(ng)*4);history_=zero(uint64_t(ng)*32);eligible_=zero(uint64_t(ng)*4);
    allocator_=Pipeline(device_,shader,2,3,true,false,{L"ForestClasAllocate"});
    select_=Pipeline(device_,shader,5,7,false,false,{L"ForestClear",L"ForestPartitionSetup",L"ForestDispatchShape",L"ForestSelect",L"ForestPartitionAggregate"});
    assign_=Pipeline(device_,shader,6,3,false,true,{L"ForestPtlasReset",L"ForestAssignBlas",L"ForestPtlasFinalize"});
    hit_=Pipeline(device_,shader,4,3,false,false,{L"ForestHitClear",L"ForestHitPropagate",L"ForestHitResolve"});
    D3D12_INDIRECT_ARGUMENT_DESC arg{};arg.Type=D3D12_INDIRECT_ARGUMENT_TYPE_DISPATCH;
    D3D12_COMMAND_SIGNATURE_DESC signature{12,1,&arg,0};
    Hr(device_->CreateCommandSignature(&signature,nullptr,IID_PPV_ARGS(&dispatchSignature_)),"forest dispatch indirect signature");
    auto first=Publish(queue,l,0);
    out.uploads.insert(out.uploads.end(),std::make_move_iterator(first.uploads.begin()),std::make_move_iterator(first.uploads.end()));
    out.forceClassification=true;return out;
}
Publication GpuForest::Publish(ID3D12CommandQueue* queue,ID3D12GraphicsCommandList4* l,uint32_t highWater){
    Publication out;
    const auto& table=residency_.Table();
    const auto changed=RefreshMergedCuts(catalog_,cuts_,residency_,hitCut_);
    for(uint32_t i=0;i<sharedBlas_.size();++i){
        auto& b=sharedBlas_[i];
        const auto& v=cuts_.variants[i];
        if(b&&(std::find(changed.begin(),changed.end(),i)!=changed.end()||
            std::any_of(v.groups.begin(),v.groups.end(),[&](uint32_t g){return !table[g].Loaded();}))){
            out.retiredBlas.push_back(std::move(b));out.forceClassification=true;
        }
    }
    std::vector<uint32_t> removed;
    for(uint32_t g=0;g<table.size();++g)if(loaded_[g]&&!table[g].Loaded()){removed.push_back(g);loaded_[g]=0;}
    // The previous completed feedback may lag the current publication.
    // CollectFrame rejects pre-publication samples. Within one publication
    // EnsureBacking reserves the worst-case sum of all pending groups.
    const auto backed=arena_.EnsureBacking(device_,queue,highWater,residency_.Pending(),acceleration_);
    const AllocatorPipeline allocator{allocator_.root.Get(),allocator_.pso[0].Get()};
    cutChanged_=false; // Raw hit eligibility alone is not a PTLAS invalidation.
    if(!removed.empty()){
        out.uploads.push_back(RecordClasRelease(device_,l,catalog_,removed,Clas(),allocator,backed));
    }
    const auto& pending=residency_.Pending();
    if(!pending.empty()){
        State(l,vertices_.Get(),Read,Dst);State(l,indices_.Get(),Read,Dst);
        for(const auto& t:pending){
            Copy(device_,l,out,vertices_.Get(),uint64_t(t.mapping.vertexBase)*sizeof(Vertex),
                catalog_.vertices.data()+t.mapping.vertexSource,size_t(t.vertices)*sizeof(Vertex));
            Copy(device_,l,out,indices_.Get(),uint64_t(t.mapping.indexBase)*4,
                catalog_.indices.data()+t.mapping.indexSource,size_t(t.indices)*4);
            loaded_[t.group]=1;
        }
        State(l,vertices_.Get(),Dst,Read);State(l,indices_.Get(),Dst,Read);
        for(size_t i=0;i<pending.size();i+=32){
            auto batch=std::span<const Residency::Transfer>(pending).subspan(i,std::min<size_t>(32,pending.size()-i));
            auto uploads=RecordClasBatch(device_,l,catalog_,cuts_,acceleration_,batch,Clas(),allocator,backed);
            out.uploads.insert(out.uploads.end(),std::make_move_iterator(uploads.begin()),std::make_move_iterator(uploads.end()));
        }
    }
    auto meta=cuts_.Metadata();
    for(uint32_t i=0;i<sharedBlas_.size();++i){
        const auto& v=cuts_.variants[i];const auto& m=cuts_.models[v.species];
        const bool allowed=!v.groups.empty()&&std::all_of(v.groups.begin(),v.groups.end(),[&](uint32_t g){return table[g].Loaded()&&hitCut_[g];});
        if(!allowed)continue;
        if(!v.merged&&m.mergedIndex!=Invalid&&i==m.first+m.count-1)continue;
        if(!sharedBlas_[i]){
            auto size=QueryCluster(device_,BlasInput(uint32_t(v.clusters.size())));
            sharedBlas_[i]=Buffer(device_,size.resultDataMaxSizeInBytes,As,D3D12_HEAP_TYPE_DEFAULT,true);
            out.uploads.push_back(RecordSharedBlas(device_,l,v,clasAddresses_.Get(),refs_.Get(),sharedBlas_[i].Get(),
                blasScratch_.Get(),blasAddresses_.Get(),blasSizes_.Get(),i));
            out.forceClassification=true;
        }
        meta[cuts_.models.size()*2+i][1]=1;
    }
    for(const auto& m:cuts_.models)Check(sharedBlas_[m.first]&&meta[cuts_.models.size()*2+m.first][1],"forest persistent BLAS unavailable");
    // As in Vulkan, reclassify cached partitions only when their usable
    // BLAS catalogue changes. Address replacement above also invalidates
    // assignments, even when the new metadata is byte-for-byte identical.
    // A change in raw hit demand or unused CLAS residency is not sufficient.
    if(residency_.Dirty()){
        State(l,resident_.Get(),Read,Dst);Copy(device_,l,out,resident_.Get(),0,table.data(),table.size()*sizeof(ResidentGroup));State(l,resident_.Get(),Dst,Read);
    }
    if(meta!=publishedBlasMetadata_){
        out.forceClassification=true;
        State(l,metadata_.Get(),Read,Dst);Copy(device_,l,out,metadata_.Get(),0,meta.data(),meta.size()*sizeof(meta.front()));State(l,metadata_.Get(),Dst,Read);
        publishedBlasMetadata_=std::move(meta);
    }
    residency_.Published();return out;
}
uint32_t GpuForest::SortedIndexForId(uint32_t id)const{
    if(!source_||!id)return Invalid;
    const auto& catalogue=source_->instances;
    const auto it=std::lower_bound(catalogue.begin(),catalogue.end(),id,
        [](const Instance& i,uint32_t key){return i.id<key;});
    return it!=catalogue.end()&&it->id==id?population_.SortedIndex(*it):Invalid;
}
bool GpuForest::SetOrientation(uint32_t id,float yaw,float pitch,float roll){
    if(!std::isfinite(yaw)||!std::isfinite(pitch)||!std::isfinite(roll))return false;
    const auto index=SortedIndexForId(id);
    if(index==Invalid)return false;
    auto& instance=population_.instances[index];
    const uint32_t partition=InstancePartition(instance),packed=PartitionAndTilt(partition,pitch,roll);
    // Do not change the exact yaw of an untouched instance; the tilt
    // quantization is the only loss of precision (0.703125 degree steps).
    if(instance.yaw==yaw&&instance.pad[0]==packed)return true;
    instance.yaw=yaw;instance.pad[0]=packed;
    source_->orientations.insert_or_assign(id,InstanceOrientation(instance));
    // Conservative union at the anchor, covering any rotation of this
    // model including nonuniform grass height. Only this partition grows.
    // It is safe to keep the union for the duration of the session.
    const auto& bounds=cuts_.models[instance.species].bounds;
    const float sy=instance.species==14u?std::bit_cast<float>(instance.pad[1]):instance.scale;
    float radius2=0.f;
    for(unsigned d=0;d<3;++d){
        const float scale=d==1?sy:instance.scale;
        const float extent=scale*std::max(std::abs(bounds.lo[d]),std::abs(bounds.hi[d]));
        radius2+=extent*extent;
    }
    const float radius=std::sqrt(radius2)+.02f;
    auto& p=population_.partitions[partition];
    const float anchor[3]{instance.x,population_.groundY,instance.z};
    for(unsigned d=0;d<3;++d){
        p.lo[d]=std::min(p.lo[d],anchor[d]-radius);
        p.hi[d]=std::max(p.hi[d],anchor[d]+radius);
    }
    dirtyPoses_.push_back(index);return true;
}
bool GpuForest::CrushGrass(uint32_t id,float heightScale){
    if(!std::isfinite(heightScale)||heightScale<=0.f)return false;
    const auto index=SortedIndexForId(id);
    if(index==Invalid)return false;
    auto& instance=population_.instances[index];
    if(instance.species!=14u)return false;
    const float old=std::bit_cast<float>(instance.pad[1]);
    if(heightScale>=old)return true;
    // Grass already has its own Y scale in the 32-byte instance ABI.
    // Compression about the ground plane leaves X/Z and roots unchanged;
    // the original partition bounds remain conservative. Full PTLAS write
    // recomputes the tighter instance AABB with the same shared BLAS.
    instance.pad[1]=std::bit_cast<uint32_t>(heightScale);
    source_->crushedGrass.insert_or_assign(id,heightScale);
    dirtyPoses_.push_back(index);
    return true;
}
void GpuForest::PublishPoses(ID3D12GraphicsCommandList4* l,Publication& p){
    if(dirtyPoses_.empty())return;
    const auto started=std::chrono::steady_clock::now();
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
        // No real BLAS address is zero. Invalidating this one tagged address
        // forces WRITE_INSTANCE even when the model, mask and BLAS stay put.
        l->CopyBufferRegion(previous_.Get(),uint64_t(index)*8,upload.Get(),base+offsetof(Mutation,zero),8);
        if(partition!=lastPartition){
            const uint64_t target=uint64_t(partition)*sizeof(Partition);
            l->CopyBufferRegion(partitions_.Get(),target,upload.Get(),base+offsetof(Mutation,lo),32);
            // Preserve GPU-owned demand, visibility, serial and other state.
            l->CopyBufferRegion(partitions_.Get(),target+offsetof(Partition,state),upload.Get(),base+offsetof(Mutation,dirty),4);
            lastPartition=partition;++posePartitions_;
        }
    }
    State(l,partitions_.Get(),Dst,Uav);
    State(l,previous_.Get(),Dst,Uav);
    State(l,instances_.Get(),Dst,Read);
    p.uploads.push_back(std::move(upload));
    poseWrites_+=dirtyPoses_.size();dirtyPoses_.clear();
    poseRecordNs_+=uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(
        std::chrono::steady_clock::now()-started).count());
}
void GpuForest::SelectAndBuild(ID3D12GraphicsCommandList4* l,const ForestFrame& supplied,Publication& p){
    ForestFrame frame=supplied;
    frame.counts[0]=uint32_t(population_.instances.size());frame.counts[1]=uint32_t(catalog_.geometry.size());
    frame.counts[2]=uint32_t(catalog_.groups.size());frame.counts[3]=uint32_t(cuts_.models.size());
    frame.params[1]=population_.groundY;frame.params[2]=built_?0.f:1.f;
    frame.params[3]=!built_||p.forceClassification||supplied.params[3]!=0?1.f:0.f;
    frame.ptlas[0]=uint32_t(cuts_.variants.size());frame.ptlas[2]=uint32_t(population_.partitions.size());
    auto cb=Upload(device_,&frame,sizeof(frame));auto address=Address(cb.Get());p.uploads.push_back(std::move(cb));
    // t4 aliases dispatch only while it is in INDIRECT_ARGUMENT|SRV.
    // Unused slots receive a valid nonalias resource for other entrypoints.
    auto bindSelect=[&](bool indirect){
        Bind(l,select_,{geometry_.Get(),nodes_.Get(),instances_.Get(),metadata_.Get(),indirect?dispatch_.Get():links_.Get()},
            {partitions_.Get(),blocks_.Get(),indirect?status_.Get():dispatch_.Get(),status_.Get(),assignments_.Get(),groupDemand_.Get(),speciesDemand_.Get()},address);
    };
    bindSelect(false);l->SetPipelineState(select_.pso[0].Get());l->Dispatch((std::max({frame.counts[2],frame.counts[3],4u})+127)/128,1,1);Order(l);
    l->SetPipelineState(select_.pso[1].Get());l->Dispatch((frame.ptlas[2]+127)/128,1,1);Order(l);
    l->SetPipelineState(select_.pso[2].Get());l->Dispatch(1,1,1);Order(l);
    State(l,dispatch_.Get(),Uav,IndirectRead);
    bindSelect(true);l->SetPipelineState(select_.pso[3].Get());l->ExecuteIndirect(dispatchSignature_.Get(),1,dispatch_.Get(),0,nullptr,0);Order(l);
    l->SetPipelineState(select_.pso[4].Get());l->Dispatch((frame.ptlas[2]+127)/128,1,1);Order(l);
    State(l,blocks_.Get(),Uav,Read);State(l,assignments_.Get(),Uav,Read);State(l,blasAddresses_.Get(),Uav,Read);
    Bind(l,assign_,{instances_.Get(),assignments_.Get(),blasAddresses_.Get(),metadata_.Get(),blocks_.Get(),dispatch_.Get()},
        {previous_.Get(),ptlasArgs_.Get(),operations_.Get()},address);
    const UINT64 args=Address(ptlasArgs_.Get());const uint32_t words[]{uint32_t(args),uint32_t(args>>32)};
    l->SetComputeRoot32BitConstants(10,2,words,0);
    l->SetPipelineState(assign_.pso[0].Get());l->Dispatch(1,1,1);Order(l);
    l->SetPipelineState(assign_.pso[1].Get());l->ExecuteIndirect(dispatchSignature_.Get(),1,dispatch_.Get(),0,nullptr,0);Order(l);
    l->SetPipelineState(assign_.pso[2].Get());l->Dispatch(1,1,1);Order(l);
    State(l,ptlasArgs_.Get(),Uav,Read);State(l,operations_.Get(),Uav,Read);
    RecordPtlas(l,ptlas_,!built_,ptlasStorage_.Get(),ptlasScratch_.Get(),operations_.Get());built_=true;
    State(l,ptlasArgs_.Get(),Read,Uav);State(l,operations_.Get(),Read,Uav);
    State(l,dispatch_.Get(),IndirectRead,Uav);State(l,blocks_.Get(),Read,Uav);
    State(l,assignments_.Get(),Read,Uav);State(l,blasAddresses_.Get(),Read,Uav);
}

void GpuForest::CollectFrame(FrameWork& f){
    // Keep resource retirement tied to the original slot's full fences.
    f.publication={};
    // Fallback for non-synchronous routes; the VR path already consumed it.
    CollectFeedback(f);
    // Demand belongs to the forest, not to the slot that returned it.
    f.publishDue=residency_.Dirty()||cutChanged_;
}
void GpuForest::CollectFeedback(FrameWork& f){
    if(!f.readbackPending)return;
    f.readbackPending=false;
    if(f.serial<=lastFeedbackSerial_||f.serial<lastPublicationSerial_)return;
    const uint32_t ng=uint32_t(catalog_.groups.size());
    const uint64_t bytes=uint64_t(8+ModelSlots+2*ng)*4;
    void* mapped{};D3D12_RANGE range{0,SIZE_T(bytes)};
    Hr(f.feedback->Map(0,&range,&mapped),"forest feedback map");
    const auto* data=static_cast<const uint32_t*>(mapped);
    // Layout: allocator counters, selection status, species demand, groups, hits.
    const uint32_t failure=data[1]|data[5];
    highWater_=data[2];
    if(failure){f.feedback->Unmap(0,nullptr);Fail("Continental forest GPU allocator or selection overflow");}
    const auto feedback=ApplyFeedback(cuts_,residency_,{data+8,ModelSlots},{data+8+ModelSlots,ng},{data+8+ModelSlots+ng,ng},hitCut_);
    if(f.serial>=lastReportSerial_+72u||!lastReportSerial_){
        uint32_t residentCount=0,readyBlas=0;
        for(auto loaded:loaded_)residentCount+=loaded!=0;
        for(const auto& b:sharedBlas_)readyBlas+=bool(b);
        char line[640];
        std::snprintf(line,sizeof(line),
            "continental_gpu frame=%llu instances=%zu partitions=%zu selected_refs=%u classified_partitions=%u classified_instances=%u resident_groups=%u/%u hit_groups=%u eligible_groups=%u allocated_blas=%u clas_used_bytes=%llu clas_backed_bytes=%llu pose_writes=%llu pose_partitions=%llu pose_copy_bytes=%llu pose_record_cpu_us=%.2f\r\n",
            static_cast<unsigned long long>(f.serial),population_.instances.size(),population_.partitions.size(),
            data[4],data[6],data[7],residentCount,ng,feedback.hitGroups,feedback.eligibleGroups,readyBlas,
            static_cast<unsigned long long>(uint64_t(data[0])*ClasUnit),
            static_cast<unsigned long long>(arena_.BackedBytes()),
            static_cast<unsigned long long>(poseWrites_),static_cast<unsigned long long>(posePartitions_),
            static_cast<unsigned long long>(poseWrites_*40u+posePartitions_*36u),double(poseRecordNs_)/1000.);
        DiagnosticLine(line);lastReportSerial_=f.serial;
        poseWrites_=posePartitions_=poseRecordNs_=0;
    }
    cutChanged_|=feedback.cutChanged;
    f.feedback->Unmap(0,nullptr);
    lastFeedbackSerial_=f.serial;
}
void GpuForest::PrepareFrame(FrameWork& work,const ForestRayFrame& ray){
    if(!work.feedback)work.feedback=Buffer(device_,uint64_t(8+ModelSlots+2*catalog_.groups.size())*4,Dst,D3D12_HEAP_TYPE_READBACK);
    ForestFrame frame{};
    std::memcpy(frame.vp,ray.vp,sizeof(frame.vp));std::memcpy(frame.eyes,ray.eyes,sizeof(frame.eyes));
    frame.counts[0]=uint32_t(population_.instances.size());frame.counts[1]=uint32_t(catalog_.geometry.size());
    frame.counts[2]=uint32_t(catalog_.groups.size());frame.counts[3]=uint32_t(cuts_.models.size());
    frame.params[0]=ray.params[0];frame.params[1]=population_.groundY;
    frame.ptlas[0]=uint32_t(cuts_.variants.size());frame.ptlas[2]=uint32_t(population_.partitions.size());
    frame.ptlas[3]=ray.dimensions[3];
    auto cb=Upload(device_,&frame,sizeof(frame));work.hitConstants=Address(cb.Get());
    work.publication.uploads.push_back(std::move(cb));
    auto rayData=ray;rayData.params[1]=population_.groundY;
    auto rayUpload=Upload(device_,&rayData,sizeof(rayData));work.rayConstants=Address(rayUpload.Get());
    work.publication.uploads.push_back(std::move(rayUpload));work.serial=ray.dimensions[3];
}
void GpuForest::BeginFrame(ID3D12CommandQueue* queue,ID3D12GraphicsCommandList4* l,FrameWork& work,
    const ForestRayFrame& ray){
    // Depth and opaque command lists may be recorded in parallel. Immutable
    // constants exist before recording. Depth owns residency and the single
    // ray draw; Opaque.Tail owns feedback resolve/readback.
    if(work.publishDue){
        auto pub=Publish(queue,l,highWater_);
        work.publication.uploads.insert(work.publication.uploads.end(),std::make_move_iterator(pub.uploads.begin()),std::make_move_iterator(pub.uploads.end()));
        work.publication.retiredBlas=std::move(pub.retiredBlas);
        work.publication.forceClassification=pub.forceClassification;
        lastPublicationSerial_=ray.dimensions[3];
        work.publishDue=false;
    }
    ForestFrame frame{};
    std::memcpy(frame.vp,ray.vp,sizeof(frame.vp));std::memcpy(frame.eyes,ray.eyes,sizeof(frame.eyes));
    frame.params[0]=ray.params[0];frame.params[3]=lastError_!=frame.params[0]?1.f:0.f;
    std::memcpy(frame.flora,ray.flora,sizeof(frame.flora));
    frame.flora[2]=std::clamp(frame.flora[2]/std::max(1.f,population_.fernBakedDensity),0.f,1.f);
    if(!std::equal(lastFlora_.begin(),lastFlora_.end(),frame.flora))frame.params[3]=1.f;
    std::copy_n(frame.flora,4,lastFlora_.begin());
    lastError_=frame.params[0];frame.ptlas[3]=ray.dimensions[3];
    // Same Direct list and submission-owned upload lifetime as the PTLAS.
    PublishPoses(l,work.publication);
    SelectAndBuild(l,frame,work.publication);
    Bind(l,hit_,{groups_.Get(),clusters_.Get(),resident_.Get(),links_.Get()},{samples_.Get(),history_.Get(),eligible_.Get()},work.hitConstants);
    l->SetPipelineState(hit_.pso[0].Get());l->Dispatch((uint32_t(catalog_.groups.size())+127)/128,1,1);Order(l);
}
void GpuForest::BindRay(ID3D12GraphicsCommandList4* l,FrameWork& work,ID3D12RootSignature* root,
    ID3D12Resource* materials,D3D12_GPU_DESCRIPTOR_HANDLE extension){
    l->SetGraphicsRootSignature(root);
    ID3D12Resource* resources[]{ptlasStorage_.Get(),geometry_.Get(),groups_.Get(),clusters_.Get(),resident_.Get(),
        vertices_.Get(),indices_.Get(),instances_.Get(),groupGeometry_.Get(),materials};
    for(uint32_t i=0;i<10;++i)l->SetGraphicsRootShaderResourceView(i,Address(resources[i]));
    l->SetGraphicsRootUnorderedAccessView(10,Address(samples_.Get()));
    l->SetGraphicsRootConstantBufferView(11,work.rayConstants);
    l->SetGraphicsRootDescriptorTable(12,extension);
    l->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
}
void GpuForest::FinishFrame(ID3D12GraphicsCommandList4* l,FrameWork& work){
    Order(l);
    Bind(l,hit_,{groups_.Get(),clusters_.Get(),resident_.Get(),links_.Get()},
        {samples_.Get(),history_.Get(),eligible_.Get()},work.hitConstants);
    const uint32_t ng=uint32_t(catalog_.groups.size());
    l->SetPipelineState(hit_.pso[1].Get());l->Dispatch((ng+127)/128,1,1);Order(l);
    l->SetPipelineState(hit_.pso[2].Get());l->Dispatch((ng+127)/128,1,1);Order(l);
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
