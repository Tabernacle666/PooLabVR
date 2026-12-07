#pragma once
#include "ForestCuts.h"
#include <d3d12.h>
#include <wrl/client.h>
#include <nvapi.h>

namespace OASIS::Forest {
using Microsoft::WRL::ComPtr;
using TriangleArgs=NVAPI_D3D12_RAYTRACING_ACCELERATION_STRUCTURE_MULTI_INDIRECT_TRIANGLE_CLUSTER_ARGS;
using BlasArgs=NVAPI_D3D12_RAYTRACING_ACCELERATION_STRUCTURE_MULTI_INDIRECT_CLUSTER_ARGS;
using ClusterInput=NVAPI_D3D12_RAYTRACING_MULTI_INDIRECT_CLUSTER_OPERATION_INPUTS;
using Requirements=NVAPI_D3D12_RAYTRACING_MULTI_INDIRECT_CLUSTER_OPERATION_REQUIREMENTS_INFO;
inline constexpr uint32_t ClasUnit=NVAPI_D3D12_RAYTRACING_CLAS_BYTE_ALIGNMENT;
struct GroupBuild {
    ClusterInput build{},move{};
    Requirements buildSize{},moveSize{};
    uint64_t maximumUnits{};
};
struct AccelerationPlan {
    std::vector<GroupBuild> groups;
    uint64_t arenaUnits{},temporaryStride{},scratchBytes{};
};
// Real driver sizing queries, once per shared geometry group.
AccelerationPlan PlanAcceleration(ID3D12Device*,const Catalog&,const Cuts&);
ClusterInput BlasInput(uint32_t references);
Requirements QueryCluster(ID3D12Device*,const ClusterInput&);
std::vector<TriangleArgs> GroupArguments(const Catalog&,const Cuts&,const Residency::Transfer&,
    D3D12_GPU_VIRTUAL_ADDRESS vertices,D3D12_GPU_VIRTUAL_ADDRESS indices);
// Addresses and sizes are produced by NVAPI. MOVE consumes GPU-allocated
// addresses; no CPU readback of individual CLAS addresses or sizes.
void RecordCluster(ID3D12GraphicsCommandList*,const ClusterInput&,
    D3D12_GPU_VIRTUAL_ADDRESS result,D3D12_GPU_VIRTUAL_ADDRESS scratch,
    D3D12_GPU_VIRTUAL_ADDRESS_AND_STRIDE destinations,
    D3D12_GPU_VIRTUAL_ADDRESS_AND_STRIDE sizes,
    D3D12_GPU_VIRTUAL_ADDRESS_AND_STRIDE args);
// Reserved, non-relocating arena. Map backing on the SAME producer queue
// before recording any writes into it. Caller owns queue fences and leases.
class SparseClasArena {
    ComPtr<ID3D12Resource> resource_;
    std::vector<ComPtr<ID3D12Heap>> heaps_;
    uint64_t units_{},backedBytes_{};
    uint32_t tiles_{};
public:
    void Init(ID3D12Device*,uint64_t units);
    uint32_t EnsureBacking(ID3D12Device*,ID3D12CommandQueue*,uint32_t highWater,
        std::span<const Residency::Transfer>,const AccelerationPlan&);
    ID3D12Resource* Resource()const{return resource_.Get();}
    D3D12_GPU_VIRTUAL_ADDRESS Address()const{return resource_->GetGPUVirtualAddress();}
    uint64_t BackedBytes()const{return backedBytes_;}
};
}
