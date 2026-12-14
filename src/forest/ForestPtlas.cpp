#include "ForestPtlas.h"
#include <stdexcept>
namespace OASIS::Forest {
PtlasPlan PlanPtlas(ID3D12Device5* device,const PartitionedPopulation& pop){
    if(pop.instances.empty()||pop.instances.size()>0x1000000u||pop.partitions.empty()||
       pop.partitions.size()>0x1000000u||!pop.largest)throw std::runtime_error("forest PTLAS population range");
    PtlasPlan out;
    out.input.flags=static_cast<decltype(out.input.flags)>(
        NVAPI_D3D12_RAYTRACING_PARTITIONED_TLAS_FLAG_FAST_TRACE |
        NVAPI_D3D12_RAYTRACING_PARTITIONED_TLAS_FLAG_ENABLE_PARTITION_TRANSLATION);
    out.input.instanceCount=uint32_t(pop.instances.size());
    out.input.partitionCount=uint32_t(pop.partitions.size());
    out.input.maxInstancePerPartitionCount=pop.largest;
    out.input.maxInstanceInGlobalPartitionCount=0;
    NVAPI_GET_BUILD_RAYTRACING_PARTITIONED_TLAS_INDIRECT_PREBUILD_INFO_PARAMS query{
        NVAPI_GET_BUILD_RAYTRACING_PARTITIONED_TLAS_INDIRECT_PREBUILD_INFO_PARAMS_VER,&out.input,&out.requirements};
    auto code=NvAPI_D3D12_GetRaytracingPartitionedTlasIndirectPrebuildInfo(device,&query);
    if(code!=NVAPI_OK||!out.requirements.resultDataMaxSizeInBytes)
        throw std::runtime_error("forest PTLAS prebuild NVAPI "+std::to_string(int(code)));
    // An active slot produces at most one operation. Writes grow from
    // the front and the smaller updates from the end of the same buffer.
    out.argsBytes=uint64_t(out.input.instanceCount)*sizeof(PtlasWrite);
    return out;
}
void RecordPtlas(ID3D12GraphicsCommandList4* list,const PtlasPlan& plan,bool initial,
    ID3D12Resource* result,ID3D12Resource* scratch,ID3D12Resource* operations){
    if(!result||!scratch||!operations||result->GetDesc().Width<plan.requirements.resultDataMaxSizeInBytes||
        scratch->GetDesc().Width<plan.requirements.scratchDataSizeInBytes||operations->GetDesc().Width<64)
        throw std::runtime_error("forest PTLAS GPU buffers incomplete");
    NVAPI_D3D12_BUILD_RAYTRACING_PARTITIONED_TLAS_INDIRECT_DESC desc{};
    desc.inputs=plan.input;
    desc.destAccelerationStructureData=result->GetGPUVirtualAddress();
    desc.srcAccelerationStructureData=initial?0:desc.destAccelerationStructureData;
    desc.scratchAccelerationStructureData=scratch->GetGPUVirtualAddress();
    desc.indirectOps=operations->GetGPUVirtualAddress();
    desc.indirectOpCount=desc.indirectOps+2*sizeof(PtlasOperation);
    NVAPI_BUILD_RAYTRACING_PARTITIONED_TLAS_INDIRECT_PARAMS p{
        NVAPI_BUILD_RAYTRACING_PARTITIONED_TLAS_INDIRECT_PARAMS_VER,&desc};
    auto code=NvAPI_D3D12_BuildRaytracingPartitionedTlasIndirect(list,&p);
    if(code!=NVAPI_OK)throw std::runtime_error("forest PTLAS build NVAPI "+std::to_string(int(code)));
    D3D12_RESOURCE_BARRIER order{};order.Type=D3D12_RESOURCE_BARRIER_TYPE_UAV;order.UAV.pResource=nullptr;
    list->ResourceBarrier(1,&order);
}
}
