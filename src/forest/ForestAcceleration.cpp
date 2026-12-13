// Port of Vulkan ForestClas.cpp / ForestClasSparse.cpp at 7e27b9e300274116b3b1177e3d771f1d61212a89.
// API translation against nvapi.h 51e5aae4, not a standard DXR fallback.
#include "ForestAcceleration.h"
#include <algorithm>
#include <cstring>
#include <limits>
#include <iterator>
#include <stdexcept>
namespace OASIS::Forest {
namespace {
void Check(bool b,const char* why){if(!b)throw std::runtime_error(why);}
uint64_t RoundUp(uint64_t n,uint64_t a){return (n+a-1)/a*a;}
void CheckNv(NvAPI_Status s,const char* stage){
    if(s!=NVAPI_OK)throw std::runtime_error(std::string(stage)+" NVAPI status "+std::to_string(int(s)));
}
}
Requirements QueryCluster(ID3D12Device5* device,const ClusterInput& input){
    Requirements result{};
    const NVAPI_GET_RAYTRACING_MULTI_INDIRECT_CLUSTER_OPERATION_REQUIREMENTS_INFO_PARAMS query{
        NVAPI_GET_RAYTRACING_MULTI_INDIRECT_CLUSTER_OPERATION_REQUIREMENTS_INFO_PARAMS_VER,&input,&result};
    CheckNv(NvAPI_D3D12_GetRaytracingMultiIndirectClusterOperationRequirementsInfo(device,&query),"forest cluster size");
    return result;
}
ClusterInput BlasInput(uint32_t references){
    Check(references!=0,"forest BLAS empty reference list");
    ClusterInput in{};in.maxArgCount=1;
    in.flags=NVAPI_D3D12_RAYTRACING_MULTI_INDIRECT_CLUSTER_OPERATION_FLAG_FAST_TRACE;
    in.type=NVAPI_D3D12_RAYTRACING_MULTI_INDIRECT_CLUSTER_OPERATION_TYPE_BUILD_BLAS_FROM_CLAS;
    in.mode=NVAPI_D3D12_RAYTRACING_MULTI_INDIRECT_CLUSTER_OPERATION_MODE_IMPLICIT_DESTINATIONS;
    in.clasDesc={references,references};return in;
}
AccelerationPlan PlanAcceleration(ID3D12Device5* device,const Catalog& catalog,const Cuts& cuts,uint32_t groupCount){
    AccelerationPlan plan;
    uint64_t total=0,largest=0;
    if(!groupCount)groupCount=uint32_t(catalog.groups.size());
    Check(groupCount<=catalog.groups.size(),"forest acceleration group range");
    plan.groups.resize(groupCount);
    for(uint32_t g=0;g<groupCount;++g){
        const auto& group=catalog.groups[g];
        auto& out=plan.groups[g];auto& in=out.build;
        Check(cuts.groupGeometry.at(g)<catalog.geometry.size(),"forest CLAS material mapping");
        in.maxArgCount=group.clusterCount;
        in.flags=NVAPI_D3D12_RAYTRACING_MULTI_INDIRECT_CLUSTER_OPERATION_FLAG_FAST_TRACE;
        in.type=NVAPI_D3D12_RAYTRACING_MULTI_INDIRECT_CLUSTER_OPERATION_TYPE_BUILD_CLAS_FROM_TRIANGLES;
        in.mode=NVAPI_D3D12_RAYTRACING_MULTI_INDIRECT_CLUSTER_OPERATION_MODE_IMPLICIT_DESTINATIONS;
        auto& t=in.trianglesDesc;t.vertexFormat=DXGI_FORMAT_R32G32B32_FLOAT;
        t.maxUniqueGeometryCountPerArg=1;t.maxGeometryIndexValue=0;
        for(uint32_t j=0;j<group.clusterCount;++j){
            const auto& c=catalog.clusters.at(group.firstCluster+j);
            Check(c.vertexCount&&c.vertexCount<=256&&c.indexCount&&c.indexCount%3==0&&c.indexCount/3<=256,"forest CLAS dimensions");
            t.maxVertexCountPerArg=std::max(uint32_t(t.maxVertexCountPerArg),c.vertexCount);
            t.maxTriangleCountPerArg=std::max(uint32_t(t.maxTriangleCountPerArg),c.indexCount/3);
            Check(uint64_t(t.maxTotalVertexCount)+c.vertexCount<=UINT32_MAX&&uint64_t(t.maxTotalTriangleCount)+c.indexCount/3<=UINT32_MAX,"forest CLAS batch range");
            t.maxTotalVertexCount+=c.vertexCount;t.maxTotalTriangleCount+=c.indexCount/3;
        }
        out.buildSize=QueryCluster(device,in);
        Check(out.buildSize.resultDataMaxSizeInBytes&&out.buildSize.resultDataMaxSizeInBytes<=UINT32_MAX,"forest CLAS size range");
        out.maximumUnits=RoundUp(out.buildSize.resultDataMaxSizeInBytes,ClasUnit)/ClasUnit+group.clusterCount;
        total+=out.maximumUnits;largest=std::max(largest,out.maximumUnits);
        plan.temporaryStride=std::max(plan.temporaryStride,RoundUp(out.buildSize.resultDataMaxSizeInBytes,ClasUnit));
        auto& move=out.move;move.maxArgCount=group.clusterCount;
        move.flags=NVAPI_D3D12_RAYTRACING_MULTI_INDIRECT_CLUSTER_OPERATION_FLAG_NO_OVERLAP;
        move.type=NVAPI_D3D12_RAYTRACING_MULTI_INDIRECT_CLUSTER_OPERATION_TYPE_MOVE_CLUSTER_OBJECT;
        move.mode=NVAPI_D3D12_RAYTRACING_MULTI_INDIRECT_CLUSTER_OPERATION_MODE_EXPLICIT_DESTINATIONS;
        move.movesDesc={NVAPI_D3D12_RAYTRACING_MULTI_INDIRECT_CLUSTER_OPERATION_MOVE_TYPE_CLUSTER_LEVEL_ACCELERATION_STRUCTURE,
            uint32_t(out.buildSize.resultDataMaxSizeInBytes)};
        out.moveSize=QueryCluster(device,move);
        plan.scratchBytes=std::max({plan.scratchBytes,out.buildSize.scratchDataSizeInBytes,out.moveSize.scratchDataSizeInBytes});
    }
    // Same worst-case fragmentation allowance as the donor; VA only.
    Check(total&&largest&&groupCount<UINT32_MAX,"forest CLAS arena empty");
    Check(total<=UINT32_MAX&&largest<=(UINT32_MAX-total)/(uint64_t(groupCount)+1u),"forest CLAS arena range");
    plan.arenaUnits=total+(uint64_t(groupCount)+1u)*largest;
    return plan;
}
std::vector<TriangleArgs> GroupArguments(const Catalog& catalog,const Cuts& cuts,const Residency::Transfer& t,
    D3D12_GPU_VIRTUAL_ADDRESS vertices,D3D12_GPU_VIRTUAL_ADDRESS indices){
    const auto& group=catalog.groups.at(t.group);
    const auto& geo=catalog.geometry.at(cuts.groupGeometry.at(t.group));
    std::vector<TriangleArgs> result;result.reserve(group.clusterCount);
    for(uint32_t j=0;j<group.clusterCount;++j){
        const uint32_t id=group.firstCluster+j;const auto& c=catalog.clusters.at(id);
        Check(c.firstVertex>=t.mapping.vertexSource&&c.firstIndex>=t.mapping.indexSource&&
            uint64_t(c.firstVertex-t.mapping.vertexSource)+c.vertexCount<=t.vertices&&
            uint64_t(c.firstIndex-t.mapping.indexSource)+c.indexCount<=t.indices,"forest CLAS resident range");
        TriangleArgs arg{};arg.clusterId=id;arg.triangleCount=c.indexCount/3;arg.vertexCount=c.vertexCount;
        arg.indexFormat=NVAPI_D3D12_RAYTRACING_MULTI_INDIRECT_CLUSTER_OPERATION_INDEX_FORMAT_32BIT;
        arg.indexBufferStride=sizeof(uint32_t);arg.vertexBufferStride=sizeof(Vertex);
        arg.baseGeometryIndexAndFlags=NVAPI_D3D12_RAYTRACING_MULTI_INDIRECT_CLUSTER_OPERATION_GEOMETRY_FLAG_CULL_DISABLE;
        if(!geo.alphaMask)arg.baseGeometryIndexAndFlags|=NVAPI_D3D12_RAYTRACING_MULTI_INDIRECT_CLUSTER_OPERATION_GEOMETRY_FLAG_OPAQUE;
        arg.vertexBuffer=vertices+uint64_t(t.mapping.vertexBase+c.firstVertex-t.mapping.vertexSource)*sizeof(Vertex);
        arg.indexBuffer=indices+uint64_t(t.mapping.indexBase+c.firstIndex-t.mapping.indexSource)*sizeof(uint32_t);
        result.push_back(arg);
    }
    return result;
}
void RecordCluster(ID3D12GraphicsCommandList4* list,const ClusterInput& input,
    D3D12_GPU_VIRTUAL_ADDRESS result,D3D12_GPU_VIRTUAL_ADDRESS scratch,
    D3D12_GPU_VIRTUAL_ADDRESS_AND_STRIDE destinations,D3D12_GPU_VIRTUAL_ADDRESS_AND_STRIDE sizes,
    D3D12_GPU_VIRTUAL_ADDRESS_AND_STRIDE args,D3D12_GPU_VIRTUAL_ADDRESS count){
    NVAPI_D3D12_RAYTRACING_MULTI_INDIRECT_CLUSTER_OPERATION_DESC desc{};
    desc.inputs=input;desc.batchResultData=result;desc.batchScratchData=scratch;
    desc.destinationAddressArray=destinations;desc.resultSizeArray=sizes;desc.indirectArgArray=args;desc.indirectArgCount=count;
    const NVAPI_RAYTRACING_EXECUTE_MULTI_INDIRECT_CLUSTER_OPERATION_PARAMS p{
        NVAPI_RAYTRACING_EXECUTE_MULTI_INDIRECT_CLUSTER_OPERATION_PARAMS_VER,&desc};
    CheckNv(NvAPI_D3D12_RaytracingExecuteMultiIndirectClusterOperation(list,&p),"forest cluster command");
}

namespace {
void State(ID3D12GraphicsCommandList4* list,ID3D12Resource* resource,D3D12_RESOURCE_STATES a,D3D12_RESOURCE_STATES b){
    D3D12_RESOURCE_BARRIER bar{};bar.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    bar.Transition={resource,D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,a,b};list->ResourceBarrier(1,&bar);
}
void Order(ID3D12GraphicsCommandList4* list){
    D3D12_RESOURCE_BARRIER bar{};bar.Type=D3D12_RESOURCE_BARRIER_TYPE_UAV;bar.UAV.pResource=nullptr;
    list->ResourceBarrier(1,&bar);
}
UINT64 Address(ID3D12Resource* r){Check(r!=nullptr,"forest missing GPU resource");return r->GetGPUVirtualAddress();}
template<class T> ComPtr<ID3D12Resource> Upload(ID3D12Device* device,std::span<const T> data){
    Check(!data.empty(),"forest empty upload");
    D3D12_HEAP_PROPERTIES heap{};heap.Type=D3D12_HEAP_TYPE_UPLOAD;heap.CreationNodeMask=heap.VisibleNodeMask=1;
    D3D12_RESOURCE_DESC desc{};desc.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;desc.Width=data.size_bytes();
    desc.Height=1;desc.DepthOrArraySize=desc.MipLevels=1;desc.SampleDesc.Count=1;desc.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    ComPtr<ID3D12Resource> result;Hr(device->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&desc,
        D3D12_RESOURCE_STATE_GENERIC_READ,nullptr,IID_PPV_ARGS(&result)),"forest argument upload");
    void* ptr{};D3D12_RANGE none{};Hr(result->Map(0,&none,&ptr),"forest argument map");
    std::memcpy(ptr,data.data(),data.size_bytes());D3D12_RANGE written{0,data.size_bytes()};result->Unmap(0,&written);
    return result;
}
using Work=std::array<uint32_t,4>;
void Allocate(ID3D12GraphicsCommandList4* list,const ClasBuffers& b,const AllocatorPipeline& p,
    ID3D12Resource* work,uint32_t groups,uint32_t count,uint32_t mode,uint32_t capacity){
    if(!count)return;
    Check(p.root&&p.pso&&capacity,"forest CLAS allocator unavailable");
    auto address=Address(b.arena);
    const uint32_t constants[]{0,count,ClasUnit,capacity,groups,mode,uint32_t(address),uint32_t(address>>32)};
    list->SetComputeRootSignature(p.root);list->SetPipelineState(p.pso);
    list->SetComputeRootShaderResourceView(0,Address(b.sizes));
    list->SetComputeRootShaderResourceView(1,Address(work));
    list->SetComputeRootUnorderedAccessView(2,Address(b.addresses));
    list->SetComputeRootUnorderedAccessView(3,Address(b.ranges));
    list->SetComputeRootUnorderedAccessView(4,Address(b.gaps));
    list->SetComputeRoot32BitConstants(5,8,constants,0);
    list->Dispatch((count+127)/128,1,1);Order(list);
}
}
std::vector<ComPtr<ID3D12Resource>> RecordClasBatch(ID3D12Device* device,ID3D12GraphicsCommandList4* list,
    const Catalog& catalog,const Cuts& cuts,const AccelerationPlan& plan,std::span<const Residency::Transfer> batch,
    const ClasBuffers& b,const AllocatorPipeline& p,uint32_t backedUnits){
    Check(!batch.empty()&&batch.size()<=32,"forest CLAS batch count");
    Check(b.temporary->GetDesc().Width>=batch.size()*plan.temporaryStride&&
        b.scratch->GetDesc().Width>=plan.scratchBytes,"forest CLAS batch capacity");
    std::vector<ComPtr<ID3D12Resource>> uploads;uploads.reserve(batch.size()+1);
    std::vector<Work> work;work.reserve(batch.size());
    for(uint32_t k=0;k<batch.size();++k){
        const auto& t=batch[k];const auto& group=catalog.groups.at(t.group);const auto& op=plan.groups.at(t.group);
        const auto args=GroupArguments(catalog,cuts,t,Address(b.vertices),Address(b.indices));
        uploads.push_back(Upload(device,std::span<const TriangleArgs>(args)));
        const auto first=group.firstCluster;
        RecordCluster(list,op.build,Address(b.temporary)+uint64_t(k)*plan.temporaryStride,Address(b.scratch),
            {Address(b.temporaryAddresses)+uint64_t(first)*8,8},{Address(b.sizes)+uint64_t(first)*4,4},
            {Address(uploads.back().Get()),sizeof(TriangleArgs)});
        Order(list);work.push_back({t.group,first,group.clusterCount,0});
    }
    uploads.push_back(Upload(device,std::span<const Work>(work)));
    State(list,b.sizes,D3D12_RESOURCE_STATE_UNORDERED_ACCESS,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
    const auto groups=uint32_t(plan.groups.size());
    Allocate(list,b,p,uploads.back().Get(),groups,1,3,backedUnits);
    Allocate(list,b,p,uploads.back().Get(),groups,groups+1,1,backedUnits);
    Allocate(list,b,p,uploads.back().Get(),groups,uint32_t(batch.size()),2,backedUnits);
    State(list,b.sizes,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE,D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    State(list,b.temporaryAddresses,D3D12_RESOURCE_STATE_UNORDERED_ACCESS,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
    // NVAPI 51e5aae4: destinationAddressArray must be UAV in BOTH modes,
    // including explicit destinations. The preceding allocator UAV barrier
    // orders the address writes before MOVE consumes them.
    for(const auto& t:batch){
        const auto& group=catalog.groups.at(t.group);const auto& op=plan.groups.at(t.group);
        const auto first=group.firstCluster;
        RecordCluster(list,op.move,0,Address(b.scratch),
            {Address(b.addresses)+uint64_t(first)*8,8},{Address(b.sizes)+uint64_t(first)*4,4},
            {Address(b.temporaryAddresses)+uint64_t(first)*8,8});Order(list);
    }
    State(list,b.temporaryAddresses,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE,D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    return uploads;
}
ComPtr<ID3D12Resource> RecordClasRelease(ID3D12Device* device,ID3D12GraphicsCommandList4* list,
    const Catalog& catalog,std::span<const uint32_t> groups,const ClasBuffers& b,const AllocatorPipeline& p,uint32_t backedUnits,uint32_t groupCount){
    if(groups.empty())return {};
    if(!groupCount)groupCount=uint32_t(catalog.groups.size());
    Check(groupCount<=catalog.groups.size(),"forest release group range");
    std::vector<Work> work;work.reserve(groups.size());
    for(auto g:groups){const auto& range=catalog.groups.at(g);work.push_back({g,range.firstCluster,range.clusterCount,0});}
    auto upload=Upload(device,std::span<const Work>(work));
    State(list,b.sizes,D3D12_RESOURCE_STATE_UNORDERED_ACCESS,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
    Allocate(list,b,p,upload.Get(),groupCount,uint32_t(work.size()),0,backedUnits);
    Allocate(list,b,p,upload.Get(),groupCount,1,3,backedUnits);
    Allocate(list,b,p,upload.Get(),groupCount,groupCount+1,1,backedUnits);
    State(list,b.sizes,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE,D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    return upload;
}
ComPtr<ID3D12Resource> RecordSharedBlas(ID3D12Device5* device,ID3D12GraphicsCommandList4* list,
    const Variant& variant,ID3D12Resource* clasAddresses,ID3D12Resource* refs,
    ID3D12Resource* storage,ID3D12Resource* scratch,ID3D12Resource* addresses,ID3D12Resource* sizes,uint32_t variantIndex){
    Check(!variant.clusters.empty()&&variant.clusters.size()<=UINT32_MAX,"forest BLAS cut range");
    auto input=BlasInput(uint32_t(variant.clusters.size()));
    auto req=QueryCluster(device,input);
    Check(storage->GetDesc().Width>=req.resultDataMaxSizeInBytes&&scratch->GetDesc().Width>=req.scratchDataSizeInBytes&&
        refs->GetDesc().Width>=variant.clusters.size()*8ull,"forest shared BLAS storage capacity");
    State(list,clasAddresses,D3D12_RESOURCE_STATE_UNORDERED_ACCESS,D3D12_RESOURCE_STATE_COPY_SOURCE);
    for(size_t j=0;j<variant.clusters.size();){
        size_t end=j+1;
        while(end<variant.clusters.size()&&variant.clusters[end]==variant.clusters[j]+end-j)++end;
        list->CopyBufferRegion(refs,j*8,clasAddresses,uint64_t(variant.clusters[j])*8,(end-j)*8);j=end;
    }
    State(list,clasAddresses,D3D12_RESOURCE_STATE_COPY_SOURCE,D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    State(list,refs,D3D12_RESOURCE_STATE_COPY_DEST,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
    const BlasArgs arg{uint32_t(variant.clusters.size()),0,Address(refs)};
    auto upload=Upload(device,std::span<const BlasArgs>(&arg,1));
    RecordCluster(list,input,Address(storage),Address(scratch),{Address(addresses)+uint64_t(variantIndex)*8,8},
        {Address(sizes)+uint64_t(variantIndex)*4,4},{Address(upload.Get()),sizeof(BlasArgs)});
    Order(list);
    State(list,refs,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE,D3D12_RESOURCE_STATE_COPY_DEST);
    return upload;
}

void SparseGpuArena::Init(ID3D12Device* device,uint64_t bytes,D3D12_RESOURCE_STATES state,D3D12_RESOURCE_FLAGS flags){
    Check(!resource_&&bytes,"forest reserved arena size");
    constexpr uint64_t tile=D3D12_TILED_RESOURCE_TILE_SIZE_IN_BYTES;
    D3D12_RESOURCE_DESC desc{};desc.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;
    desc.Width=RoundUp(bytes,tile);desc.Height=1;desc.DepthOrArraySize=1;
    desc.MipLevels=1;desc.SampleDesc.Count=1;desc.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;desc.Flags=flags;
    Hr(device->CreateReservedResource(&desc,state,nullptr,IID_PPV_ARGS(&resource_)),"forest reserved GPU arena");
    UINT total{};device->GetResourceTiling(resource_.Get(),&total,nullptr,nullptr,nullptr,0,nullptr);
    Check(total&&uint64_t(total)*tile>=desc.Width,"forest reserved tile capacity");tiles_=total;
}
void SparseGpuArena::EnsureRange(ID3D12Device* device,ID3D12CommandQueue* queue,uint64_t offset,uint64_t bytes){
    constexpr uint64_t tile=D3D12_TILED_RESOURCE_TILE_SIZE_IN_BYTES;
    const uint64_t capacity=uint64_t(tiles_)*tile;
    Check(resource_&&offset<=capacity&&bytes<=capacity-offset,"forest sparse payload capacity");
    if(!bytes)return;
    uint32_t pos=uint32_t(offset/tile),last=uint32_t(RoundUp(offset+bytes,tile)/tile);
    while(pos<last){
        auto next=mapped_.upper_bound(pos);
        if(next!=mapped_.begin()){
            const auto prior=std::prev(next);
            if(prior->second>pos){pos=std::min(last,prior->second);continue;}
        }
        const uint32_t end=next==mapped_.end()?last:std::min(last,next->first);
        Check(end>pos,"forest sparse mapping interval");
        const uint32_t count=end-pos,heapOffset=0;
        D3D12_HEAP_DESC heap{};heap.SizeInBytes=uint64_t(count)*tile;
        heap.Properties.Type=D3D12_HEAP_TYPE_DEFAULT;heap.Properties.CreationNodeMask=1;heap.Properties.VisibleNodeMask=1;
        heap.Alignment=D3D12_DEFAULT_RESOURCE_PLACEMENT_ALIGNMENT;heap.Flags=D3D12_HEAP_FLAG_ALLOW_ONLY_BUFFERS;
        ComPtr<ID3D12Heap> backing;Hr(device->CreateHeap(&heap,IID_PPV_ARGS(&backing)),"forest GPU arena backing heap");
        const D3D12_TILED_RESOURCE_COORDINATE at{pos,0,0,0};
        const D3D12_TILE_REGION_SIZE region{count,FALSE,0,0,0};
        const D3D12_TILE_RANGE_FLAGS flag=D3D12_TILE_RANGE_FLAG_NONE;
        heaps_.push_back(std::move(backing));
        queue->UpdateTileMappings(Resource(),1,&at,&region,heaps_.back().Get(),1,&flag,&heapOffset,&count,D3D12_TILE_MAPPING_FLAG_NONE);
        mapped_.emplace(pos,end);backedBytes_+=uint64_t(count)*tile;pos=end;
    }
}
void SparseGpuArena::EnsureBytes(ID3D12Device* device,ID3D12CommandQueue* queue,uint64_t bytes){
    constexpr uint64_t tile=D3D12_TILED_RESOURCE_TILE_SIZE_IN_BYTES;
    Check(resource_&&bytes<=uint64_t(tiles_)*tile,"forest sparse payload capacity");
    const uint64_t minimum=RoundUp(bytes,tile);
    if(minimum<=prefixBytes_)return;
    const uint64_t target=std::min(uint64_t(tiles_)*tile,std::max(minimum,2*prefixBytes_));
    EnsureRange(device,queue,0,target);prefixBytes_=target;
}
void SparseClasArena::Init(ID3D12Device* device,uint64_t units){
    Check(units&&units<=UINT32_MAX,"forest reserved CLAS units");units_=units;
    SparseGpuArena::Init(device,units*ClasUnit,D3D12_RESOURCE_STATE_RAYTRACING_ACCELERATION_STRUCTURE,D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS);
    Check(Address()%ClasUnit==0,"forest reserved CLAS alignment");
}
uint32_t SparseClasArena::EnsureBacking(ID3D12Device* device,ID3D12CommandQueue* queue,uint32_t highWater,
    std::span<const Residency::Transfer> pending,const AccelerationPlan& plan){
    Check(highWater<=units_&&plan.arenaUnits==units_,"forest CLAS arena high water");
    uint64_t required=highWater;
    for(const auto& p:pending)required+=plan.groups.at(p.group).maximumUnits;
    EnsureBytes(device,queue,std::min(required,units_)*ClasUnit);
    return uint32_t(std::min(units_,BackedBytes()/ClasUnit));
}
}
