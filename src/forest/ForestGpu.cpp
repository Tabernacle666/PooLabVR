#include "ForestGpu.h"
#include <cfloat>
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
    if(extra){auto& p=params.back();p.ParameterType=D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;p.Constants={1,0,5};}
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
        Check(range.vertexCount==Grass::ActiveLayout().Tufts()*Verts&&range.indexCount==Grass::ActiveLayout().Tufts()*Indices,
            "grass BLAS probe source layout changed");
        // The nearest actual roots are a spatially coherent aggregate, not
        // 128 unrelated tufts spread across a 10 m stand.
        std::vector<unsigned> nearest(Grass::ActiveLayout().Tufts());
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
ClasBuffers GpuForest::Clas()const{
    return {vertices_.Get(),indices_.Get(),temporary_.Get(),scratch_.Get(),sizes_.Get(),
        temporaryAddresses_.Get(),clasAddresses_.Get(),ranges_.Get(),gaps_.Get(),arena_.Resource()};
}
Publication GpuForest::Initialize(ID3D12Device5* device,ID3D12CommandQueue* queue,ID3D12GraphicsCommandList4* l,
    const SceneData& scene,std::shared_ptr<const Population> population,const ShaderLoader& shader){
    Check(!device_,"forest already initialized");device_=device;
    // Explicit developer experiment only. Normal sessions never enter it.
    wchar_t probeFlag[2]{};
    if(population&&GetEnvironmentVariableW(L"OASIS_GRASS_BLAS_PROBE",probeFlag,2)==1&&probeFlag[0]==L'1')
        GrassBlasProbe(device,queue).Run(scene);
    catalog_=population?BuildCatalog(scene):BuildMobileCatalog(scene);
    residency_.Init(catalog_.groups,catalog_.clusters,uint32_t(catalog_.vertices.size()),uint32_t(catalog_.indices.size()),
        catalog_.grassAuxiliaryOrigins);
    cuts_=BuildCuts(catalog_,residency_);
    source_=std::move(population);
    if(source_&&source_->residentRadius>0.){
        uint64_t trees=0,grass=0,other=0,blocks=0,edges=0,excluded=0;
        for(const auto& entry:source_->pages){
            const auto& page=entry.second;
            edges+=page.grassExcluded.size();
            for(const auto& edge:page.grassExcluded)excluded+=edge.second.count();
            blocks+=(page.plants.size()+PartitionedPopulation::BlockSize-1)/PartitionedPopulation::BlockSize;
            for(const auto& plant:page.plants){
                if(plant.species<8u)++trees;else if(plant.species==14u)++grass;else ++other;
            }
        }
        char line[512];
        std::snprintf(line,sizeof(line),"planet_initial_population pages=%zu trees=%llu grass=%llu other=%llu required_slots=%llu abi_slots=%u\r\n",
            source_->pages.size(),(unsigned long long)trees,(unsigned long long)grass,(unsigned long long)other,
            (unsigned long long)(blocks*PartitionedPopulation::BlockSize),0x1000000u);
        DiagnosticLine(line);
        const auto layout=Grass::ActiveLayout();
        if(layout.meadow){
            std::snprintf(line,sizeof(line),"fauna_meadow step_m=%.2f tufts_per_instance=%u planted_tufts=%llu mixed_banks=%llu excluded_tufts=%llu wind=advected_frame_time\r\n",
                double(layout.Step()),layout.Tufts(),(unsigned long long)(grass*layout.Tufts()-excluded),
                (unsigned long long)edges,(unsigned long long)excluded);
            DiagnosticLine(line);
        }
    }
    if(!source_){
        mobileCapacity_=scene.mobileCapacity;
        Check(mobileCapacity_&&!scene.rigidMg2.empty()&&catalog_.mobileGroups,"missing mobile catalogue");
        constexpr auto size=PartitionedPopulation::BlockSize;
        population_.Grow((size_t(mobileCapacity_)+size-1u)/size);
        population_.freeBlocks.clear();
    }else{
        population_=BuildPartitions(*source_,cuts_,0x1000000u);
        // A renderer reconfiguration must not undo a session's mutations.
        for(const auto& [id,pose]:source_->orientations)SetOrientation(source_->handles.Handle(id),pose.yaw,pose.pitch,pose.roll);
        dirtyPoses_.clear(); // the initial uploads below already contain the poses
        if(catalog_.grassInteractiveFirst!=Invalid){
            for(const auto& [key,page]:source_->pages)RegisterGrassEdges(key,page);
            for(const auto& [id,state]:source_->crushedGrass)if(!state.empty()){
                const auto row=RegisterGrassStand(source_->handles.Handle(id));if(row!=Invalid)QueueGrass(row);
            }
        }
    }
    acceleration_=PlanAcceleration(device_,catalog_,cuts_);
    ptlas_=PlanPtlas(device_,population_);
    arena_.Init(device_,acceleration_.arenaUnits);
    const uint32_t ng=uint32_t(catalog_.groups.size()),nc=uint32_t(catalog_.clusters.size()),
        nv=uint32_t(cuts_.variants.size()),ni=uint32_t(population_.instances.size());
    hitCut_.resize(ng);residency_.CompleteDemand(hitCut_);grassGroupUse_.resize(ng);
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
    nodes_=immutable(catalog_.nodes);instances_=init(population_.instances.size()*sizeof(Instance),
        population_.instances.data(),Read,mobileCapacity_!=0);
    if(mobileCapacity_){
        mobileRecipes_=immutable(scene.rigidMg2);
        mobilePass_=Pipeline(device_,shader,2,2,false,false,{L"ForestMobilePoses"});
    }
    groupGeometry_=immutable(cuts_.groupGeometry);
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
        Check(count<=UINT32_MAX,"forest shared BLAS reference range");maxRefs=std::max(maxRefs,uint32_t(count));
    }
    auto maxBlas=QueryCluster(device_,BlasInput(maxRefs));
    refs_=Buffer(device_,uint64_t(maxRefs)*8,Dst);
    blasScratch_=scratch(maxBlas.scratchDataSizeInBytes);blasAddresses_=zero(uint64_t(nv)*8);blasSizes_=zero(uint64_t(nv)*4);
    grassOverrides_=zero(uint64_t(ni)*16);
    grassDemand_=zero((uint64_t(ni)+1)*4);
    // Virtual address space only. Map physical tiles for contacted rows.
    const uint64_t grassCapacity=std::min<uint64_t>(0x1000000u,UINT32_MAX/GrassAffectedStride());
    const uint64_t affectedWords=std::max<uint64_t>(1,grassCapacity*GrassAffectedStride());
    Check(affectedWords<=UINT32_MAX,"grass affected group index ABI");
    grassAffectedArena_.Init(device_,affectedWords*4,Read,D3D12_RESOURCE_FLAG_NONE);
    const uint64_t mergedWords=std::max<uint64_t>(1,PartitionedPopulation::MaxBlocks*GrassMergedStride());
    Check(mergedWords<=UINT32_MAX,"grass merged demand index ABI");
    grassMergedArena_.Init(device_,mergedWords*4,Uav,D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS);
    blocks_=scratch(uint64_t(population_.blocks)*16);dispatch_=zero(16);status_=zero(16);
    const uint64_t demandWords=(uint64_t(ng)+31u)/32u;
    assignments_=scratch(uint64_t(ni)*4);groupDemand_=zero((uint64_t(ng)+demandWords)*4);speciesDemand_=zero(DemandSize()*4);
    mergedDemand_=scratch(uint64_t(population_.blocks)*demandWords*4);
    previous_=scratch(uint64_t(ni)*8);
    ptlasStorage_=scratch(ptlas_.requirements.resultDataMaxSizeInBytes,As);ptlasScratch_=scratch(ptlas_.requirements.scratchDataSizeInBytes);
    operations_=zero(80);
    samples_=scratch(uint64_t(ng)*4);history_=zero(uint64_t(ng)*32);eligible_=zero(uint64_t(ng)*4);
    allocator_=Pipeline(device_,shader,2,3,true,false,{L"ForestClasAllocate"});
    select_=Pipeline(device_,shader,8,10,false,false,{L"ForestClear",L"ForestPartitionSetup",L"ForestDispatchShape",L"ForestSelect",L"ForestPartitionAggregate",L"ForestResolveMergedDemand"});
    assign_=Pipeline(device_,shader,8,3,false,true,{L"ForestPtlasReset",L"ForestAssignBlas",L"ForestPtlasFinalize"});
    hit_=Pipeline(device_,shader,5,3,false,false,{L"ForestHitClear",L"ForestHitPropagate",L"ForestHitResolve"});
    grassGather_=Pipeline(device_,shader,2,1,false,false,{L"ForestBlasGather"});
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
    const auto invalidate=[&](uint32_t i,bool retiring){
        const auto& v=cuts_.variants[i];const auto& m=cuts_.models[v.species];
        // Every mobile partition is reclassified on expansion. Only plants
        // have cached per-partition masks in the stationary 32-model ABI.
        if(v.species>=catalog_.plantModels)return;
        if(v.merged){out.changedMergedModels|=1u<<v.species;return;}
        // Disabled slots also hold the persistent base BLAS. Only a real
        // replacement of that base can require a global address refresh.
        if(retiring&&i==m.first){out.forceClassification=true;return;}
        auto& from=out.changedFixedFrom[v.species];
        from=from?std::min(from,i+1u):i+1u;
    };
    for(auto i:changed)invalidate(i,false);
    if(!grassStands_.empty()){
        const auto merged=cuts_.models[14].mergedIndex;
        const bool mergedChanged=std::find(changed.begin(),changed.end(),merged)!=changed.end();
        if(mergedChanged)for(auto row:mergedGrass_)QueueGrass(row,true);
        // Pending transfers are recorded before PublishGrass on this list.
        // A partial load or unrelated residency change cannot improve a cut.
        if(!residency_.Pending().empty())for(auto row:waitingGrass_){
            const auto& groups=grassStands_[row].wantedGroups;
            if(std::all_of(groups.begin(),groups.end(),[&](uint32_t g){return table[g].Loaded();}))
                QueueGrass(row,true);
        }
    }
    for(uint32_t i=0;i<sharedBlas_.size();++i){
        auto& b=sharedBlas_[i];
        const auto& v=cuts_.variants[i];
        if(b&&(std::find(changed.begin(),changed.end(),i)!=changed.end()||
            std::any_of(v.groups.begin(),v.groups.end(),[&](uint32_t g){return !table[g].Loaded();}))){
            out.retiredBlas.push_back(std::move(b));invalidate(i,true);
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
        // Fixed shared cuts are immutable once constructed. Current hit
        // eligibility controls their selection, not whether a cached cut is
        // advertised as a usable fallback when its payload is still resident.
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
    for(const auto& m:cuts_.models)Check(sharedBlas_[m.first]&&meta[cuts_.models.size()*2+m.first][1],"forest persistent BLAS unavailable");
    // Fixed variants invalidate only cached demands that can use them.
    // Merged address replacement invalidates only dependent partitions,
    // even when the published metadata is byte-for-byte identical.
    if(residency_.Dirty()){
        State(l,resident_.Get(),Read,Dst);Copy(device_,l,out,resident_.Get(),0,table.data(),table.size()*sizeof(ResidentGroup));State(l,resident_.Get(),Dst,Read);
    }
    if(meta!=publishedBlasMetadata_){
        State(l,metadata_.Get(),Read,Dst);Copy(device_,l,out,metadata_.Get(),0,meta.data(),meta.size()*sizeof(meta.front()));State(l,metadata_.Get(),Dst,Read);
        publishedBlasMetadata_=std::move(meta);
    }
    residency_.Published();return out;
}
bool GpuForest::SetOrientation(uint32_t id,float yaw,float pitch,float roll){
    if(!source_||!id||!std::isfinite(yaw)||!std::isfinite(pitch)||!std::isfinite(roll))return false;
    const auto* it=source_->Find(id);
    if(!it)return false;
    const auto index=population_.SortedIndex(*it);
    if(index==Invalid)return false;
    auto& instance=population_.instances[index];
    const uint32_t partition=InstancePartition(instance);
    if(instance.species!=14u&&instance.yaw==yaw&&instance.pitch==pitch&&instance.roll==roll)return true;
    const auto address=source_->handles.Address(id).value();
    Instance next=instance;
    next.yaw=yaw;next.pitch=pitch;next.roll=roll;
    if(next.species==14u)
        Grass::Project({source_->stock,address.page.layer},source_->Position(*it),{yaw,pitch,roll},it->scale).Encode(next);
    source_->orientations.insert_or_assign(address,Orientation{yaw,pitch,roll});
    if(instance.yaw==next.yaw&&instance.pitch==next.pitch&&instance.roll==next.roll&&instance.scale==next.scale)return true;
    instance=next;
    // Conservative union at the anchor, covering any rotation of this
    // model including nonuniform grass height. Only this partition grows.
    // It is safe to keep the union for the duration of the session.
    const auto& bounds=cuts_.models[instance.species].bounds;
    const float sy=instance.species==14u?GrassHeight(instance.attribute):instance.scale;
    float radius2=0.f;
    for(unsigned d=0;d<3;++d){
        const float scale=d==1?sy:instance.scale;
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
void GpuForest::RegisterGrassEdges(GpuTileKey key,const PlantPage& page){
    for(const auto& [ordinal,mask]:page.grassExcluded){
        const auto row=RegisterGrassStand(source_->handles.Handle({key,ordinal}));
        Check(row!=Invalid&&mask.any(),"grass edge owner");
        QueueGrass(row);
    }
}
uint32_t GpuForest::RegisterGrassStand(uint32_t id){
    if(const auto it=grassRows_.find(id);it!=grassRows_.end())return it->second;
    const auto* it=source_->Find(id);
    if(!it||it->species!=14u)return Invalid;
    const auto slot=population_.SortedIndex(*it);if(slot==Invalid)return Invalid;
    const auto& model=cuts_.models[14];
    const uint32_t row=freeGrassRows_.empty()?uint32_t(grassStands_.size()):freeGrassRows_.back();
    if(!freeGrassRows_.empty())freeGrassRows_.pop_back();
    GrassStand stand{};stand.id=id;stand.slot=slot;stand.desired=model.mergedIndex==Invalid?model.first+model.count-1:model.mergedIndex;
    stand.affected.resize(GrassAffectedStride());
    if(const auto states=source_->crushedGrass.find(source_->handles.Address(id).value());states!=source_->crushedGrass.end())
        for(const auto& [tuft,direction]:states->second)MarkGrassAffected(stand,tuft,direction);
    if(row==grassStands_.size())grassStands_.emplace_back();
    if(stand.desired==model.mergedIndex)mergedGrass_.insert(row);
    grassStands_[row]=std::move(stand);grassRows_.emplace(id,row);return row;
}
void GpuForest::QueueGrass(uint32_t row,bool cutChanged){
    auto& stand=grassStands_[row];
    stand.cutDirty|=cutChanged;
    if(!stand.queued&&(stand.cutDirty||stand.affectedDirty||stand.poseDirty)){
        stand.queued=true;
        dirtyGrass_.push_back(row);
    }
}
void GpuForest::MarkGrassAffected(GrassStand& stand,uint16_t tuft,uint8_t direction){
    stand.affectedDirty|=Grass::MarkAffected(stand.affected,catalog_.grassTuftGroups.at(tuft),catalog_.grassTuftPoseDisplacement.at(tuft).at(direction));
}
bool GpuForest::CrushGrass(uint32_t id,std::span<const Grass::Contact> contacts){
    if(!source_||catalog_.grassInteractiveFirst==Invalid||contacts.empty())return false;
    for(auto [tuft,direction]:contacts)
        if(tuft>=Grass::ActiveLayout().Tufts()||!direction||direction>=Grass::States)return false;
    const uint32_t row=RegisterGrassStand(id);if(row==Invalid)return false;
    auto& stand=grassStands_[row];
    const auto address=source_->handles.Address(id).value();
    const auto& exclusions=source_->pages.at(address.page).grassExcluded;
    const auto edge=exclusions.find(address.ordinal);
    auto& state=source_->crushedGrass[address];
    // While a new merged cut is loading, the published one may be older
    // than the shared owner mask. Never reject a pose on that stale basis.
    const bool uncertain=stand.current==cuts_.models[14].mergedIndex&&waitingGrass_.contains(row);
    bool changed=false;
    for(auto [tuft,direction]:contacts){
        if(edge!=exclusions.end()&&edge->second.test(tuft))continue;
        if(!state.try_emplace(tuft,direction).second)continue;
        changed=true;
        MarkGrassAffected(stand,tuft,direction);
        // A pose can change without touching another DAG group, or vice versa.
        const auto affects=[&](uint32_t cut){
            if(cut==Invalid)return true;
            const auto& owners=cuts_.variants[cut].grassOwners;
            return !owners||owners->test(tuft);
        };
        if(!stand.poseDirty)stand.poseDirty=uncertain||affects(stand.current);
        if(!stand.cutDirty&&stand.current!=stand.desired)stand.cutDirty=affects(stand.desired);
    }
    if(changed)QueueGrass(row);
    return true;
}
void GpuForest::SetGrassGroups(std::vector<uint32_t>& old,std::vector<uint32_t> groups){
    if(old==groups)return;
    for(auto g:old){Check(grassGroupUse_.at(g)!=0,"grass group reference underflow");--grassGroupUse_[g];}
    for(auto g:groups)++grassGroupUse_.at(g);
    old=std::move(groups);
}
void GpuForest::RecordGrassBatch(ID3D12GraphicsCommandList4* l,Publication& p,std::span<const std::shared_ptr<GrassBlas>> builds){
    if(builds.empty())return;
    // NVAPI explicit destinations report a per-object worst case. Group
    // similar-sized requests, so a dense cut does not inflate every small BLAS.
    std::map<unsigned,std::vector<std::shared_ptr<GrassBlas>>> buckets;
    for(const auto& b:builds){
        Check(!b->refs.empty()&&b->refs.size()<UINT32_MAX,"grass batch reference count");
        buckets[std::bit_width(uint32_t(b->refs.size()))].push_back(b);
    }
    const auto ensure=[&](ComPtr<ID3D12Resource>& b,uint64_t bytes,D3D12_RESOURCE_STATES state){
        if(b&&b->GetDesc().Width>=bytes)return;
        if(b)p.uploads.push_back(std::move(b));
        b=Buffer(device_,bytes,state,D3D12_HEAP_TYPE_DEFAULT,true);
    };
    for(const auto& [bucket,items]:buckets){
        (void)bucket;
        std::vector<uint32_t> ids;
        uint64_t total=0;uint32_t largest=0;
        for(const auto& b:items){total+=b->refs.size();largest=std::max(largest,uint32_t(b->refs.size()));}
        Check(total<=UINT32_MAX&&items.size()<=UINT32_MAX,"grass batch ABI");
        ids.reserve(size_t(total));
        auto input=BlasInput(largest);
        input.mode=NVAPI_D3D12_RAYTRACING_MULTI_INDIRECT_CLUSTER_OPERATION_MODE_EXPLICIT_DESTINATIONS;
        input.maxArgCount=uint32_t(items.size());input.clasDesc={uint32_t(total),largest};
        const auto req=QueryCluster(device_,input);
        Check(req.resultDataMaxSizeInBytes!=0,"grass BLAS explicit storage");
        ensure(grassRefs_,total*8,Uav);
        ensure(grassScratch_,req.scratchDataSizeInBytes,Uav);
        ensure(grassDestinations_,items.size()*8ull,Uav);
        ensure(grassSizes_,items.size()*4ull,Uav);
        std::vector<uint64_t> destinations;std::vector<BlasArgs> args;
        destinations.reserve(items.size());args.reserve(items.size());
        for(const auto& b:items){
            auto reuse=grassFree_.find(req.resultDataMaxSizeInBytes);
            if(reuse!=grassFree_.end()){b->storage=std::move(reuse->second);grassFree_.erase(reuse);}
            else b->storage=Buffer(device_,req.resultDataMaxSizeInBytes,As,D3D12_HEAP_TYPE_DEFAULT,true);
            destinations.push_back(Address(b->storage.Get()));
            args.push_back({uint32_t(b->refs.size()),0,Address(grassRefs_.Get())+uint64_t(ids.size())*8});
            ids.insert(ids.end(),b->refs.begin(),b->refs.end());
        }
        // One GPU gather replaces all per-CLAS CopyBufferRegion commands.
        auto upload=Upload(device_,ids.data(),ids.size()*4ull);
        const uint32_t constants[4]{uint32_t(total),0,0,0};
        auto cb=Upload(device_,constants,sizeof(constants));
        State(l,clasAddresses_.Get(),Uav,Read);
        Bind(l,grassGather_,{upload.Get(),clasAddresses_.Get()},{grassRefs_.Get()},Address(cb.Get()));
        l->SetPipelineState(grassGather_.pso[0].Get());
        const uint32_t dispatchCount=uint32_t((total+127)/128),width=std::min(dispatchCount,65535u);
        l->Dispatch(width,(dispatchCount+width-1)/width,1);Order(l);
        State(l,clasAddresses_.Get(),Read,Uav);State(l,grassRefs_.Get(),Uav,Read);
        p.uploads.push_back(std::move(upload));p.uploads.push_back(std::move(cb));
        State(l,grassDestinations_.Get(),Uav,Dst);
        Copy(device_,l,p,grassDestinations_.Get(),0,destinations.data(),destinations.size()*8ull);
        State(l,grassDestinations_.Get(),Dst,Uav);
        auto gpuArgs=Upload(device_,args.data(),args.size()*sizeof(BlasArgs));
        RecordCluster(l,input,0,Address(grassScratch_.Get()),{Address(grassDestinations_.Get()),8},
            {Address(grassSizes_.Get()),4},{Address(gpuArgs.Get()),sizeof(BlasArgs)});
        Order(l);State(l,grassRefs_.Get(),Read,Uav);p.uploads.push_back(std::move(gpuArgs));
    }
}
void GpuForest::PublishGrass(ID3D12CommandQueue* queue,ID3D12GraphicsCommandList4* l,Publication& p,uint64_t serial){
    if(dirtyGrass_.empty()){grassFree_.clear();return;}
    const uint64_t strideBytes=uint64_t(GrassAffectedStride())*4;
    grassAffectedArena_.EnsureBytes(device_,queue,uint64_t(grassStands_.size())*strideBytes);
    std::vector<uint32_t> changedRows,affectedWords,partitions;
    for(auto row:dirtyGrass_){
        auto& stand=grassStands_[row];
        if(!stand.affectedDirty)continue;
        changedRows.push_back(row);
        affectedWords.insert(affectedWords.end(),stand.affected.begin(),stand.affected.end());
        stand.affectedDirty=false;
        partitions.push_back(InstancePartition(population_.instances[stand.slot]));
    }
    if(!changedRows.empty()){
        auto upload=Upload(device_,affectedWords.data(),affectedWords.size()*4ull);
        auto* affected=grassAffectedArena_.Resource();
        State(l,affected,Read,Dst);
        for(size_t j=0;j<changedRows.size();++j)l->CopyBufferRegion(affected,uint64_t(changedRows[j])*strideBytes,upload.Get(),j*strideBytes,strideBytes);
        State(l,affected,Dst,Read);p.uploads.push_back(std::move(upload));
    }
    const auto& model=cuts_.models[14];const auto& table=residency_.Table();
    struct Recipe {std::vector<uint32_t> refs,groups;};
    const auto recipe=[&](uint32_t variant,const Grass::Directions& state,const Grass::Crushed* excluded){
        Recipe out;
        out.refs=Grass::CutReferences(cuts_.variants.at(variant).clusters,catalog_.grassRecipes,catalog_.grassSourceFirst,state,excluded);
        for(auto c:out.refs)out.groups.push_back(catalog_.clusters.at(c).group);
        std::sort(out.groups.begin(),out.groups.end());out.groups.erase(std::unique(out.groups.begin(),out.groups.end()),out.groups.end());
        return out;
    };
    const auto ready=[&](const Recipe& r){return std::all_of(r.groups.begin(),r.groups.end(),[&](uint32_t g){return table[g].Loaded()&&loaded_[g];});};
    std::vector<std::shared_ptr<GrassBlas>> builds;
    std::vector<uint32_t> publishRows;
    for(uint32_t row:dirtyGrass_){
        auto& stand=grassStands_.at(row);stand.queued=false;
        if(!stand.cutDirty&&!stand.poseDirty)continue;
        stand.cutDirty=false;
        const auto address=source_->handles.Address(stand.id).value();
        const auto& exclusions=source_->pages.at(address.page).grassExcluded;
        const auto edge=exclusions.find(address.ordinal);
        const auto* excluded=edge==exclusions.end()?nullptr:&edge->second;
        static const Grass::Directions untouched;
        const auto pose=source_->crushedGrass.find(address);
        const auto& state=pose==source_->crushedGrass.end()?untouched:pose->second;
        uint32_t selected=stand.desired;auto next=recipe(selected,state,excluded);
        SetGrassGroups(stand.wantedGroups,next.groups);
        if(!ready(next)){
            waitingGrass_.insert(row);
            // Preserve the exact already-published state if only the camera
            // asks for a nonresident finer cut. A new contact must be reflected
            // by a valid cut of the NEW state, never by upright fallback.
            if(stand.blas&&!stand.poseDirty)continue;
            if(stand.current!=Invalid&&stand.current!=selected){
                selected=stand.current;next=recipe(selected,state,excluded);
            }
            if(!ready(next)){
                uint32_t v=stand.desired==model.mergedIndex?model.first+model.count-1:stand.desired;
                for(;;){
                    if(v!=stand.desired&&v!=stand.current){
                        selected=v;next=recipe(v,state,excluded);
                        if(ready(next))break;
                    }
                    Check(v>model.first,"grass coarse state palette not resident");--v;
                }
            }
        }else waitingGrass_.erase(row);
        stand.current=selected;stand.poseDirty=false;
        SetGrassGroups(stand.activeGroups,next.groups);
        if(stand.blas&&stand.blas->refs==next.refs)continue;
        std::shared_ptr<GrassBlas> replacement;
        if(const auto it=grassCache_.find(next.refs);it!=grassCache_.end())replacement=it->second.lock();
        if(!replacement){
            replacement=std::make_shared<GrassBlas>();replacement->refs=std::move(next.refs);
            grassCache_[replacement->refs]=replacement;
            // The last surviving tuft may disappear at a coarse cut.
            // Keep the feedback row alive without asking NVAPI for an empty BLAS.
            if(!replacement->refs.empty())builds.push_back(replacement);
        }
        if(stand.blas&&stand.blas.use_count()==1){
            grassCache_.erase(stand.blas->refs);
            // The fence of this submission protects the last old PTLAS user.
            if(stand.blas->storage)p.retiredGrass.push_back(std::move(stand.blas->storage));
        }
        stand.blas=std::move(replacement);publishRows.push_back(row);
        partitions.push_back(InstancePartition(population_.instances[stand.slot]));
    }
    RecordGrassBatch(l,p,builds);grassFree_.clear();
    // All rows share actual explicit BLAS addresses when their recipes match.
    struct Meta {uint32_t slot,pad;uint64_t address;uint32_t row,refs;};
    static_assert(offsetof(Meta,address)==8&&offsetof(Meta,refs)==20);
    std::vector<Meta> metadata;metadata.reserve(publishRows.size());
    for(auto row:publishRows){
        auto& stand=grassStands_[row];
        // Earlier feedback may refer to another stand that owned this row.
        if(stand.firstFeedback==UINT64_MAX)stand.firstFeedback=lastGrassBinding_=serial;
        const auto address=stand.blas->refs.empty()?0ull:Address(stand.blas->storage.Get());
        metadata.push_back({stand.slot,0,address,row+1,uint32_t(stand.blas->refs.size())});
    }
    if(!metadata.empty()){
        auto up=Upload(device_,metadata.data(),metadata.size()*sizeof(Meta));
        State(l,grassOverrides_.Get(),Uav,Dst);
        for(size_t j=0;j<metadata.size();++j)
            l->CopyBufferRegion(grassOverrides_.Get(),uint64_t(metadata[j].slot)*16,up.Get(),j*sizeof(Meta)+offsetof(Meta,address),16);
        State(l,grassOverrides_.Get(),Dst,Uav);p.uploads.push_back(std::move(up));
    }
    std::sort(partitions.begin(),partitions.end());
    partitions.erase(std::unique(partitions.begin(),partitions.end()),partitions.end());
    if(!partitions.empty()){
        // hi.w holds a one-based compact cache row. Only the first edit
        // needs a binding. Reclassification replaces its demand atomically
        // with the other partition decisions on the same direct queue.
        std::vector<uint32_t> bindings{1u},assigned;
        for(auto part:partitions){
            auto& slot=population_.partitions[part].hi[3];
            if(slot!=0.f)continue;
            if(freeGrassPartitions_.empty())slot=float(++grassPartitions_);
            else{slot=float(freeGrassPartitions_.back());freeGrassPartitions_.pop_back();}
            assigned.push_back(part);bindings.push_back(std::bit_cast<uint32_t>(slot));
        }
        if(!assigned.empty())grassMergedArena_.EnsureBytes(device_,queue,grassPartitions_*GrassMergedStride()*4);
        auto upload=Upload(device_,bindings.data(),bindings.size()*4ull);
        State(l,partitions_.Get(),Uav,Dst);
        for(size_t i=0;i<assigned.size();++i)
            l->CopyBufferRegion(partitions_.Get(),uint64_t(assigned[i])*sizeof(Partition)+offsetof(Partition,hi)+12,upload.Get(),(i+1)*4,4);
        for(auto part:partitions)l->CopyBufferRegion(partitions_.Get(),uint64_t(part)*sizeof(Partition)+offsetof(Partition,state),upload.Get(),0,4);
        State(l,partitions_.Get(),Dst,Uav);p.uploads.push_back(std::move(upload));
    }
    dirtyGrass_.clear();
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
    frame.params[2]=built_?0.f:1.f;
    frame.params[3]=!built_||p.forceClassification||supplied.params[3]!=0?1.f:0.f;
    std::copy(p.changedFixedFrom.begin(),p.changedFixedFrom.end(),frame.changedFixedFrom);
    frame.changedMergedModels[0]=p.changedMergedModels;
    frame.ptlas[0]=uint32_t(cuts_.variants.size());frame.ptlas[1]=catalog_.grassSourceFirstGroup;
    frame.ptlas[2]=uint32_t(population_.partitions.size());
    frame.flora[0]=std::bit_cast<float>(GrassAffectedStride());frame.flora[1]=std::bit_cast<float>(catalog_.grassSourceGroupCount);
    // At most one operation per slot. The two streams grow towards each
    // other. A full WRITE is needed only for new transforms or mask changes.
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
    // t4 aliases dispatch only while it is in INDIRECT_ARGUMENT|SRV.
    // Unused slots receive a valid nonalias resource for other entrypoints.
    State(l,grassOverrides_.Get(),Uav,Read);
    auto bindSelect=[&](bool indirect){
        Bind(l,select_,{geometry_.Get(),nodes_.Get(),instances_.Get(),metadata_.Get(),indirect?dispatch_.Get():links_.Get(),grassOverrides_.Get(),grassAffectedArena_.Resource(),p.renderCenters.Get()},
            {partitions_.Get(),blocks_.Get(),indirect?status_.Get():dispatch_.Get(),status_.Get(),assignments_.Get(),groupDemand_.Get(),speciesDemand_.Get(),grassDemand_.Get(),mergedDemand_.Get(),grassMergedArena_.Resource()},address);
    };
    bindSelect(false);l->SetPipelineState(select_.pso[0].Get());l->Dispatch((std::max({frame.counts[2],frame.counts[3],4u})+127)/128,1,1);Order(l);
    l->SetPipelineState(select_.pso[1].Get());l->Dispatch((frame.ptlas[2]+127)/128,1,1);Order(l);
    l->SetPipelineState(select_.pso[2].Get());l->Dispatch(1,1,1);Order(l);
    State(l,dispatch_.Get(),Uav,IndirectRead);
    bindSelect(true);l->SetPipelineState(select_.pso[3].Get());l->ExecuteIndirect(dispatchSignature_.Get(),1,dispatch_.Get(),0,nullptr,0);Order(l);
    l->SetPipelineState(select_.pso[4].Get());l->Dispatch((frame.ptlas[2]+127)/128,1,1);Order(l);
    l->SetPipelineState(select_.pso[5].Get());l->Dispatch((frame.counts[2]+127)/128,1,1);Order(l);
    State(l,blocks_.Get(),Uav,Read);State(l,assignments_.Get(),Uav,Read);State(l,blasAddresses_.Get(),Uav,Read);
    Bind(l,assign_,{instances_.Get(),assignments_.Get(),blasAddresses_.Get(),metadata_.Get(),blocks_.Get(),dispatch_.Get(),grassOverrides_.Get(),p.renderCenters.Get()},
        {previous_.Get(),ptlasArgs_.Get(),operations_.Get()},address);
    const UINT64 args=Address(ptlasArgs_.Get()),translations=p.traceTranslations?Address(p.traceTranslations.Get()):0;
    const uint32_t words[]{uint32_t(args),uint32_t(args>>32),uint32_t(translations),uint32_t(translations>>32),p.translationCount};
    l->SetComputeRoot32BitConstants(12,5,words,0);
    l->SetPipelineState(assign_.pso[0].Get());l->Dispatch(1,1,1);Order(l);
    l->SetPipelineState(assign_.pso[1].Get());l->ExecuteIndirect(dispatchSignature_.Get(),1,dispatch_.Get(),0,nullptr,0);Order(l);
    l->SetPipelineState(assign_.pso[2].Get());l->Dispatch(1,1,1);Order(l);
    State(l,ptlasArgs_.Get(),Uav,Read);State(l,operations_.Get(),Uav,Read);
    RecordPtlas(l,ptlas_,!built_,ptlasStorage_.Get(),ptlasScratch_.Get(),operations_.Get());built_=true;
    State(l,ptlasArgs_.Get(),Read,Uav);State(l,operations_.Get(),Read,Uav);
    // Full writes are routine for moving instances. The initial build covers
    // the entire mobile capacity and Direct orders reuse after RecordPtlas.
    // Only the plant catalogue retires its temporary full-build allocation.
    // The meadow needs full writes every animated frame. Reuse the
    // argument buffer on the direct queue instead of reallocating it.
    if(!mobileCapacity_&&frame.herd[2][1]==0.f&&writes==slots&&p.operationSlots)p.uploads.push_back(std::move(ptlasArgs_));
    State(l,dispatch_.Get(),IndirectRead,Uav);State(l,blocks_.Get(),Read,Uav);
    State(l,assignments_.Get(),Read,Uav);State(l,blasAddresses_.Get(),Read,Uav);State(l,grassOverrides_.Get(),Read,Uav);
}

void GpuForest::CollectFrame(FrameWork& f){
    // Keep resource retirement tied to the original slot's full fences.
    for(auto& b:f.publication.retiredGrass)if(b)grassFree_.emplace(b->GetDesc().Width,std::move(b));
    population_.Recycle(f.publication.retiredBlocks);
    freeGrassRows_.insert(freeGrassRows_.end(),f.publication.retiredRows.begin(),f.publication.retiredRows.end());
    if(source_)source_->Published(f.publication.requested);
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
    const uint64_t bytes=uint64_t(8+DemandSize()+2*ng)*4;
    void* mapped{};D3D12_RANGE range{0,SIZE_T(bytes)};
    Hr(f.feedback->Map(0,&range,&mapped),"forest feedback map");
    const auto* data=static_cast<const uint32_t*>(mapped);
    // Layout: allocator counters, selection status, species demand, groups, hits.
    const uint32_t failure=data[1]|data[5];
    highWater_=data[2];
    if(failure){f.feedback->Unmap(0,nullptr);Fail("Continental forest GPU allocator or selection overflow");}
    const auto feedback=ApplyFeedback(cuts_,residency_,{data+8,DemandSize()},{data+8+DemandSize(),ng},{data+8+DemandSize()+ng,ng},hitCut_,grassGroupUse_);
    if(f.grassFeedbackCount){
        const auto& model=cuts_.models[14];
        void* raw{};D3D12_RANGE read{0,(SIZE_T(f.grassFeedbackCount)+1)*4};
        Hr(f.grassFeedback->Map(0,&read,&raw),"grass CLOD demand feedback");
        // A sticky serial survives skipped or out-of-order feedback. Read
        // the latest snapshot only on a change, including a recycled row.
        const auto* demand=static_cast<const uint32_t*>(raw);
        if(demand[0]!=lastGrassDemand_||lastFeedbackSerial_<lastGrassBinding_)for(uint32_t row=0;row<f.grassFeedbackCount;++row){
            const auto level=demand[row+1];
            if((level<model.first||level>=model.first+model.count)&&level!=model.mergedIndex)continue;
            auto& stand=grassStands_[row];
            if(stand.id&&f.serial>=stand.firstFeedback&&stand.desired!=level){
                if(level==model.mergedIndex)mergedGrass_.insert(row);
                else mergedGrass_.erase(row);
                stand.desired=level;QueueGrass(row,true);
            }
        }
        lastGrassDemand_=demand[0];
        D3D12_RANGE none{};f.grassFeedback->Unmap(0,&none);
    }
    if(f.serial>=lastReportSerial_+72u||!lastReportSerial_){
        uint32_t residentCount=0,readyBlas=0;
        for(auto loaded:loaded_)residentCount+=loaded!=0;
        for(const auto& b:sharedBlas_)readyBlas+=bool(b);
        char line[1024];
        if(source_){
            std::snprintf(line,sizeof(line),
                "continental_gpu frame=%llu instances=%zu partitions=%zu selected_refs=%u classified_partitions=%u classified_instances=%u resident_groups=%u/%u hit_groups=%u eligible_groups=%u allocated_blas=%u clas_used_bytes=%llu clas_backed_bytes=%llu pose_writes=%llu pose_partitions=%llu pose_copy_bytes=%llu pose_record_cpu_us=%.2f live_instances=%zu resident_pages=%zu wanted_pages=%zu prepared_pages=%zu retiring_blocks=%zu free_blocks=%zu\r\n",
                static_cast<unsigned long long>(f.serial),population_.instances.size(),population_.partitions.size(),
                data[4],data[6],data[7],residentCount,ng,feedback.hitGroups,feedback.eligibleGroups,readyBlas,
                static_cast<unsigned long long>(uint64_t(data[0])*ClasUnit),
                static_cast<unsigned long long>(arena_.BackedBytes()),
                static_cast<unsigned long long>(poseWrites_),static_cast<unsigned long long>(posePartitions_),
                static_cast<unsigned long long>(poseWrites_*40u+posePartitions_*36u),double(poseRecordNs_)/1000.,population_.live,source_->pages.size(),source_->wanted.size(),source_->prepared.size(),population_.retiring,population_.freeBlocks.size());
        }else{
            std::snprintf(line,sizeof(line),"lamar_mg2_gpu frame=%llu slots=%u resident_groups=%u/%u ready_blas=%u mask_bytes_per_partition=%u\r\n",
                static_cast<unsigned long long>(f.serial),f.mobileCount,residentCount,ng,readyBlas,((ng+31u)/32u)*4u);
        }
        DiagnosticLine(line);lastReportSerial_=f.serial;
        poseWrites_=posePartitions_=poseRecordNs_=0;
    }
    cutChanged_|=feedback.cutChanged;
    f.feedback->Unmap(0,nullptr);
    lastFeedbackSerial_=f.serial;
}
void GpuForest::AdvancePages(Publication& pub,WorldPoint player,const ForestRayFrame& ray){
    const auto remove=[&](GpuTileKey,const PlantPage& page){
        if(!grassRows_.empty())for(const auto& plant:page.plants){
            if(plant.species!=14u)continue;
            const auto at=grassRows_.find(plant.id);
            if(at==grassRows_.end())continue;
            auto& stand=grassStands_[at->second];
            SetGrassGroups(stand.activeGroups,{});SetGrassGroups(stand.wantedGroups,{});
            if(stand.blas&&stand.blas.use_count()==1){
                grassCache_.erase(stand.blas->refs);
                if(stand.blas->storage)pub.retiredGrass.push_back(std::move(stand.blas->storage));
            }
            mergedGrass_.erase(at->second);waitingGrass_.erase(at->second);
            stand={};pub.retiredRows.push_back(at->second);grassRows_.erase(at);
        }
        if(grassPartitions_&&!page.plants.empty()){
            const auto sector=(page.plants.front().id-1)/PageSlots;
            for(auto id:population_.sectors.at(sector)){
                const auto slot=uint32_t(population_.partitions[id].hi[3]);
                if(slot)freeGrassPartitions_.push_back(slot);
            }
        }
        population_.Remove(page,pub.retiredBlocks);
    };
    const auto add=[&](GpuTileKey key,const PlantPage& page){
        population_.Add(page,cuts_.models,{source_->stock,page.key.layer});
        const auto& poses=source_->orientations;
        for(auto it=poses.lower_bound({key,0});it!=poses.end()&&it->first.page==key;++it){
            const auto& a=it->second;
            SetOrientation(source_->handles.Handle(it->first),a.yaw,a.pitch,a.roll);
        }
        if(catalog_.grassInteractiveFirst==Invalid)return;
        RegisterGrassEdges(key,page);
        const auto& grass=source_->crushedGrass;
        for(auto it=grass.lower_bound({key,0});it!=grass.end()&&it->first.page==key;++it){
            if(it->second.empty())continue;
            auto row=RegisterGrassStand(source_->handles.Handle(it->first));
            if(row!=Invalid)QueueGrass(row);
        }
    };
    // Model-space spheres include the offset from the root. Apply the
    // producer's largest authored scale and allow for cell jitter/grade.
    double reach=0;
    for(size_t i=0;i<catalog_.plantModels;++i){
        const auto& sphere=cuts_.models[i].sphere;
        const double scale=i<2?2.7:i<8?1.15*1.5:i<11?2.:i<14?1.333*3.:1.68;
        reach=std::max(reach,scale*(std::hypot(double(sphere[0]),double(sphere[1]),double(sphere[2]))+sphere[3]));
    }
    PlantView view(ray.vp);
    view.Configure(source_->stock,player,reach+std::sqrt(3.)*source_->stock.step);
    if(ray.sunPosition[3]>0.f||ray.illumination[0]>0.f){
        const auto& s=ray.sunPosition;
        pub.lightSpan=float(view.IncludeLight(source_->stock.body,player,{s[0],s[1],s[2]}));
    }
    // In a fixed-radius reception the camera still selects CLOD, but does
    // not replace the resident population or admit speculative sun casters.
    const auto demandView=source_->residentRadius>0.?std::optional<PlantView>{}:std::optional<PlantView>{view};
    pub.requested=source_->Advance(player,remove,add,demandView,population_.Available(),&population_);
    if(population_.changed.empty())return;
    auto& changed=population_.changed;
    std::sort(changed.begin(),changed.end());
    changed.erase(std::unique(changed.begin(),changed.end()),changed.end());
    std::erase_if(dirtyGrass_,[&](uint32_t row){return !grassStands_[row].id;});
    if(population_.instances.size()<=ptlas_.input.instanceCount)return;
    // Capacity changed. The old resources stay with the submitting frame.
    // Only this path needs a fresh AS. Catalog, cuts and CLAS remain live.
    ptlas_=PlanPtlas(device_,population_);
    const auto replace=[&](auto& buffer,uint64_t bytes,D3D12_RESOURCE_STATES state,bool writable=true){
        pub.uploads.push_back(std::move(buffer));
        buffer=Buffer(device_,bytes,state,D3D12_HEAP_TYPE_DEFAULT,writable);
    };
    const uint64_t n=population_.instances.size();
    pub.previousInstances=instances_;pub.previousPartitions=partitions_;pub.previousOverrides=grassOverrides_;
    replace(instances_,n*sizeof(Instance),Dst,mobileCapacity_!=0);
    replace(partitions_,population_.partitions.size()*sizeof(Partition),Dst);
    // The new stride is the new partition capacity. The mandatory initial
    // PTLAS selection below repopulates every cache row before it is read.
    replace(mergedDemand_,uint64_t(population_.blocks)*((uint64_t(catalog_.groups.size())+31u)/32u)*4,Uav);
    replace(grassOverrides_,n*16,Dst);replace(grassDemand_,(n+1)*4,Uav);
    replace(blocks_,uint64_t(population_.blocks)*16,Uav);
    replace(assignments_,n*4,Uav);replace(previous_,n*8,Uav);
    replace(ptlasStorage_,ptlas_.requirements.resultDataMaxSizeInBytes,As);
    replace(ptlasScratch_,ptlas_.requirements.scratchDataSizeInBytes,Uav);
    built_=false;
}

void GpuForest::PublishPages(ID3D12GraphicsCommandList4* l,Publication& pub){
    auto& changed=population_.changed;
    if(changed.empty())return;
    const bool grown=bool(pub.previousOverrides);
    constexpr uint64_t count=PartitionedPopulation::BlockSize;
    uint32_t retained=population_.blocks;
    if(grown){
        // Preserve the existing prefix on the direct queue. CPU uploads
        // contain only the new suffix (including spare disabled slots)
        // and changes within the prefix. Both sources live to the fence.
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
        extend(pub.previousOverrides.Get(),grassOverrides_.Get(),Uav,static_cast<const uint8_t*>(nullptr),count*16);
    }else{
        State(l,instances_.Get(),Read,Dst);State(l,partitions_.Get(),Uav,Dst);
        State(l,grassOverrides_.Get(),Uav,Dst);State(l,previous_.Get(),Uav,Dst);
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
            l->CopyBufferRegion(grassOverrides_.Get(),offset*16,zero.Get(),0,count*16);
        }
    }
    pub.uploads.push_back(std::move(zero));
    State(l,instances_.Get(),Dst,Read);State(l,partitions_.Get(),Dst,Uav);
    State(l,grassOverrides_.Get(),Dst,Uav);
    if(!grown)State(l,previous_.Get(),Dst,Uav);
    changed.clear();
}

bool GpuForest::PrepareFrame(FrameWork& work,const ForestRayFrame& ray,WorldPoint player,const WorldPoint* destination){
    // Streaming and acceleration can settle at the destination while the
    // rendering origin and the stereo rays stay with the real observer.
    const auto focus=destination?*destination:player;
    if(source_)AdvancePages(work.publication,focus,ray);
    else if(ray.sunPosition[3]>0.f||ray.illumination[0]>0.f)
        work.publication.lightSpan=ray.params[2];
    // A spare partition satisfies the NVAPI capacity contract but is not a
    // forest. Keep streaming, and commit removals once before going idle.
    // A first arrival will rebase and build the PTLAS on that very frame.
    const auto mobileCount=work.parts.size()+work.formations.size()*OASIS_RIGID_SPAN;
    Check(mobileCount<=mobileCapacity_,"MG2 mobile instance capacity");
    work.mobileCount=uint32_t(mobileCount);
    if(!population_.live&&population_.changed.empty()&&!mobileCount&&!mobilePrevious_)return false;
    WorldFrame origins{player,accelerationOrigin_};
    const auto delta=RelativeTo(focus,accelerationOrigin_);
    const float distance=std::max({std::abs(delta.x),std::abs(delta.y),std::abs(delta.z)});
    const float nearPixel=ray.params[3]/std::max(ray.eyes[0][3],ray.eyes[1][3]);
    const bool rebase=!built_||std::nextafter(distance,FLT_MAX)-distance>nearPixel;
    if(rebase||!population_.changed.empty()){
        if(rebase)accelerationOrigin_=origins.acceleration=focus;
        if(rebase&&mobileCapacity_){
            const auto n=(mobileCapacity_+PartitionedPopulation::BlockSize-1)/PartitionedPopulation::BlockSize;
            std::fill_n(population_.centers.begin(),n,accelerationOrigin_);
        }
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
    if(!work.feedback)work.feedback=Buffer(device_,uint64_t(8+DemandSize()+2*catalog_.groups.size())*4,Dst,D3D12_HEAP_TYPE_READBACK);
    work.grassFeedbackCount=grassRows_.empty()?0u:uint32_t(grassStands_.size());
    const uint64_t grassBytes=(uint64_t(work.grassFeedbackCount)+1)*4;
    if(work.grassFeedbackCount&&(!work.grassFeedback||work.grassFeedback->GetDesc().Width<grassBytes))
        work.grassFeedback=Buffer(device_,grassBytes,Dst,D3D12_HEAP_TYPE_READBACK);
    ForestFrame frame{};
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
    const auto origin=origins.RayOrigin();work.rayOrigin=origin;
    rayData.traceOrigin[0]=origin.x;rayData.traceOrigin[1]=origin.y;rayData.traceOrigin[2]=origin.z;
    auto rayUpload=Upload(device_,&rayData,sizeof(rayData));work.rayConstants=Address(rayUpload.Get());
    work.publication.uploads.push_back(std::move(rayUpload));work.serial=ray.dimensions[3];
    return true;
}
void GpuForest::ExpandMobile(ID3D12GraphicsCommandList4* l,FrameWork& work,uint32_t blocks){
    struct Packet {RelativePoint anchor;float scale;XMFLOAT4 rotation;uint32_t recipe;};
    static_assert(sizeof(Packet)==36);
    std::vector<Packet> packets;
    packets.reserve(work.parts.size()+work.formations.size());
    const auto append=[&](const RigidPacket& p){
        packets.push_back({RelativeTo(p.anchor,accelerationOrigin_),p.scale,p.rotation,p.recipe});
    };
    for(const auto& p:work.parts)append(p);
    for(const auto& p:work.formations)append(p);
    if(packets.empty())packets.emplace_back(); // last mask clear after leaving Lamar
    auto poses=Upload(device_,packets.data(),packets.size()*sizeof(Packet));
    const uint32_t constants[]{0u,0u,uint32_t(work.parts.size()),work.mobileCount};
    auto cb=Upload(device_,constants,sizeof(constants));
    static_assert(PartitionedPopulation::BlockSize==256);
    State(l,instances_.Get(),Read,Uav);
    Bind(l,mobilePass_,{poses.Get(),mobileRecipes_.Get()},{instances_.Get(),partitions_.Get()},Address(cb.Get()));
    l->SetPipelineState(mobilePass_.pso[0].Get());
    l->Dispatch(blocks,1,1);
    Order(l);State(l,instances_.Get(),Uav,Read);
    work.publication.uploads.push_back(std::move(poses));
    work.publication.uploads.push_back(std::move(cb));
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
        work.publication.changedFixedFrom=pub.changedFixedFrom;
        work.publication.changedMergedModels=pub.changedMergedModels;
        lastPublicationSerial_=ray.dimensions[3];
        work.publishDue=false;
    }
    ForestFrame frame{};
    std::memcpy(frame.vp,ray.vp,sizeof(frame.vp));std::memcpy(frame.eyes,ray.eyes,sizeof(frame.eyes));
    frame.params[0]=ray.params[0];frame.params[3]=lastError_!=frame.params[0]?1.f:0.f;
    std::memcpy(frame.flora,ray.flora,sizeof(frame.flora));
    std::memcpy(frame.fogAir,ray.fogAir,sizeof(frame.fogAir));
    std::memcpy(frame.fogOptics,ray.fogOptics,sizeof(frame.fogOptics));
    std::memcpy(frame.herd,ray.herd,sizeof(frame.herd));
    const bool prairie=frame.herd[2][1]!=0.f;
    const float stamp=prairie?frame.herd[2][3]:-1.f;
    const bool windChanged=stamp!=lastPrairie_||frame.herd[2][1]!=lastMeadowMode_;
    lastMeadowMode_=frame.herd[2][1];
    frame.herd[2][2]=windChanged?1.f:0.f;
    lastPrairie_=stamp;
    frame.flora[2]=std::clamp(frame.flora[2]/std::max(1.f,population_.fernBakedDensity),0.f,1.f);
    const bool masksChanged=frame.flora[2]!=lastFlora_[2]||frame.flora[3]!=lastFlora_[3];
    if(masksChanged)frame.params[3]=1.f;
    // Mirror ForestPartitionSetup. Live prefixes can change BLAS. Empty
    // blocks emit no operations except on retirement or a fresh AS build.
    constexpr uint32_t block=PartitionedPopulation::BlockSize;
    const uint32_t mobileBlocks=(std::max(work.mobileCount,mobilePrevious_)+block-1)/block;
    const uint64_t mobileSlots=uint64_t(mobileBlocks)*block;
    uint64_t operations=population_.live+mobileSlots,rewrites=dirtyPoses_.size()+mobileSlots;
    for(auto id:population_.changed){
        const auto live=population_.partitions[id].range[2];
        if(!live)operations+=PartitionedPopulation::BlockSize;
        rewrites+=live?live:PartitionedPopulation::BlockSize;
    }
    work.publication.operationSlots=built_?operations:population_.instances.size();
    work.publication.writeSlots=(!built_||masksChanged||windChanged)?work.publication.operationSlots:std::min(operations,rewrites+dirtyGrass_.size());
    std::copy_n(frame.flora,4,lastFlora_.begin());
    lastError_=frame.params[0];frame.ptlas[3]=ray.dimensions[3];
    // Same Direct list and submission-owned upload lifetime as the PTLAS.
    if(source_){
        PublishPages(l,work.publication);
        PublishPoses(l,work.publication);
        PublishGrass(queue,l,work.publication,work.serial);
    }
    if(mobileBlocks)ExpandMobile(l,work,mobileBlocks);
    mobilePrevious_=work.mobileCount;
    SelectAndBuild(l,frame,work.publication);
    Bind(l,hit_,{groups_.Get(),clusters_.Get(),resident_.Get(),links_.Get(),links_.Get()},{samples_.Get(),history_.Get(),eligible_.Get()},work.hitConstants);
    l->SetPipelineState(hit_.pso[0].Get());l->Dispatch((uint32_t(catalog_.groups.size())+127)/128,1,1);Order(l);
}
void GpuForest::BindRay(ID3D12GraphicsCommandList4* l,FrameWork& work,ID3D12RootSignature* root,
    ID3D12Resource* materials,D3D12_GPU_DESCRIPTOR_HANDLE extension,GpuForest* mobile,const FrameWork& mobileWork){
    l->SetGraphicsRootSignature(root);
    ID3D12Resource* resources[]{ptlasStorage_.Get(),geometry_.Get(),groups_.Get(),clusters_.Get(),resident_.Get(),
        vertices_.Get(),indices_.Get(),instances_.Get(),groupGeometry_.Get(),materials};
    for(uint32_t i=0;i<10;++i)l->SetGraphicsRootShaderResourceView(i,Address(resources[i]));
    l->SetGraphicsRootUnorderedAccessView(10,Address(samples_.Get()));
    l->SetGraphicsRootConstantBufferView(11,work.rayConstants);
    l->SetGraphicsRootShaderResourceView(13,Address(work.publication.renderCenters.Get()));
    l->SetGraphicsRootDescriptorTable(12,extension);
    // Valid fallback descriptors for a single catalogue. The second query is disabled.
    auto& other=mobile?*mobile:*this;
    const auto& second=mobile?mobileWork:work;
    ID3D12Resource* extra[]{other.ptlasStorage_.Get(),other.geometry_.Get(),other.groups_.Get(),
        other.clusters_.Get(),other.resident_.Get(),other.vertices_.Get(),other.indices_.Get(),
        other.instances_.Get(),other.groupGeometry_.Get(),second.publication.renderCenters.Get()};
    for(uint32_t i=0;i<10;++i)l->SetGraphicsRootShaderResourceView(14+i,Address(extra[i]));
    l->SetGraphicsRootUnorderedAccessView(24,Address(other.samples_.Get()));
    const auto& o=second.rayOrigin;
    const float origin[]{o.x,o.y,o.z,mobile?1.f:0.f};
    l->SetGraphicsRoot32BitConstants(25,4,origin,0);
    l->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
}
void GpuForest::FinishFrame(ID3D12GraphicsCommandList4* l,FrameWork& work){
    Order(l);State(l,groupDemand_.Get(),Uav,Read);
    Bind(l,hit_,{groups_.Get(),clusters_.Get(),resident_.Get(),links_.Get(),groupDemand_.Get()},
        {samples_.Get(),history_.Get(),eligible_.Get()},work.hitConstants);
    const uint32_t ng=uint32_t(catalog_.groups.size());
    l->SetPipelineState(hit_.pso[1].Get());l->Dispatch((ng+127)/128,1,1);Order(l);
    l->SetPipelineState(hit_.pso[2].Get());l->Dispatch((ng+127)/128,1,1);Order(l);
    State(l,groupDemand_.Get(),Read,Uav);
    struct Readback {ID3D12Resource* resource;uint64_t bytes;};
    const Readback items[]={{ranges_.Get(),16},{status_.Get(),16},{speciesDemand_.Get(),DemandSize()*4},
        {groupDemand_.Get(),uint64_t(ng)*4},{eligible_.Get(),uint64_t(ng)*4}};
    uint64_t offset=0;
    for(const auto& item:items){
        State(l,item.resource,Uav,Src);
        l->CopyBufferRegion(work.feedback.Get(),offset,item.resource,0,item.bytes);
        State(l,item.resource,Src,Uav);offset+=item.bytes;
    }
    if(work.grassFeedbackCount){
        State(l,grassDemand_.Get(),Uav,Src);
        l->CopyBufferRegion(work.grassFeedback.Get(),0,grassDemand_.Get(),0,(uint64_t(work.grassFeedbackCount)+1)*4);
        State(l,grassDemand_.Get(),Src,Uav);
    }
    work.readbackPending=true;
}

}
