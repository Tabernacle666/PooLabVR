#include "ForestGpu.h"
#include "GrassTufts.h"
#include "ForestBlasPatterns.h"
#include <algorithm>
#include <cstring>
#include <cmath>
#include <cstdio>
#include <bit>
#include <cstddef>
#include <chrono>
#include <numeric>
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
// Explicit research opt-in. Uses the authentic continental grass source,
// real NVAPI CLAS/BLAS, and timestamp queries. Never runs in normal gameplay.
// No mutation of the scene, resident catalogue or shared PTLAS.
class GrassBlasProbe {
    ID3D12Device5* device_;
    ID3D12CommandQueue* queue_;
    ComPtr<ID3D12CommandAllocator> allocator_;
    ComPtr<ID3D12GraphicsCommandList4> list_;
    ComPtr<ID3D12Fence> fence_;
    ComPtr<ID3D12QueryHeap> queries_;
    ComPtr<ID3D12Resource> timestamps_;
    uint64_t signal_{},frequency_{};
public:
    GrassBlasProbe(ID3D12Device5* d,ID3D12CommandQueue* q):device_(d),queue_(q){
        Hr(d->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,IID_PPV_ARGS(&allocator_)),"grass BLAS probe allocator");
        Hr(d->CreateCommandList(0,D3D12_COMMAND_LIST_TYPE_DIRECT,allocator_.Get(),nullptr,IID_PPV_ARGS(&list_)),"grass BLAS probe list");
        Hr(list_->Close(),"grass BLAS probe close");
        Hr(d->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(&fence_)),"grass BLAS probe fence");
        D3D12_QUERY_HEAP_DESC desc{};desc.Type=D3D12_QUERY_HEAP_TYPE_TIMESTAMP;desc.Count=2;
        Hr(d->CreateQueryHeap(&desc,IID_PPV_ARGS(&queries_)),"grass BLAS probe query");
        timestamps_=Buffer(d,16,Dst,D3D12_HEAP_TYPE_READBACK);
        Hr(q->GetTimestampFrequency(&frequency_),"grass BLAS probe frequency");
        Check(frequency_!=0,"grass BLAS probe zero frequency");
    }
    ID3D12GraphicsCommandList4* Begin(){
        Hr(allocator_->Reset(),"grass BLAS probe reset allocator");
        Hr(list_->Reset(allocator_.Get(),nullptr),"grass BLAS probe reset");
        return list_.Get();
    }
    void Start(){list_->EndQuery(queries_.Get(),D3D12_QUERY_TYPE_TIMESTAMP,0);}
    void Stop(){
        Order(list_.Get());
        list_->EndQuery(queries_.Get(),D3D12_QUERY_TYPE_TIMESTAMP,1);
        list_->ResolveQueryData(queries_.Get(),D3D12_QUERY_TYPE_TIMESTAMP,0,2,timestamps_.Get(),0);
    }
    template<class T> static std::vector<T> Readback(ID3D12Resource* r,size_t count){
        void* p{};D3D12_RANGE range{0,count*sizeof(T)};
        Hr(r->Map(0,&range,&p),"grass BLAS probe map");
        std::vector<T> out(count);std::memcpy(out.data(),p,range.End);
        D3D12_RANGE none{};r->Unmap(0,&none);return out;
    }
    double Finish(){
        Hr(list_->Close(),"grass BLAS probe close");
        ID3D12CommandList* lists[]{list_.Get()};queue_->ExecuteCommandLists(1,lists);
        Hr(queue_->Signal(fence_.Get(),++signal_),"grass BLAS probe signal");
        // Null event: NVAPI benchmark waits only here, off the gameplay path.
        Hr(fence_->SetEventOnCompletion(signal_,nullptr),"grass BLAS probe wait");
        Check(fence_->GetCompletedValue()!=UINT64_MAX,"grass BLAS probe device removed");
        const auto t=Readback<uint64_t>(timestamps_.Get(),2);
        return double(t[1]-t[0])*1000./double(frequency_);
    }
    void Run(const SceneData& scene){
        constexpr unsigned Count=128,States=2,Verts=35,Indices=150;
        Check(scene.forestUnderstory.size()==7,"grass BLAS probe source catalogue");
        const auto& range=scene.meshes.ranges.at(scene.forestUnderstory[6].meshes[0]);
        Check(range.vertexCount==Grass::TuftCount*Verts&&range.indexCount==Grass::TuftCount*Indices,
            "grass BLAS probe source layout changed");
        // The nearest actual roots are a spatially coherent aggregate, not
        // 128 unrelated tufts spread across a 10 m stand.
        std::vector<unsigned> nearest(Grass::TuftCount);
        std::iota(nearest.begin(),nearest.end(),0u);
        const auto distance=[](unsigned i){const auto p=Grass::Root(i);return p.x*p.x+p.z*p.z;};
        std::partial_sort(nearest.begin(),nearest.begin()+Count,nearest.end(),
            [&](unsigned a,unsigned b){return distance(a)<distance(b);});
        std::vector<std::array<float,3>> vertices;
        std::vector<uint32_t> indices;
        vertices.reserve(Count*States*Verts);indices.reserve(Count*States*Indices);
        for(unsigned i=0;i<Count;++i){
            const unsigned tuft=nearest[i];const auto root=Grass::Root(tuft);
            for(unsigned state=0;state<States;++state){
                // Two true geometric states with identical topology. The 70
                // degree rotation is a probe input, NOT a final grass recipe.
                const float c=state?.3420201433f:1.f,s=state?.9396926208f:0.f;
                const uint32_t first=range.firstVertex+tuft*Verts;
                for(unsigned v=0;v<Verts;++v){
                    const auto p=scene.meshes.vertices.at(first+v).position;
                    const float z=p.z-root.z;
                    vertices.push_back({p.x,c*p.y-s*z,root.z+s*p.y+c*z});
                }
                for(unsigned j=0;j<Indices;++j){
                    const auto index=scene.meshes.indices.at(range.firstIndex+tuft*Indices+j);
                    Check(index>=first&&index-first<Verts,"grass BLAS probe indices cross tuft");
                    indices.push_back(index-first);
                }
            }
        }
        constexpr uint32_t n=Count*States;
        auto vertexData=Upload(device_,vertices.data(),vertices.size()*sizeof(vertices.front()));
        auto indexData=Upload(device_,indices.data(),indices.size()*sizeof(indices.front()));
        std::vector<TriangleArgs> triangles(n);
        for(uint32_t i=0;i<n;++i){
            auto& a=triangles[i];a.clusterId=i;a.triangleCount=Indices/3;a.vertexCount=Verts;
            a.indexFormat=NVAPI_D3D12_RAYTRACING_MULTI_INDIRECT_CLUSTER_OPERATION_INDEX_FORMAT_32BIT;
            a.indexBufferStride=4;a.vertexBufferStride=12;
            a.baseGeometryIndexAndFlags=NVAPI_D3D12_RAYTRACING_MULTI_INDIRECT_CLUSTER_OPERATION_GEOMETRY_FLAG_CULL_DISABLE|
                NVAPI_D3D12_RAYTRACING_MULTI_INDIRECT_CLUSTER_OPERATION_GEOMETRY_FLAG_OPAQUE;
            a.vertexBuffer=Address(vertexData.Get())+uint64_t(i)*Verts*12;
            a.indexBuffer=Address(indexData.Get())+uint64_t(i)*Indices*4;
        }
        auto triangleData=Upload(device_,triangles.data(),triangles.size()*sizeof(TriangleArgs));
        ClusterInput ci{};ci.maxArgCount=n;
        ci.flags=NVAPI_D3D12_RAYTRACING_MULTI_INDIRECT_CLUSTER_OPERATION_FLAG_FAST_TRACE;
        ci.type=NVAPI_D3D12_RAYTRACING_MULTI_INDIRECT_CLUSTER_OPERATION_TYPE_BUILD_CLAS_FROM_TRIANGLES;
        ci.mode=NVAPI_D3D12_RAYTRACING_MULTI_INDIRECT_CLUSTER_OPERATION_MODE_IMPLICIT_DESTINATIONS;
        ci.trianglesDesc.vertexFormat=DXGI_FORMAT_R32G32B32_FLOAT;
        ci.trianglesDesc.maxUniqueGeometryCountPerArg=1;ci.trianglesDesc.maxGeometryIndexValue=0;
        ci.trianglesDesc.maxVertexCountPerArg=Verts;ci.trianglesDesc.maxTriangleCountPerArg=Indices/3;
        ci.trianglesDesc.maxTotalVertexCount=n*Verts;ci.trianglesDesc.maxTotalTriangleCount=n*(Indices/3);
        const auto cr=QueryCluster(device_,ci);
        auto clas=Buffer(device_,cr.resultDataMaxSizeInBytes,As,D3D12_HEAP_TYPE_DEFAULT,true);
        auto scratch=Buffer(device_,cr.scratchDataSizeInBytes,Uav,D3D12_HEAP_TYPE_DEFAULT,true);
        auto addresses=Buffer(device_,n*8ull,Uav,D3D12_HEAP_TYPE_DEFAULT,true);
        auto sizes=Buffer(device_,n*4ull,Uav,D3D12_HEAP_TYPE_DEFAULT,true);
        auto addressRead=Buffer(device_,n*8ull,Dst,D3D12_HEAP_TYPE_READBACK);
        auto sizeRead=Buffer(device_,n*4ull,Dst,D3D12_HEAP_TYPE_READBACK);
        auto* l=Begin();Start();
        RecordCluster(l,ci,Address(clas.Get()),Address(scratch.Get()),{Address(addresses.Get()),8},
            {Address(sizes.Get()),4},{Address(triangleData.Get()),sizeof(TriangleArgs)});
        Stop();State(l,addresses.Get(),Uav,Src);State(l,sizes.Get(),Uav,Src);
        l->CopyBufferRegion(addressRead.Get(),0,addresses.Get(),0,n*8ull);
        l->CopyBufferRegion(sizeRead.Get(),0,sizes.Get(),0,n*4ull);
        const double clasMs=Finish();
        const auto va=Readback<uint64_t>(addressRead.Get(),n);
        const auto cs=Readback<uint32_t>(sizeRead.Get(),n);
        uint64_t totalClas=0;
        for(unsigned i=0;i<n;++i){Check(va[i]&&cs[i],"grass BLAS probe invalid CLAS");totalClas+=cs[i];}
        char line[512];
        std::snprintf(line,sizeof(line),"grass_blas_probe clas=%u triangles_per_clas=50 actual_bytes=%llu reserved_bytes=%llu scratch_bytes=%llu gpu_ms=%.6f\r\n",
            n,(unsigned long long)totalClas,(unsigned long long)cr.resultDataMaxSizeInBytes,
            (unsigned long long)cr.scratchDataSizeInBytes,clasMs);DiagnosticLine(line);
        // Only this research readback is synchronous. Production will use the
        // GPU address table directly. Measure actual BLAS build, not CPU setup.
        for(unsigned refs:{1u,4u,8u,12u,16u,32u,64u,128u}){
            const unsigned combinations=BlasPatterns::Count(refs,4096u);
            for(unsigned batch:{1u,16u,64u,256u,4096u}){
                if(batch>combinations)continue;
                // Compare identical first batch of patterns. The large batch
                // constructs all 4096 when the combinatorial space allows it.
                std::vector<uint64_t> refsData(size_t(batch)*refs);
                for(unsigned b=0;b<batch;++b)for(unsigned j=0;j<refs;++j)
                    refsData[size_t(b)*refs+j]=va[2u*j+BlasPatterns::State(refs,b,j)];
                auto gpuRefs=Upload(device_,refsData.data(),refsData.size()*8ull);
                std::vector<BlasArgs> args(batch);
                for(unsigned b=0;b<batch;++b)args[b]={refs,0,Address(gpuRefs.Get())+uint64_t(b)*refs*8};
                auto gpuArgs=Upload(device_,args.data(),args.size()*sizeof(BlasArgs));
                auto input=BlasInput(refs);input.maxArgCount=batch;input.clasDesc={batch*refs,refs};
                const auto req=QueryCluster(device_,input);
                auto result=Buffer(device_,req.resultDataMaxSizeInBytes,As,D3D12_HEAP_TYPE_DEFAULT,true);
                auto work=Buffer(device_,req.scratchDataSizeInBytes,Uav,D3D12_HEAP_TYPE_DEFAULT,true);
                auto outVa=Buffer(device_,batch*8ull,Uav,D3D12_HEAP_TYPE_DEFAULT,true);
                auto outSize=Buffer(device_,batch*4ull,Uav,D3D12_HEAP_TYPE_DEFAULT,true);
                auto read=Buffer(device_,batch*4ull,Dst,D3D12_HEAP_TYPE_READBACK);
                // Five passes; first is cold, next four show repeated build
                // variance. No result is used for drawing in this experiment.
                std::array<double,5> timings{};
                for(unsigned repeat=0;repeat<timings.size();++repeat){
                    l=Begin();
                    if(repeat)State(l,outSize.Get(),Src,Uav);
                    Start();
                    RecordCluster(l,input,Address(result.Get()),Address(work.Get()),{Address(outVa.Get()),8},
                        {Address(outSize.Get()),4},{Address(gpuArgs.Get()),sizeof(BlasArgs)});
                    Stop();State(l,outSize.Get(),Uav,Src);
                    l->CopyBufferRegion(read.Get(),0,outSize.Get(),0,batch*4ull);
                    timings[repeat]=Finish();
                }
                const auto bs=Readback<uint32_t>(read.Get(),batch);
                uint64_t sum=0;uint32_t min=UINT32_MAX,max=0;
                for(auto size:bs){Check(size!=0,"grass BLAS probe invalid BLAS");sum+=size;min=std::min(min,size);max=std::max(max,size);}
                const double cold=timings[0];std::sort(timings.begin()+1,timings.end());
                std::snprintf(line,sizeof(line),"grass_blas_probe refs=%u batch=%u actual_bytes=%llu min_bytes=%u max_bytes=%u reserved_bytes=%llu scratch_bytes=%llu cold_gpu_ms=%.6f warm_median_gpu_ms=%.6f warm_max_gpu_ms=%.6f\r\n",
                    refs,batch,(unsigned long long)sum,min,max,(unsigned long long)req.resultDataMaxSizeInBytes,
                    (unsigned long long)req.scratchDataSizeInBytes,cold,(timings[2]+timings[3])*.5,timings[4]);
                DiagnosticLine(line);
            }
        }
    }
};
}
Publication GpuForest::Initialize(ID3D12Device5* device,ID3D12CommandQueue* queue,ID3D12GraphicsCommandList4* l,
    const SceneData& scene,std::shared_ptr<const Population> population,const ShaderLoader& shader){
    Check(!device_,"forest already initialized");device_=device;
    // Explicit developer experiment only. Normal sessions never enter it.
    wchar_t probeFlag[2]{};
    if(GetEnvironmentVariableW(L"OASIS_GRASS_BLAS_PROBE",probeFlag,2)==1&&probeFlag[0]==L'1')
        GrassBlasProbe(device,queue).Run(scene);
    catalog_=BuildCatalog(scene);
    primaryGroups_=uint32_t(catalog_.groups.size()-catalog_.grassAuxiliaryOrigins.size());
    const uint32_t primaryClusters=std::min(catalog_.grassInteractiveFirst,uint32_t(catalog_.clusters.size()));
    const uint32_t primaryVertices=uint32_t(catalog_.vertices.size())-catalog_.grassInteractiveVertices;
    const uint32_t primaryIndices=uint32_t(catalog_.indices.size())-catalog_.grassInteractiveIndices;
    // Only primary root groups are admitted by Init. The mutation palette
    // remains in its separate virtual tail, admitted by actual contacts.
    residency_.Init(std::span<const Group>(catalog_.groups).first(primaryGroups_),
        std::span<const Cluster>(catalog_.clusters).first(primaryClusters),primaryVertices,primaryIndices,
        0,0,Invalid,0,{},true);
    cuts_=BuildCuts(catalog_,residency_);
    source_=std::move(population);
    Check(bool(source_),"forest source population");
    population_=BuildPartitions(*source_,cuts_,0x1000000u);
    // A renderer reconfiguration must not undo a session's mutations.
    for(const auto& [id,pose]:source_->orientations)SetOrientation(id,pose.yaw,pose.pitch,pose.roll);
    dirtyPoses_.clear(); // the initial uploads below already contain the poses
    if(catalog_.grassInteractiveFirst!=Invalid){
        for(const auto& [id,state]:source_->crushedGrass)if(!state.empty()){
            const auto row=RegisterGrassStand(id);if(row!=Invalid)dirtyGrass_.push_back(row);
        }
    }
    char disable[4]{};
    diagnostics_=!(GetEnvironmentVariableA("OASIS_MG2_TELEMETRY",disable,4)==1&&disable[0]=='0');
    if(FAILED(queue->GetTimestampFrequency(&timestampHz_)))diagnostics_=false;
    ptlas_=PlanPtlas(device_,population_);

    const uint32_t ng=uint32_t(catalog_.groups.size()),nc=std::min(catalog_.grassInteractiveFirst,uint32_t(catalog_.clusters.size())),
        nv=uint32_t(cuts_.variants.size()),ni=uint32_t(population_.instances.size());
    sharedBlas_.resize(nv);
    sourceAcceleration_=PlanAcceleration(device_,catalog_,cuts_,primaryGroups_);
    arena_.Init(device_,sourceAcceleration_.arenaUnits);
    sourceLoaded_.resize(primaryGroups_);sourceDemand_.resize(primaryGroups_);
    Publication out;
    auto init=[&](uint64_t bytes,const void* data,D3D12_RESOURCE_STATES state,bool writable){
        auto b=Buffer(device_,bytes,Dst,D3D12_HEAP_TYPE_DEFAULT,writable);
        Copy(device_,l,out,b.Get(),0,data,size_t(bytes));State(l,b.Get(),Dst,state);return b;
    };
    auto immutable=[&](const auto& v){return init(v.size()*sizeof(v.front()),v.data(),Read,false);};
    auto zero=[&](uint64_t bytes,D3D12_RESOURCE_STATES state=Uav){return init(bytes,nullptr,state,true);};
    auto scratch=[&](uint64_t bytes,D3D12_RESOURCE_STATES state=Uav){return Buffer(device_,bytes,state,D3D12_HEAP_TYPE_DEFAULT,true);};
    geometry_=immutable(catalog_.geometry);groups_=immutable(catalog_.groups);nextCluster_=nc;
    clusterArena_.Init(device_,catalog_.clusters.size()*sizeof(Cluster),Read,D3D12_RESOURCE_FLAG_NONE);
    clusterArena_.EnsureBytes(device_,queue,uint64_t(nc)*sizeof(Cluster));
    clusters_=clusterArena_.Resource();
    State(l,clusters_.Get(),Read,Dst);
    Copy(device_,l,out,clusters_.Get(),0,catalog_.clusters.data(),uint64_t(nc)*sizeof(Cluster));
    State(l,clusters_.Get(),Dst,Read);
    nodes_=immutable(catalog_.nodes);instances_=immutable(population_.instances);groupGeometry_=immutable(cuts_.groupGeometry);
    links_=immutable(BuildHitLinks(catalog_));
    // Both source and mutation payloads have stable virtual address spaces.
    // Source groups occupy the compact primary pool; mutation fragments
    // start at the original primary boundary without mapping the gap.
    nextVertex_=primaryVertices;nextIndex_=primaryIndices;
    vertexArena_.Init(device_,catalog_.vertices.size()*sizeof(Vertex),Read,D3D12_RESOURCE_FLAG_NONE);
    indexArena_.Init(device_,catalog_.indices.size()*sizeof(uint32_t),Read,D3D12_RESOURCE_FLAG_NONE);
    vertices_=vertexArena_.Resource();indices_=indexArena_.Resource();
    addressArena_.Init(device_,catalog_.clusters.size()*8ull,Uav,D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS);
    addressArena_.EnsureBytes(device_,queue,uint64_t(nc)*8);
    clasAddresses_=addressArena_.Resource();
    auto table=residency_.Table();table.resize(ng,ResidentGroup{0,0,0,0});
    resident_=immutable(table);
    sourceSizes_=scratch(uint64_t(nc)*4);
    sourceTemporaryAddresses_=scratch(uint64_t(nc)*8);
    sourceRanges_=zero(16ull+uint64_t(primaryGroups_)*8);
    sourceGaps_=scratch(uint64_t(primaryGroups_+1)*8);
    partitions_=init(population_.partitions.size()*sizeof(Partition),population_.partitions.data(),Uav,true);
    blasAddresses_=zero(uint64_t(nv)*8);
    grassOverrides_=zero(uint64_t(ni)*16);
    grassDemand_=zero(uint64_t(ni)*4);
    const uint64_t grassCapacity=std::count_if(population_.instances.begin(),population_.instances.end(),[](const Instance& i){return i.species==14u;});
    const uint64_t affectedWords=std::max<uint64_t>(1,grassCapacity*GrassAffectedStride());
    Check(affectedWords<=UINT32_MAX,"grass affected group index ABI");
    grassAffectedArena_.Init(device_,affectedWords*4,Read,D3D12_RESOURCE_FLAG_NONE);
    blocks_=scratch(uint64_t(population_.blocks)*16);dispatch_=zero(16);status_=zero(16);
    assignments_=scratch(uint64_t(ni)*4);groupDemand_=zero(uint64_t(ng)*4);speciesDemand_=zero(ModelSlots*4);
    previous_=scratch(uint64_t(ni)*8);
    ptlasStorage_=scratch(ptlas_.requirements.resultDataMaxSizeInBytes,As);ptlasScratch_=scratch(ptlas_.requirements.scratchDataSizeInBytes);
    ptlasArgs_=scratch(ptlas_.initialArgsBytes+ptlas_.updateArgsBytes);operations_=zero(64);
    samples_=scratch((uint64_t(ng)+128)*4);history_=zero(uint64_t(ng)*32);eligible_=zero(uint64_t(ng)*4);

    select_=Pipeline(device_,shader,8,8,false,false,{L"ForestClear",L"ForestPartitionSetup",L"ForestDispatchShape",L"ForestSelect",L"ForestPartitionAggregate"});
    assign_=Pipeline(device_,shader,7,3,false,true,{L"ForestPtlasReset",L"ForestAssignBlas",L"ForestPtlasFinalize"});
    hit_=Pipeline(device_,shader,5,3,false,false,{L"ForestHitClear",L"ForestHitPropagate",L"ForestHitResolve"});
    sourceAllocator_=Pipeline(device_,shader,2,3,true,false,{L"ForestClasAllocate"});
    refine_=Pipeline(device_,shader,12,9,false,true,{L"ForestSeed",L"ForestParents",L"ForestChanged",
        L"ForestAvailability",L"ForestAssemble",L"ForestRefineReset",L"ForestResident"});
    graph_.Create(device_,refine_.root.Get(),shader(L"ForestRefineGraph"),"continental");
    D3D12_INDIRECT_ARGUMENT_DESC arg{};arg.Type=D3D12_INDIRECT_ARGUMENT_TYPE_DISPATCH;
    D3D12_COMMAND_SIGNATURE_DESC signature{12,1,&arg,0};
    Hr(device_->CreateCommandSignature(&signature,nullptr,IID_PPV_ARGS(&dispatchSignature_)),"forest dispatch indirect signature");
    const uint32_t nm=uint32_t(cuts_.models.size());
    std::vector<uint32_t> data(2ull*primaryGroups_,Invalid);
    variantBase_=uint32_t(data.size());data.resize(data.size()+4ull*nv);
    auto meta=cuts_.Metadata();
    for(uint32_t i=0;i<nv;++i){
        const auto& v=cuts_.variants[i];if(v.merged)continue;
        const auto& m=cuts_.models[v.species];
        const auto b=variantBase_+4*i;
        data[b]=uint32_t(data.size());data[b+1]=uint32_t(v.groups.size());
        data.insert(data.end(),v.groups.begin(),v.groups.end());
        data[b+2]=uint32_t(data.size());data[b+3]=uint32_t(v.clusters.size());
        data.insert(data.end(),v.clusters.begin(),v.clusters.end());
        for(auto g:v.groups)data.at(2*g+1)=std::min(data[2*g+1],i+1);
        if(i==m.first)meta[2*nm+i][1]=1;
        if(i==m.first+m.count-1&&m.mergedIndex!=Invalid){data[b+1]=0;continue;}
        // Fixed cut recipes are metadata. Their shared BLAS is admitted
        // only after every required primary group is resident.
    }
    for(uint32_t i=0;i<nm;++i){
        const auto& model=cuts_.models[i];
        auto start=uint32_t(data.size());
        for(auto g:model.groups){
            data.at(2*g)=i;
            const auto& group=catalog_.groups[g];maxDepth_=std::max(maxDepth_,group.depth);
            for(uint32_t j=0;j<group.clusterCount;++j)data.push_back(group.firstCluster+j);
        }
        if(model.mergedIndex==Invalid)continue;
        uint32_t count=uint32_t(data.size())-start;
        Check(totalRefs_<=UINT32_MAX-count,"forest merged reference ABI");
        jobs_.push_back({i,Invalid,start,count,0,0,totalRefs_,0,0,count});
        totalRefs_+=count;maxRefs_=std::max(maxRefs_,count);
    }
    sharedJobs_=uint32_t(jobs_.size());
    Check(sharedJobs_!=0,"forest has no adaptive geometry");
    uint64_t palette=0;
    for(const auto& recipe:catalog_.grassRecipes)palette+=std::max<size_t>(1,recipe.fragments.size());
    Check(palette+2*catalog_.grassRecipes.size()<=UINT32_MAX,"grass mutation palette capacity");
    remapStride_=uint32_t(palette+2*catalog_.grassRecipes.size());
    maxRefs_=std::max(maxRefs_,uint32_t(palette));
    metadata_=init(meta.size()*16,meta.data(),Read,true);
    data_=immutable(data);
    open_=zero(8ull*primaryGroups_);control_=zero(4ull*(4+nm));
    remapBuffer_=immutable(std::vector<uint32_t>{0});
    ResizeJobs(l,out);
    PublishSource(queue,l,out,0);
    out.forceClassification=true;return out;
}

// Source admission is a separate resource-management control plane. GPU
// selection, merged-cut assembly, indirect builds and PTLAS publication
// continue against the resident DAG every frame, including without telemetry.
void GpuForest::CollectSourceDemand(FrameWork& f){
    if(!f.sourceFeedbackPending)return;
    f.sourceFeedbackPending=false;
    if(f.serial<=sourceDemandSerial_)return;
    const SIZE_T bytes=16+SIZE_T(primaryGroups_)*4;
    D3D12_RANGE read{0,bytes},none{};void* ptr{};
    Hr(f.sourceFeedback->Map(0,&read,&ptr),"forest source residency feedback");
    const auto* words=static_cast<const uint32_t*>(ptr);
    const uint32_t failure=words[1],high=words[2];
    std::copy_n(words+4,primaryGroups_,sourceDemand_.begin());
    f.sourceFeedback->Unmap(0,&none);
    Check(!failure&&high<=sourceAcceleration_.arenaUnits,"forest source CLAS allocator failure");
    if(f.serial>=sourcePublicationSerial_)sourceHighWater_=high;
    sourceDemandSerial_=f.serial;
}
void GpuForest::PublishSource(ID3D12CommandQueue* queue,ID3D12GraphicsCommandList4* l,Publication& p,uint64_t serial){
    if(sourceDemandSerial_>sourceAppliedSerial_){
        residency_.Advance(sourceDemand_);
        sourceAppliedSerial_=sourceDemandSerial_;
    }
    if(!residency_.Dirty())return;
    const auto& table=residency_.Table();
    const auto& pending=residency_.Pending();
    std::vector<uint32_t> removed;
    for(uint32_t g=0;g<primaryGroups_;++g)
        if(sourceLoaded_[g]&&!table[g].Loaded()){removed.push_back(g);sourceLoaded_[g]=0;}
    std::vector<uint32_t> newVariants,retiredVariants;
    uint32_t maxReferences=0;uint64_t blasScratchBytes=0;
    for(uint32_t i=0;i<cuts_.variants.size();++i){
        const auto& v=cuts_.variants[i];
        if(v.merged)continue;
        const auto& m=cuts_.models[v.species];
        if(i==m.first+m.count-1&&m.mergedIndex!=Invalid)continue;
        const bool resident=std::all_of(v.groups.begin(),v.groups.end(),[&](uint32_t g){return table.at(g).Loaded();});
        if(!resident&&sharedBlas_[i]){
            // All previous ray consumers are ordered before this Direct
            // submission. Keep the resource leased through its replacement.
            p.uploads.push_back(std::move(sharedBlas_[i]));retiredVariants.push_back(i);
        }else if(resident&&!sharedBlas_[i]){
            const auto n=uint32_t(v.clusters.size());
            const auto size=QueryCluster(device_,BlasInput(n));
            sharedBlas_[i]=Buffer(device_,size.resultDataMaxSizeInBytes,As,D3D12_HEAP_TYPE_DEFAULT,true);
            maxReferences=std::max(maxReferences,n);
            blasScratchBytes=std::max(blasScratchBytes,uint64_t(size.scratchDataSizeInBytes));
            newVariants.push_back(i);
        }
    }
    // Invalidate old fixed-cut availability before the selection pass.
    // This cannot overwrite GPU-owned merged metadata.
    if(!retiredVariants.empty()){
        State(l,metadata_.Get(),Read,Dst);
        const uint32_t zero=0;
        auto flag=Upload(device_,&zero,sizeof(zero));
        for(auto i:retiredVariants)
            l->CopyBufferRegion(metadata_.Get(),uint64_t(cuts_.models.size()*2+i)*16+4,flag.Get(),0,4);
        State(l,metadata_.Get(),Dst,Read);p.uploads.push_back(std::move(flag));
    }
    if(!removed.empty())p.forceClassification=true;
    const auto backed=arena_.EnsureBacking(device_,queue,sourceHighWater_,pending,sourceAcceleration_);
    uint64_t nextHigh=sourceHighWater_;
    for(const auto& t:pending)nextHigh+=sourceAcceleration_.groups.at(t.group).maximumUnits;
    sourceHighWater_=uint32_t(std::min(nextHigh,sourceAcceleration_.arenaUnits));
    const AllocatorPipeline allocator{sourceAllocator_.root.Get(),sourceAllocator_.pso[0].Get()};
    // The same sparse CLAS allocator used before #245: build, measure,
    // allocate actual GPU sizes and MOVE. Scratch is submission-owned.
    constexpr size_t batchSize=8;
    ComPtr<ID3D12Resource> temporary,scratch;
    if(!pending.empty()){
        temporary=Buffer(device_,sourceAcceleration_.temporaryStride*std::min(batchSize,pending.size()),As,D3D12_HEAP_TYPE_DEFAULT,true);
        scratch=Buffer(device_,sourceAcceleration_.scratchBytes,Uav,D3D12_HEAP_TYPE_DEFAULT,true);
    }
    const ClasBuffers buffers{vertices_.Get(),indices_.Get(),temporary.Get(),scratch.Get(),sourceSizes_.Get(),
        sourceTemporaryAddresses_.Get(),clasAddresses_.Get(),sourceRanges_.Get(),sourceGaps_.Get(),arena_.Resource()};
    if(!removed.empty())p.uploads.push_back(RecordClasRelease(device_,l,catalog_,removed,buffers,allocator,backed,primaryGroups_));
    if(!pending.empty()){
        State(l,vertices_.Get(),Read,Dst);State(l,indices_.Get(),Read,Dst);
        for(const auto& t:pending){
            const uint64_t vb=uint64_t(t.mapping.vertexBase)*sizeof(Vertex),ib=uint64_t(t.mapping.indexBase)*4;
            const uint64_t vBytes=uint64_t(t.vertices)*sizeof(Vertex),iBytes=uint64_t(t.indices)*4;
            vertexArena_.EnsureRange(device_,queue,vb,vBytes);
            indexArena_.EnsureRange(device_,queue,ib,iBytes);
            Copy(device_,l,p,vertices_.Get(),vb,catalog_.vertices.data()+t.mapping.vertexSource,size_t(vBytes));
            Copy(device_,l,p,indices_.Get(),ib,catalog_.indices.data()+t.mapping.indexSource,size_t(iBytes));
            sourceLoaded_[t.group]=1;p.addedClas+=catalog_.groups[t.group].clusterCount;
        }
        State(l,vertices_.Get(),Dst,Read);State(l,indices_.Get(),Dst,Read);
        for(size_t i=0;i<pending.size();i+=batchSize){
            auto batch=std::span<const Residency::Transfer>(pending).subspan(i,std::min(batchSize,pending.size()-i));
            auto uploads=RecordClasBatch(device_,l,catalog_,cuts_,sourceAcceleration_,batch,buffers,allocator,backed);
            p.uploads.insert(p.uploads.end(),std::make_move_iterator(uploads.begin()),std::make_move_iterator(uploads.end()));
        }
        p.uploads.push_back(std::move(temporary));p.uploads.push_back(std::move(scratch));
    }
    if(!newVariants.empty()){
        auto refs=Buffer(device_,uint64_t(maxReferences)*8,Dst);
        auto scratchBlas=Buffer(device_,blasScratchBytes,Uav,D3D12_HEAP_TYPE_DEFAULT,true);
        auto sizes=Buffer(device_,uint64_t(cuts_.variants.size())*4,Uav,D3D12_HEAP_TYPE_DEFAULT,true);
        for(auto i:newVariants)
            p.uploads.push_back(RecordSharedBlas(device_,l,cuts_.variants[i],clasAddresses_.Get(),refs.Get(),
                sharedBlas_[i].Get(),scratchBlas.Get(),blasAddresses_.Get(),sizes.Get(),i));
        p.uploads.push_back(std::move(refs));p.uploads.push_back(std::move(scratchBlas));p.uploads.push_back(std::move(sizes));
    }
    for(const auto& model:cuts_.models)Check(bool(sharedBlas_[model.first]),"forest persistent coarse BLAS unavailable");
    State(l,resident_.Get(),Read,Dst);
    Copy(device_,l,p,resident_.Get(),0,table.data(),table.size()*sizeof(ResidentGroup));
    State(l,resident_.Get(),Dst,Read);
    char line[256];std::snprintf(line,sizeof(line),
        "mg2_source_residency frame=%llu groups=%u/%u admitted=%zu retired=%zu clasBacked=%llu payloadBacked=%llu admissionReadback=%llu\r\n",
        static_cast<unsigned long long>(serial),residency_.Resident(),primaryGroups_,pending.size(),removed.size(),
        static_cast<unsigned long long>(arena_.BackedBytes()),
        static_cast<unsigned long long>(vertexArena_.BackedBytes()+indexArena_.BackedBytes()),
        static_cast<unsigned long long>(16ull+4ull*primaryGroups_));
    DiagnosticLine(line);
    residency_.Published();sourcePublicationSerial_=serial;
}

// Re-size only on admission of scene identities. Two destinations retain
// the prior PTLAS dependency while a replacement is being constructed.
void GpuForest::ResizeJobs(ID3D12GraphicsCommandList4* l,Publication& p,bool trim){
    const auto count=uint32_t(jobs_.size());
    build_=BlasInput(maxRefs_);
    build_.mode=NVAPI_D3D12_RAYTRACING_MULTI_INDIRECT_CLUSTER_OPERATION_MODE_EXPLICIT_DESTINATIONS;
    build_.maxArgCount=count;build_.clasDesc={totalRefs_,maxRefs_};
    auto req=QueryCluster(device_,build_);
    const auto ensure=[&](ComPtr<ID3D12Resource>& b,uint64_t bytes,bool clear=false){
        if(b&&b->GetDesc().Width>=bytes&&(!trim||clear||b->GetDesc().Width<=std::max<uint64_t>(bytes,256)))return;
        auto next=Buffer(device_,bytes,clear?Dst:Uav,D3D12_HEAP_TYPE_DEFAULT,true);
        if(clear){
            Copy(device_,l,p,next.Get(),0,nullptr,bytes);
            if(b){
                State(l,b.Get(),Uav,Src);
                l->CopyBufferRegion(next.Get(),0,b.Get(),0,b->GetDesc().Width);
            }
            State(l,next.Get(),Dst,Uav);
        }
        if(b)p.uploads.push_back(std::move(b));
        b=std::move(next);
    };
    ensure(grassRefs_,8ull*totalRefs_);ensure(grassScratch_,req.scratchDataSizeInBytes);
    ensure(grassDestinations_,8ull*count);ensure(grassSizes_,4ull*count);
    ensure(args_,16ull*count);ensure(cache_,16ull*count,true);
    while(banks_.size()<count){
        // Each object has a proven upper bound independent of other species.
        // A new tire track never relocates the previous PTLAS destinations.
        auto& j=jobs_[banks_.size()];
        auto& stride=destinationBytes_[j.limit];
        if(!stride){
            auto input=BlasInput(j.limit);input.mode=build_.mode;
            const auto bytes=QueryCluster(device_,input).resultDataMaxSizeInBytes;
            Check(bytes&&bytes<(UINT64_MAX/2-255),"forest explicit BLAS capacity");
            stride=(bytes+255u)&~255ull;
        }
        auto b=Buffer(device_,2*stride,As,D3D12_HEAP_TYPE_DEFAULT,true);
        j.dest0=Address(b.Get());j.dest1=j.dest0+stride;
        banks_.push_back(std::move(b));
    }
    if(jobsBuffer_)p.uploads.push_back(std::move(jobsBuffer_));
    jobsBuffer_=Upload(device_,jobs_.data(),sizeof(Job)*count);
}
void GpuForest::Refine(ID3D12GraphicsCommandList4* l,Publication& p,ID3D12Resource* sourceFeedback){
    const uint32_t n=uint32_t(jobs_.size()),width=std::min(n,65535u);
    auto va=Address(grassRefs_.Get());
    uint32_t config[]{primaryGroups_,uint32_t(cuts_.models.size()),uint32_t(cuts_.variants.size()),n,
        uint32_t(va),uint32_t(va>>32),catalog_.grassSourceFirst,totalRefs_,variantBase_,0,sharedJobs_,width};
    auto cb=Upload(device_,config,sizeof(config));
    for(auto* b:{clasAddresses_.Get(),speciesDemand_.Get(),eligible_.Get(),groupDemand_.Get(),grassDemand_.Get()})State(l,b,Uav,Read);
    State(l,metadata_.Get(),Read,Uav);
    Bind(l,refine_,{groups_.Get(),clusters_.Get(),links_.Get(),groupDemand_.Get(),speciesDemand_.Get(),
        eligible_.Get(),clasAddresses_.Get(),data_.Get(),jobsBuffer_.Get(),grassDemand_.Get(),remapBuffer_.Get(),resident_.Get()},
        {open_.Get(),metadata_.Get(),blasAddresses_.Get(),grassOverrides_.Get(),grassRefs_.Get(),args_.Get(),
         grassDestinations_.Get(),control_.Get(),cache_.Get()},Address(cb.Get()));
    p.uploads.push_back(std::move(cb));
    auto pass=[&](uint32_t i,uint32_t groups){
        const uint32_t w=std::min(groups,65535u);
        l->SetPipelineState(refine_.pso[i].Get());l->Dispatch(w,(groups+w-1)/w,1);Order(l);
    };
    const uint32_t grid=(primaryGroups_+127)/128;
    pass(5,1);
    usedGraph_=grid<=65535u*256u&&graph_.Run(l,std::min(grid,65535u),(grid+65534)/65535);
    if(!usedGraph_)pass(0,grid);else Order(l);
    for(uint32_t d=0;d<maxDepth_;++d){
        l->SetComputeRoot32BitConstant(22,d,0);pass(1,grid);
    }
    // Capture requests before clamping to physical residency. This transfer
    // is consumed only after the owning frame fence, by resource admission.
    // No cut/argument/address readback is used by the current GPU build.
    if(sourceFeedback){
        State(l,open_.Get(),Uav,Src);
        l->CopyBufferRegion(sourceFeedback,16,open_.Get(),0,uint64_t(primaryGroups_)*4);
        State(l,open_.Get(),Src,Uav);
        State(l,sourceRanges_.Get(),Uav,Src);
        l->CopyBufferRegion(sourceFeedback,0,sourceRanges_.Get(),0,16);
        State(l,sourceRanges_.Get(),Src,Uav);
    }
    pass(6,grid);pass(2,grid);pass(3,(config[2]+63)/64);pass(4,n);
    for(auto* b:{args_.Get(),control_.Get(),grassRefs_.Get()})State(l,b,Uav,Read);
    Stamp(l,3);
    RecordCluster(l,build_,0,Address(grassScratch_.Get()),{Address(grassDestinations_.Get()),8},
        {Address(grassSizes_.Get()),4},{Address(args_.Get()),sizeof(BlasArgs)},Address(control_.Get()));
    Order(l);
    Stamp(l,4);
    State(l,metadata_.Get(),Uav,Read);
    for(auto* b:{args_.Get(),control_.Get(),grassRefs_.Get(),clasAddresses_.Get(),speciesDemand_.Get(),
        eligible_.Get(),groupDemand_.Get(),grassDemand_.Get()})State(l,b,Read,Uav);
}
bool GpuForest::SetOrientation(uint32_t id,float yaw,float pitch,float roll){
    if(!source_||!id||!std::isfinite(yaw)||!std::isfinite(pitch)||!std::isfinite(roll))return false;
    const auto& catalogue=source_->instances;
    const auto it=std::lower_bound(catalogue.begin(),catalogue.end(),id,
        [](const Instance& i,uint32_t key){return i.id<key;});
    if(it==catalogue.end()||it->id!=id)return false;
    const auto index=population_.SortedIndex(*it);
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
uint32_t GpuForest::RegisterGrassStand(uint32_t id){
    if(const auto it=grassRows_.find(id);it!=grassRows_.end())return it->second;
    const auto& v=source_->instances;
    const auto it=std::lower_bound(v.begin(),v.end(),id,[](const Instance& i,uint32_t key){return i.id<key;});
    if(it==v.end()||it->id!=id||it->species!=14u)return Invalid;
    const auto slot=population_.SortedIndex(*it);if(slot==Invalid)return Invalid;
    const bool reuse=!freeGrassRows_.empty();
    const uint32_t row=reuse?freeGrassRows_.back():uint32_t(grassStands_.size());
    if(reuse)freeGrassRows_.pop_back();
    GrassStand stand{};stand.id=id;stand.slot=slot;
    stand.affected.resize(GrassAffectedStride());
    if(const auto states=source_->crushedGrass.find(id);states!=source_->crushedGrass.end())
        for(const auto& [tuft,direction]:states->second)MarkGrassAffected(stand,tuft,direction);
    if(reuse)grassStands_[row]=std::move(stand);else grassStands_.push_back(std::move(stand));
    grassRows_.emplace(id,row);return row;
}
void GpuForest::MarkGrassAffected(GrassStand& stand,uint16_t tuft,uint8_t direction){
    Grass::MarkAffected(stand.affected,catalog_.grassTuftGroups.at(tuft),catalog_.grassTuftPoseDisplacement.at(tuft).at(direction));
}
void GpuForest::RetireGrassStand(uint32_t id){
    source_->crushedGrass.erase(id);
    const auto it=grassRows_.find(id);if(it==grassRows_.end())return;
    const uint32_t row=it->second;
    retiredGrassSlots_.push_back(grassStands_[row].slot);
    grassStands_[row]=GrassStand{};grassRows_.erase(it);freeGrassRows_.push_back(row);
    dirtyGrass_.push_back(row);
}
void GpuForest::SetTireMarkMode(Grass::TrailMode mode){
    if(!source_||source_->grassTrail.Mode()==mode)return;
    for(const auto id:source_->grassTrail.SetMode(mode))RetireGrassStand(id);
    if(mode==Grass::TrailMode::Off)resetGrassPalette_=true;
}
void GpuForest::TouchGrassStand(uint32_t id){
    if(!source_||!grassRows_.contains(id))return;
    if(const auto evicted=source_->grassTrail.Touch(id))RetireGrassStand(*evicted);
}
bool GpuForest::CrushTuft(uint32_t id,uint16_t tuft,uint8_t direction){
    if(!source_||source_->grassTrail.Mode()==Grass::TrailMode::Off||catalog_.grassInteractiveFirst==Invalid||
       tuft>=Grass::TuftCount||direction==0||direction>=Grass::States)return false;
    if(!grassRows_.contains(id)){
        const auto& v=source_->instances;
        const auto it=std::lower_bound(v.begin(),v.end(),id,[](const Instance& i,uint32_t key){return i.id<key;});
        if(it==v.end()||it->id!=id||it->species!=14u||population_.SortedIndex(*it)==Invalid)return false;
    }
    if(const auto evicted=source_->grassTrail.Touch(id))RetireGrassStand(*evicted);
    const uint32_t row=RegisterGrassStand(id);if(row==Invalid)return false;
    if(source_->crushedGrass[id].try_emplace(tuft,direction).second){
        auto& stand=grassStands_[row];MarkGrassAffected(stand,tuft,direction);
        dirtyGrass_.push_back(row);
    }
    return true;
}
void GpuForest::PublishGrass(ID3D12CommandQueue* queue,ID3D12GraphicsCommandList4* l,Publication& p){
    // AUTO normally reuses the just-retired row before publication. Compact
    // holes only on a mode transition (ON -> AUTO/OFF) or an unpaired retirement.
    if(!freeGrassRows_.empty()){
        size_t out=0;
        for(size_t in=0;in<grassStands_.size();++in){
            if(grassStands_[in].id==Invalid)continue;
            if(out!=in){
                grassStands_[out]=std::move(grassStands_[in]);
                grassRows_.at(grassStands_[out].id)=uint32_t(out);
                retiredGrassSlots_.push_back(grassStands_[out].slot);
            }
            ++out;
        }
        grassStands_.resize(out);freeGrassRows_.clear();dirtyGrass_.clear();
        for(uint32_t row=0;row<grassStands_.size();++row)dirtyGrass_.push_back(row);
    }
    // Shared fragments are cached across tiles, but historical combinations
    // must not accumulate forever. Compact into the existing virtual arenas
    // when the cache outgrows the active references plus a small warm margin.
    // The old CLAS allocations are submission-owned until all PTLAS users finish.
    if(source_->grassTrail.Mode()==Grass::TrailMode::Auto){
        size_t liveRefs=0;for(const auto& stand:grassStands_)liveRefs+=stand.fragments;
        if(grassSlots_.size()>2*liveRefs+4096u)resetGrassPalette_=true;
    }
    if(resetGrassPalette_){
        for(auto& resource:grassClas_)p.uploads.push_back(std::move(resource));
        grassClas_.clear();grassSlots_.clear();grassClasBytes_=0;
        nextCluster_=std::min(catalog_.grassInteractiveFirst,uint32_t(catalog_.clusters.size()));
        nextVertex_=uint32_t(catalog_.vertices.size())-catalog_.grassInteractiveVertices;
        nextIndex_=uint32_t(catalog_.indices.size())-catalog_.grassInteractiveIndices;
        for(uint32_t row=0;row<grassStands_.size();++row)dirtyGrass_.push_back(row);
        resetGrassPalette_=false;
    }
    if(dirtyGrass_.empty()&&retiredGrassSlots_.empty())return;
    std::sort(dirtyGrass_.begin(),dirtyGrass_.end());
    dirtyGrass_.erase(std::unique(dirtyGrass_.begin(),dirtyGrass_.end()),dirtyGrass_.end());
    const uint64_t strideBytes=uint64_t(GrassAffectedStride())*4;
    grassAffectedArena_.EnsureBytes(device_,queue,uint64_t(grassStands_.size())*strideBytes);
    std::vector<uint32_t> changedRows,affectedWords;
    for(auto row:dirtyGrass_){
        auto& stand=grassStands_[row];

        changedRows.push_back(row);
        affectedWords.insert(affectedWords.end(),stand.affected.begin(),stand.affected.end());

    }
    if(!changedRows.empty()){
        auto upload=Upload(device_,affectedWords.data(),affectedWords.size()*4ull);
        auto* affected=grassAffectedArena_.Resource();
        State(l,affected,Read,Dst);
        for(size_t j=0;j<changedRows.size();++j)l->CopyBufferRegion(affected,uint64_t(changedRows[j])*strideBytes,upload.Get(),j*strideBytes,strideBytes);
        State(l,affected,Dst,Read);p.uploads.push_back(std::move(upload));
    }
    // A contact changes the source palette only. No camera-dependent cut
    // is chosen here. Every subsequent selection reads this same mapping.
    std::vector<uint32_t> partitions;
    const auto& m=cuts_.models.at(14);
    auto found=std::find_if(jobs_.begin(),jobs_.end(),[](const Job& j){return j.model==14;});
    Check(found!=jobs_.end(),"grass merged model missing");
    const auto base=*found;
    Check(base.count==catalog_.grassRecipes.size(),"grass recipe coverage");
    const uint32_t rows=uint32_t(grassStands_.size());
    Check(uint64_t(rows)*remapStride_<=UINT32_MAX,"grass mutation remap ABI");
    const size_t jobCount=size_t(sharedJobs_)+rows;
    const bool trim=jobs_.size()>jobCount;
    if(trim){
        totalRefs_=jobs_[jobCount].firstRef;
        while(banks_.size()>jobCount){p.uploads.push_back(std::move(banks_.back()));banks_.pop_back();}
        jobs_.resize(jobCount);
    }
    remap_.resize(size_t(rows)*remapStride_);
    while(jobs_.size()<sharedJobs_+rows){
        uint32_t row=uint32_t(jobs_.size())-sharedJobs_;
        Job j=base;j.slot=grassStands_[row].slot;j.remap=row*remapStride_;
        j.firstRef=totalRefs_;
        uint32_t count=remapStride_-2*base.count;
        Check(totalRefs_<=UINT32_MAX-count,"grass BLAS reference ABI");
        j.limit=count;totalRefs_+=count;jobs_.push_back(j);
    }
    const uint64_t remapBytes=remap_.size()*4ull;
    const bool replace=remapBuffer_->GetDesc().Width<remapBytes||
        (trim&&remapBuffer_->GetDesc().Width>std::max<uint64_t>(remapBytes,256));
    if(replace){
        p.uploads.push_back(std::move(remapBuffer_));
        remapBuffer_=Buffer(device_,remapBytes,Dst);
    }else State(l,remapBuffer_.Get(),Read,Dst);
    State(l,grassOverrides_.Get(),Uav,Dst);State(l,grassDemand_.Get(),Uav,Dst);
    std::sort(retiredGrassSlots_.begin(),retiredGrassSlots_.end());
    retiredGrassSlots_.erase(std::unique(retiredGrassSlots_.begin(),retiredGrassSlots_.end()),retiredGrassSlots_.end());
    const uint32_t upright[4]{};
    for(const auto slot:retiredGrassSlots_){
        Copy(device_,l,p,grassOverrides_.Get(),uint64_t(slot)*16,upright,sizeof(upright));
        partitions.push_back(InstancePartition(population_.instances[slot]));
    }
    // Admit only unique fragments referenced by actual contacts, across all
    // source levels. GPU selection remains free to change cuts every frame.
    std::vector<Cluster> fragments;
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    std::vector<TriangleArgs> args;
    ClusterInput build{};build.flags=NVAPI_D3D12_RAYTRACING_MULTI_INDIRECT_CLUSTER_OPERATION_FLAG_FAST_TRACE;
    build.type=NVAPI_D3D12_RAYTRACING_MULTI_INDIRECT_CLUSTER_OPERATION_TYPE_BUILD_CLAS_FROM_TRIANGLES;
    build.mode=NVAPI_D3D12_RAYTRACING_MULTI_INDIRECT_CLUSTER_OPERATION_MODE_IMPLICIT_DESTINATIONS;
    auto& t=build.trianglesDesc;t.vertexFormat=DXGI_FORMAT_R32G32B32_FLOAT;t.maxUniqueGeometryCountPerArg=1;
    auto admit=[&](uint32_t source){
        if(source<catalog_.grassInteractiveFirst)return source;
        const auto [it,fresh]=grassSlots_.try_emplace(source,nextCluster_+uint32_t(fragments.size()));
        if(!fresh)return it->second;
        auto c=catalog_.clusters.at(source);
        const auto v=catalog_.vertices.begin()+c.firstVertex;
        const auto i=catalog_.indices.begin()+c.firstIndex;
        c.firstVertex=nextVertex_+uint32_t(vertices.size());
        c.firstIndex=nextIndex_+uint32_t(indices.size());
        vertices.insert(vertices.end(),v,v+c.vertexCount);
        indices.insert(indices.end(),i,i+c.indexCount);
        fragments.push_back(c);
        TriangleArgs a{};a.clusterId=it->second;a.triangleCount=c.indexCount/3;a.vertexCount=c.vertexCount;
        a.indexFormat=NVAPI_D3D12_RAYTRACING_MULTI_INDIRECT_CLUSTER_OPERATION_INDEX_FORMAT_32BIT;
        a.indexBufferStride=sizeof(uint32_t);a.vertexBufferStride=sizeof(Vertex);
        a.baseGeometryIndexAndFlags=NVAPI_D3D12_RAYTRACING_MULTI_INDIRECT_CLUSTER_OPERATION_GEOMETRY_FLAG_CULL_DISABLE;
        if(!catalog_.geometry.at(cuts_.groupGeometry.at(c.group)).alphaMask)
            a.baseGeometryIndexAndFlags|=NVAPI_D3D12_RAYTRACING_MULTI_INDIRECT_CLUSTER_OPERATION_GEOMETRY_FLAG_OPAQUE;
        a.vertexBuffer=Address(vertices_.Get())+c.firstVertex*sizeof(Vertex);
        a.indexBuffer=Address(indices_.Get())+c.firstIndex*sizeof(uint32_t);
        args.push_back(a);
        t.maxVertexCountPerArg=std::max(uint32_t(t.maxVertexCountPerArg),c.vertexCount);
        t.maxTriangleCountPerArg=std::max(uint32_t(t.maxTriangleCountPerArg),c.indexCount/3);
        t.maxTotalVertexCount+=c.vertexCount;t.maxTotalTriangleCount+=c.indexCount/3;
        return it->second;
    };
    for(uint32_t row:dirtyGrass_){
        auto& j=jobs_[sharedJobs_+row];j.revision=++grassRevision_;
        auto& stand=grassStands_[row];j.slot=stand.slot;stand.fragments=0;
        const auto& state=source_->crushedGrass.at(stand.id);
        uint32_t at=j.remap,cursor=at+base.count*2;
        for(const auto& recipe:catalog_.grassRecipes){
            auto begin=cursor;
            const bool changed=std::any_of(recipe.fragments.begin(),recipe.fragments.end(),
                [&](const auto& f){return f.Code(state)!=0;});
            if(!changed)remap_[cursor++]=recipe.upright;
            else for(const auto& f:recipe.fragments){
                const auto fragment=f.variants.at(f.Code(state));
                if(fragment>=catalog_.grassInteractiveFirst)++stand.fragments;
                remap_[cursor++]=admit(fragment);
            }
            remap_[at++]=begin;remap_[at++]=cursor-begin;
        }
        if(!replace)Copy(device_,l,p,remapBuffer_.Get(),uint64_t(j.remap)*4,remap_.data()+j.remap,remapStride_*4ull);
        const uint32_t tag=row+1;
        Copy(device_,l,p,grassOverrides_.Get(),uint64_t(j.slot)*16+8,&tag,4);
        Copy(device_,l,p,grassDemand_.Get(),uint64_t(row)*4,&m.first,4);
        partitions.push_back(InstancePartition(population_.instances[j.slot]));
    }
    if(!args.empty()){
        auto append=[&](SparseGpuArena& arena,uint32_t& cursor,const auto& values){
            const auto stride=sizeof(values.front());
            arena.EnsureRange(device_,queue,uint64_t(cursor)*stride,uint64_t(values.size())*stride);
            State(l,arena.Resource(),Read,Dst);
            Copy(device_,l,p,arena.Resource(),cursor*stride,values.data(),values.size()*stride);
            State(l,arena.Resource(),Dst,Read);
            cursor+=uint32_t(values.size());
        };
        const auto first=nextCluster_;
        append(vertexArena_,nextVertex_,vertices);
        append(indexArena_,nextIndex_,indices);
        append(clusterArena_,nextCluster_,fragments);
        addressArena_.EnsureBytes(device_,queue,uint64_t(nextCluster_)*8);
        build.maxArgCount=uint32_t(args.size());p.addedClas+=build.maxArgCount;
        const auto req=QueryCluster(device_,build);
        auto tmp=Buffer(device_,req.scratchDataSizeInBytes,Uav,D3D12_HEAP_TYPE_DEFAULT,true);
        auto desc=Upload(device_,args.data(),args.size()*sizeof(TriangleArgs));
        grassClasBytes_+=req.resultDataMaxSizeInBytes;
        grassClas_.push_back(Buffer(device_,req.resultDataMaxSizeInBytes,As,D3D12_HEAP_TYPE_DEFAULT,true));
        RecordCluster(l,build,Address(grassClas_.back().Get()),Address(tmp.Get()),
            {Address(clasAddresses_.Get())+uint64_t(first)*8,8},{},{Address(desc.Get()),sizeof(TriangleArgs)});
        Order(l);p.uploads.push_back(std::move(tmp));p.uploads.push_back(std::move(desc));
    }
    if(replace&&!remap_.empty())Copy(device_,l,p,remapBuffer_.Get(),0,remap_.data(),remapBytes);
    State(l,remapBuffer_.Get(),Dst,Read);
    State(l,grassOverrides_.Get(),Dst,Uav);State(l,grassDemand_.Get(),Dst,Uav);
    ResizeJobs(l,p,trim);
    std::sort(partitions.begin(),partitions.end());
    partitions.erase(std::unique(partitions.begin(),partitions.end()),partitions.end());
    if(!partitions.empty()){
        const uint32_t one=1;auto upload=Upload(device_,&one,sizeof(one));
        State(l,partitions_.Get(),Uav,Dst);
        for(auto part:partitions)l->CopyBufferRegion(partitions_.Get(),uint64_t(part)*sizeof(Partition)+offsetof(Partition,state),upload.Get(),0,4);
        State(l,partitions_.Get(),Dst,Uav);p.uploads.push_back(std::move(upload));
    }
    dirtyGrass_.clear();retiredGrassSlots_.clear();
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
void GpuForest::SelectAndBuild(ID3D12GraphicsCommandList4* l,const ForestFrame& supplied,Publication& p,ID3D12Resource* sourceFeedback){
    ForestFrame frame=supplied;
    frame.counts[0]=uint32_t(population_.instances.size());frame.counts[1]=uint32_t(catalog_.geometry.size());
    frame.counts[2]=primaryGroups_;frame.counts[3]=uint32_t(cuts_.models.size());
    frame.params[1]=population_.groundY;frame.params[2]=built_?0.f:1.f;
    frame.params[3]=!built_||p.forceClassification||supplied.params[3]!=0?1.f:0.f;
    frame.ptlas[0]=uint32_t(cuts_.variants.size());frame.ptlas[1]=catalog_.grassSourceFirstGroup;
    frame.ptlas[2]=uint32_t(population_.partitions.size());
    frame.flora[0]=std::bit_cast<float>(GrassAffectedStride());frame.flora[1]=std::bit_cast<float>(catalog_.grassSourceGroupCount);
    auto cb=Upload(device_,&frame,sizeof(frame));auto address=Address(cb.Get());p.uploads.push_back(std::move(cb));
    // t4 aliases dispatch only while it is in INDIRECT_ARGUMENT|SRV.
    // Unused slots receive a valid nonalias resource for other entrypoints.
    State(l,grassOverrides_.Get(),Uav,Read);
    State(l,control_.Get(),Uav,Read);
    auto bindSelect=[&](bool indirect){
        Bind(l,select_,{geometry_.Get(),nodes_.Get(),instances_.Get(),metadata_.Get(),indirect?dispatch_.Get():links_.Get(),grassOverrides_.Get(),grassAffectedArena_.Resource(),control_.Get()},
            {partitions_.Get(),blocks_.Get(),indirect?status_.Get():dispatch_.Get(),status_.Get(),assignments_.Get(),groupDemand_.Get(),speciesDemand_.Get(),grassDemand_.Get()},address);
    };
    bindSelect(false);l->SetPipelineState(select_.pso[0].Get());l->Dispatch((std::max({frame.counts[2],frame.counts[3],4u})+127)/128,1,1);Order(l);
    l->SetPipelineState(select_.pso[1].Get());l->Dispatch((frame.ptlas[2]+127)/128,1,1);Order(l);
    l->SetPipelineState(select_.pso[2].Get());l->Dispatch(1,1,1);Order(l);
    State(l,dispatch_.Get(),Uav,IndirectRead);
    bindSelect(true);l->SetPipelineState(select_.pso[3].Get());l->ExecuteIndirect(dispatchSignature_.Get(),1,dispatch_.Get(),0,nullptr,0);Order(l);
    l->SetPipelineState(select_.pso[4].Get());l->Dispatch((frame.ptlas[2]+127)/128,1,1);Order(l);
    State(l,control_.Get(),Read,Uav);State(l,grassOverrides_.Get(),Read,Uav);
    Stamp(l,2);
    Refine(l,p,sourceFeedback);
    State(l,grassOverrides_.Get(),Uav,Read);
    State(l,blocks_.Get(),Uav,Read);State(l,assignments_.Get(),Uav,Read);State(l,blasAddresses_.Get(),Uav,Read);
    Bind(l,assign_,{instances_.Get(),assignments_.Get(),blasAddresses_.Get(),metadata_.Get(),blocks_.Get(),dispatch_.Get(),grassOverrides_.Get()},
        {previous_.Get(),ptlasArgs_.Get(),operations_.Get()},address);
    const UINT64 args=Address(ptlasArgs_.Get());const uint32_t words[]{uint32_t(args),uint32_t(args>>32)};
    l->SetComputeRoot32BitConstants(11,2,words,0);
    l->SetPipelineState(assign_.pso[0].Get());l->Dispatch(1,1,1);Order(l);
    l->SetPipelineState(assign_.pso[1].Get());l->ExecuteIndirect(dispatchSignature_.Get(),1,dispatch_.Get(),0,nullptr,0);Order(l);
    l->SetPipelineState(assign_.pso[2].Get());l->Dispatch(1,1,1);Order(l);
    State(l,ptlasArgs_.Get(),Uav,Read);State(l,operations_.Get(),Uav,Read);
    RecordPtlas(l,ptlas_,!built_,ptlasStorage_.Get(),ptlasScratch_.Get(),operations_.Get());built_=true;
    State(l,ptlasArgs_.Get(),Read,Uav);State(l,operations_.Get(),Read,Uav);
    State(l,dispatch_.Get(),IndirectRead,Uav);State(l,blocks_.Get(),Read,Uav);
    State(l,assignments_.Get(),Read,Uav);State(l,blasAddresses_.Get(),Read,Uav);State(l,grassOverrides_.Get(),Read,Uav);
}

void GpuForest::CollectFrame(FrameWork& f){
    if(!diagnostics_&&f.serial&&f.serial%72==0){
        char line[256];
        std::snprintf(line,sizeof(line),"mg2_progress scene=continent completed=%llu submitted=%s diagnosticBytes=0 requiredCutReadback=0 admissionBytes=%llu\r\n",
            f.serial,f.graph?"graph":"compute",static_cast<unsigned long long>(16ull+4ull*primaryGroups_));
        DiagnosticLine(line);
    }
    CollectSourceDemand(f);CollectFeedback(f);f.publication={};
}
void GpuForest::CollectFeedback(FrameWork& f){
    if(!f.readbackPending)return;
    f.readbackPending=false;
    if(f.serial<=lastFeedbackSerial_)return;
    lastFeedbackSerial_=f.serial;
    struct Trace {uint64_t t[8];uint32_t status[4],control[4],local[128];} trace{};
    static_assert(sizeof(trace)==608);
    D3D12_RANGE read{0,sizeof(trace)},none{};void* ptr{};
    if(FAILED(f.feedback->Map(0,&read,&ptr)))return;
    std::memcpy(&trace,ptr,sizeof(trace));f.feedback->Unmap(0,&none);
    const auto ms=[&](uint32_t a,uint32_t b){return double(trace.t[b]-trace.t[a])*1000./timestampHz_;};
    const auto since=[&](uint64_t request,uint32_t i){
        if(!f.cpuOrigin)return -1.;
        return QpcSeconds(int64_t(f.cpuOrigin)-int64_t(request))*1000.+
            (double(trace.t[i])-double(f.gpuOrigin))*1000./timestampHz_;
    };
    uint32_t seen[4]{},waiting[4]{};
    char line[768];
    for(uint32_t i=0;i<local_.size();++i){
        const auto value=trace.local[i];auto& prior=local_[i];
        if(value==Invalid){prior={};continue;}
        const auto id=value>>1;
        if(id>=population_.instances.size()){prior={};continue;}
        ++seen[i/32];
        if(prior.id!=id)prior={id,0};
        if(!(value&1)){
            if(!prior.start)prior.start=f.requested;
            ++waiting[i/32];continue;
        }
        if(prior.start){
            std::snprintf(line,sizeof(line),"mg2_detail frame=%llu eye=%u type=%s id=%u requestQpc=%llu poseToDetailMs=%.3f\r\n",
                f.serial,i/64,(i/32)%2?"grass":"leaf",population_.instances[id].id,prior.start,since(prior.start,6));
            DiagnosticLine(line);prior.start=0;
        }
    }
    std::snprintf(line,sizeof(line),"mg2_continent frame=%llu path=%s executed=%u scheduleIntervalMs=%.3f generationAgeMs=%.3f poseToDrawMs=%.3f preGpuMs=%.3f editsMs=%.3f selectionMs=%.3f preparationMs=%.3f blasMs=%.3f ptlasMs=%.3f primaryMs=%.3f newClas=%u newBlas=%u failure=%u classified=%u clasBytes=%llu diagnosticBytes=%zu requiredCutReadback=0 admissionBytes=%llu upload=%zu local=%u,%u,%u,%u pending=%u,%u,%u,%u\r\n",
        f.serial,f.graph?"graph":"compute",trace.control[3],1000.*QpcSeconds(int64_t(f.interval)),
        since(f.requested,5),since(f.requested,6),since(f.requested,0),ms(0,1),ms(1,2),ms(2,3),ms(3,4),ms(4,5),ms(5,6),
        f.publication.addedClas,trace.control[0],trace.status[1]|trace.control[2],trace.status[3],arena_.BackedBytes()+grassClasBytes_,sizeof(trace),
        static_cast<unsigned long long>(16ull+4ull*primaryGroups_),
        2*sizeof(ForestFrame)+sizeof(ForestRayFrame)+48,seen[0],seen[1],seen[2],seen[3],waiting[0],waiting[1],waiting[2],waiting[3]);
    DiagnosticLine(line);
}
void GpuForest::Stamp(ID3D12GraphicsCommandList4* l,uint32_t i){
    if(currentQueries_)l->EndQuery(currentQueries_,D3D12_QUERY_TYPE_TIMESTAMP,i);
}
void GpuForest::RecordConsumption(ID3D12GraphicsCommandList4* l,FrameWork& work){
    if(work.timestamps)l->EndQuery(work.timestamps.Get(),D3D12_QUERY_TYPE_TIMESTAMP,6);
}
void GpuForest::PrepareFrame(FrameWork& work,const ForestRayFrame& ray){
    work.requested=QpcCounter();work.interval=lastRequest_?work.requested-lastRequest_:0;lastRequest_=work.requested;
    if(!work.sourceFeedback)work.sourceFeedback=Buffer(device_,16ull+4ull*primaryGroups_,Dst,D3D12_HEAP_TYPE_READBACK);
    if(diagnostics_&&!work.feedback){
        work.feedback=Buffer(device_,608,Dst,D3D12_HEAP_TYPE_READBACK);
        const D3D12_QUERY_HEAP_DESC desc{D3D12_QUERY_HEAP_TYPE_TIMESTAMP,8,0};
        Hr(device_->CreateQueryHeap(&desc,IID_PPV_ARGS(&work.timestamps)),"continental timestamps");
    }
    ForestFrame frame{};
    std::memcpy(frame.vp,ray.vp,sizeof(frame.vp));std::memcpy(frame.eyes,ray.eyes,sizeof(frame.eyes));
    frame.counts[0]=uint32_t(population_.instances.size());frame.counts[1]=uint32_t(catalog_.geometry.size());
    frame.counts[2]=primaryGroups_;frame.counts[3]=uint32_t(cuts_.models.size());
    frame.params[0]=ray.params[0];frame.params[1]=population_.groundY;
    frame.ptlas[0]=uint32_t(cuts_.variants.size());frame.ptlas[2]=uint32_t(population_.partitions.size());
    frame.ptlas[3]=ray.dimensions[3];frame.ptlas[1]=uint32_t(diagnostics_);
    auto cb=Upload(device_,&frame,sizeof(frame));work.hitConstants=Address(cb.Get());
    work.publication.uploads.push_back(std::move(cb));
    auto rayData=ray;rayData.params[1]=population_.groundY;
    rayData.reservedRayPadding[0]=std::bit_cast<float>(diagnostics_?frame.counts[2]:0u);
    auto rayUpload=Upload(device_,&rayData,sizeof(rayData));work.rayConstants=Address(rayUpload.Get());
    work.publication.uploads.push_back(std::move(rayUpload));work.serial=ray.dimensions[3];
}
void GpuForest::BeginFrame(ID3D12CommandQueue* queue,ID3D12GraphicsCommandList4* l,FrameWork& work,
    const ForestRayFrame& ray){
    currentQueries_=work.timestamps.Get();
    if(diagnostics_&&FAILED(queue->GetClockCalibration(&work.gpuOrigin,&work.cpuOrigin)))work.cpuOrigin=0;
    Stamp(l,0);
    ForestFrame frame{};
    std::memcpy(frame.vp,ray.vp,sizeof(frame.vp));std::memcpy(frame.eyes,ray.eyes,sizeof(frame.eyes));
    frame.params[0]=ray.params[0];frame.params[3]=lastError_!=frame.params[0]?1.f:0.f;
    std::memcpy(frame.flora,ray.flora,sizeof(frame.flora));
    frame.flora[2]=std::clamp(frame.flora[2]/std::max(1.f,population_.fernBakedDensity),0.f,1.f);
    if(!std::equal(lastFlora_.begin(),lastFlora_.end(),frame.flora))frame.params[3]=1.f;
    std::copy_n(frame.flora,4,lastFlora_.begin());
    lastError_=frame.params[0];frame.ptlas[3]=ray.dimensions[3];
    // Same Direct list and submission-owned upload lifetime as the PTLAS.
    PublishSource(queue,l,work.publication,work.serial);
    PublishPoses(l,work.publication);
    PublishGrass(queue,l,work.publication);
    Stamp(l,1);
    SelectAndBuild(l,frame,work.publication,work.sourceFeedback.Get());
    work.sourceFeedbackPending=true;
    work.graph=usedGraph_;
    Stamp(l,5);
    Bind(l,hit_,{groups_.Get(),clusters_.Get(),resident_.Get(),links_.Get(),links_.Get()},{samples_.Get(),history_.Get(),eligible_.Get()},work.hitConstants);
    l->SetPipelineState(hit_.pso[0].Get());l->Dispatch((primaryGroups_+127)/128,1,1);Order(l);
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
    Order(l);State(l,groupDemand_.Get(),Uav,Read);
    Bind(l,hit_,{groups_.Get(),clusters_.Get(),resident_.Get(),links_.Get(),groupDemand_.Get()},
        {samples_.Get(),history_.Get(),eligible_.Get()},work.hitConstants);
    const uint32_t ng=primaryGroups_;
    l->SetPipelineState(hit_.pso[1].Get());l->Dispatch((ng+127)/128,1,1);Order(l);
    l->SetPipelineState(hit_.pso[2].Get());l->Dispatch((ng+127)/128,1,1);Order(l);
    State(l,groupDemand_.Get(),Read,Uav);
    if(!diagnostics_)return;
    l->EndQuery(work.timestamps.Get(),D3D12_QUERY_TYPE_TIMESTAMP,7);
    l->ResolveQueryData(work.timestamps.Get(),D3D12_QUERY_TYPE_TIMESTAMP,0,8,work.feedback.Get(),0);
    State(l,status_.Get(),Uav,Src);State(l,control_.Get(),Uav,Src);
    l->CopyBufferRegion(work.feedback.Get(),64,status_.Get(),0,16);
    l->CopyBufferRegion(work.feedback.Get(),80,control_.Get(),0,16);
    State(l,status_.Get(),Src,Uav);State(l,control_.Get(),Src,Uav);
    State(l,samples_.Get(),Uav,Src);
    l->CopyBufferRegion(work.feedback.Get(),96,samples_.Get(),uint64_t(ng)*4,512);
    State(l,samples_.Get(),Src,Uav);
    work.readbackPending=true;
}

}
