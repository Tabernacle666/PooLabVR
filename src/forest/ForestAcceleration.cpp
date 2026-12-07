// Port of Vulkan ForestClas.cpp / ForestClasSparse.cpp at 7e27b9e300274116b3b1177e3d771f1d61212a89.
// API translation against nvapi.h 51e5aae4, not a standard DXR fallback.
#include "ForestAcceleration.h"
#include <algorithm>
#include <limits>
#include <stdexcept>
namespace OASIS::Forest {
namespace {
void Check(bool b,const char* why){if(!b)throw std::runtime_error(why);}
uint64_t RoundUp(uint64_t n,uint64_t a){return (n+a-1)/a*a;}
void CheckNv(NvAPI_Status s,const char* stage){
    if(s!=NVAPI_OK)throw std::runtime_error(std::string(stage)+" NVAPI status "+std::to_string(int(s)));
}
}
Requirements QueryCluster(ID3D12Device* device,const ClusterInput& input){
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
AccelerationPlan PlanAcceleration(ID3D12Device* device,const Catalog& catalog,const Cuts& cuts){
    AccelerationPlan plan;
    uint64_t total=0,largest=0;
    plan.groups.resize(catalog.groups.size());
    for(uint32_t g=0;g<catalog.groups.size();++g){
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
            t.maxVertexCountPerArg=std::max(t.maxVertexCountPerArg,c.vertexCount);
            t.maxTriangleCountPerArg=std::max(t.maxTriangleCountPerArg,c.indexCount/3);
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
    Check(total&&largest&&catalog.groups.size()<UINT32_MAX,"forest CLAS arena empty");
    Check(total<=UINT32_MAX&&largest<=(UINT32_MAX-total)/(catalog.groups.size()+1u),"forest CLAS arena range");
    plan.arenaUnits=total+(catalog.groups.size()+1u)*largest;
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
void RecordCluster(ID3D12GraphicsCommandList* list,const ClusterInput& input,
    D3D12_GPU_VIRTUAL_ADDRESS result,D3D12_GPU_VIRTUAL_ADDRESS scratch,
    D3D12_GPU_VIRTUAL_ADDRESS_AND_STRIDE destinations,D3D12_GPU_VIRTUAL_ADDRESS_AND_STRIDE sizes,
    D3D12_GPU_VIRTUAL_ADDRESS_AND_STRIDE args){
    NVAPI_D3D12_RAYTRACING_MULTI_INDIRECT_CLUSTER_OPERATION_DESC desc{};
    desc.inputs=input;desc.batchResultData=result;desc.batchScratchData=scratch;
    desc.destinationAddressArray=destinations;desc.resultSizeArray=sizes;desc.indirectArgArray=args;
    const NVAPI_RAYTRACING_EXECUTE_MULTI_INDIRECT_CLUSTER_OPERATION_PARAMS p{
        NVAPI_RAYTRACING_EXECUTE_MULTI_INDIRECT_CLUSTER_OPERATION_PARAMS_VER,&desc};
    CheckNv(NvAPI_D3D12_RaytracingExecuteMultiIndirectClusterOperation(list,&p),"forest cluster command");
}
void SparseClasArena::Init(ID3D12Device* device,uint64_t units){
    Check(!resource_&&units&&units<=UINT32_MAX,"forest reserved arena size");
    units_=units;
    constexpr uint64_t tile=D3D12_TILED_RESOURCE_TILE_SIZE_IN_BYTES;
    D3D12_RESOURCE_DESC desc{};desc.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;
    desc.Width=RoundUp(units*ClasUnit,tile);desc.Height=1;desc.DepthOrArraySize=1;
    desc.MipLevels=1;desc.SampleDesc.Count=1;desc.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    desc.Flags=D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
    Hr(device->CreateReservedResource(&desc,D3D12_RESOURCE_STATE_RAYTRACING_ACCELERATION_STRUCTURE,
        nullptr,IID_PPV_ARGS(&resource_)),"forest reserved CLAS arena");
    UINT total{};device->GetResourceTiling(resource_.Get(),&total,nullptr,nullptr,nullptr,0,nullptr);
    Check(total&&uint64_t(total)*tile>=desc.Width,"forest reserved tile capacity");
    tiles_=total;Check(Address()%ClasUnit==0,"forest reserved CLAS alignment");
}
uint32_t SparseClasArena::EnsureBacking(ID3D12Device* device,ID3D12CommandQueue* queue,uint32_t highWater,
    std::span<const Residency::Transfer> pending,const AccelerationPlan& plan){
    Check(resource_&&highWater<=units_&&plan.arenaUnits==units_,"forest CLAS arena high water");
    uint64_t required=highWater;
    for(const auto& p:pending)required+=plan.groups.at(p.group).maximumUnits;
    required=std::min(required,units_);
    constexpr uint64_t tile=D3D12_TILED_RESOURCE_TILE_SIZE_IN_BYTES;
    const uint64_t minimum=RoundUp(required*ClasUnit,tile);
    if(minimum>backedBytes_){
        const uint64_t target=std::min(uint64_t(tiles_)*tile,std::max(minimum,2*backedBytes_));
        Check(target>=minimum,"forest CLAS physical capacity");
        D3D12_HEAP_DESC heap{};heap.SizeInBytes=target-backedBytes_;
        heap.Properties.Type=D3D12_HEAP_TYPE_DEFAULT;heap.Properties.CreationNodeMask=1;heap.Properties.VisibleNodeMask=1;
        heap.Alignment=D3D12_DEFAULT_RESOURCE_PLACEMENT_ALIGNMENT;heap.Flags=D3D12_HEAP_FLAG_ALLOW_ONLY_BUFFERS;
        ComPtr<ID3D12Heap> backing;Hr(device->CreateHeap(&heap,IID_PPV_ARGS(&backing)),"forest CLAS backing heap");
        const D3D12_TILED_RESOURCE_COORDINATE at{uint32_t(backedBytes_/tile),0,0,0};
        const uint32_t count=uint32_t((target-backedBytes_)/tile),offset=0;
        const D3D12_TILE_REGION_SIZE region{count,FALSE,0,0,0};
        const D3D12_TILE_RANGE_FLAGS flag=D3D12_TILE_RANGE_FLAG_NONE;
        heaps_.push_back(std::move(backing)); // own before enqueue
        queue->UpdateTileMappings(resource_.Get(),1,&at,&region,heaps_.back().Get(),1,&flag,&offset,&count,D3D12_TILE_MAPPING_FLAG_NONE);
        backedBytes_=target;
    }
    return uint32_t(std::min(units_,backedBytes_/ClasUnit));
}
}
