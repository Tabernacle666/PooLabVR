#pragma once
#include "Mg2Cuts.h"
#include <windows.h>
#include <d3d12.h>
#include <string>
#include <wrl/client.h>
#include <dxgi.h>
#include <nvapi.h>

namespace OASIS::MG2 {
using Microsoft::WRL::ComPtr;
inline void Hr(HRESULT status,const char* operation){
    if(FAILED(status))throw std::runtime_error(std::string(operation)+" HRESULT "+std::to_string(long(status)));
}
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

AccelerationPlan PlanAcceleration(ID3D12Device5*,const Catalog&,const Cuts&);
ClusterInput BlasInput(uint32_t references);
Requirements QueryCluster(ID3D12Device5*,const ClusterInput&);
std::vector<TriangleArgs> GroupArguments(const Catalog&,const Cuts&,const Residency::Transfer&,
    D3D12_GPU_VIRTUAL_ADDRESS vertices,D3D12_GPU_VIRTUAL_ADDRESS indices);

void RecordCluster(ID3D12GraphicsCommandList4*,const ClusterInput&,
    D3D12_GPU_VIRTUAL_ADDRESS result,D3D12_GPU_VIRTUAL_ADDRESS scratch,
    D3D12_GPU_VIRTUAL_ADDRESS_AND_STRIDE destinations,
    D3D12_GPU_VIRTUAL_ADDRESS_AND_STRIDE sizes,
    D3D12_GPU_VIRTUAL_ADDRESS_AND_STRIDE args);

struct ClasBuffers {
    ID3D12Resource *vertices{},*indices{},*temporary{},*scratch{},*sizes{},
        *temporaryAddresses{},*addresses{},*ranges{},*gaps{},*arena{};
};
struct AllocatorPipeline {
    ID3D12RootSignature* root{};
    ID3D12PipelineState* pso{};
};

std::vector<ComPtr<ID3D12Resource>> RecordClasBatch(ID3D12Device*,ID3D12GraphicsCommandList4*,
    const Catalog&,const Cuts&,const AccelerationPlan&,std::span<const Residency::Transfer>,
    const ClasBuffers&,const AllocatorPipeline&,uint32_t backedUnits);

ComPtr<ID3D12Resource> RecordSharedBlas(ID3D12Device5*,ID3D12GraphicsCommandList4*,
    const Variant&,ID3D12Resource* clasAddresses,ID3D12Resource* refs,
    ID3D12Resource* storage,ID3D12Resource* scratch,ID3D12Resource* addresses,
    ID3D12Resource* sizes,uint32_t variantIndex);

class SparseGpuArena {
    ComPtr<ID3D12Resource> resource_;
    std::vector<ComPtr<ID3D12Heap>> heaps_;
    uint64_t backedBytes_{};
    uint32_t tiles_{};
public:
    void Init(ID3D12Device*,uint64_t bytes,D3D12_RESOURCE_STATES,D3D12_RESOURCE_FLAGS);
    void EnsureBytes(ID3D12Device*,ID3D12CommandQueue*,uint64_t bytes);
    ID3D12Resource* Resource()const{return resource_.Get();}
    D3D12_GPU_VIRTUAL_ADDRESS Address()const{return resource_->GetGPUVirtualAddress();}
    uint64_t BackedBytes()const{return backedBytes_;}
};
class SparseClasArena : public SparseGpuArena {
    uint64_t units_{};
public:
    void Init(ID3D12Device*,uint64_t units);
    uint32_t EnsureBacking(ID3D12Device*,ID3D12CommandQueue*,uint32_t highWater,
        std::span<const Residency::Transfer>,const AccelerationPlan&);
};
}
