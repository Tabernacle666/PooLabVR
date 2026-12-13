#pragma once
#include "ForestCuts.h"
#include <d3d12.h>
#include <wrl/client.h>
#include <dxgi.h>
#include <nvapi.h>
#include <map>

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
AccelerationPlan PlanAcceleration(ID3D12Device5*,const Catalog&,const Cuts&,uint32_t groupCount=0);
ClusterInput BlasInput(uint32_t references);
Requirements QueryCluster(ID3D12Device5*,const ClusterInput&);
std::vector<TriangleArgs> GroupArguments(const Catalog&,const Cuts&,const Residency::Transfer&,
    D3D12_GPU_VIRTUAL_ADDRESS vertices,D3D12_GPU_VIRTUAL_ADDRESS indices);
// Addresses and sizes are produced by NVAPI. MOVE consumes GPU-allocated
// addresses; no CPU readback of individual CLAS addresses or sizes.
void RecordCluster(ID3D12GraphicsCommandList4*,const ClusterInput&,
    D3D12_GPU_VIRTUAL_ADDRESS result,D3D12_GPU_VIRTUAL_ADDRESS scratch,
    D3D12_GPU_VIRTUAL_ADDRESS_AND_STRIDE destinations,
    D3D12_GPU_VIRTUAL_ADDRESS_AND_STRIDE sizes,
    D3D12_GPU_VIRTUAL_ADDRESS_AND_STRIDE args, D3D12_GPU_VIRTUAL_ADDRESS count=0);
// The caller owns storage and the publication fence. All resources stay alive
// until the recorded work and every consumer have completed.
struct ClasBuffers {
    ID3D12Resource *vertices{},*indices{},*temporary{},*scratch{},*sizes{},
        *temporaryAddresses{},*addresses{},*ranges{},*gaps{},*arena{};
};
struct AllocatorPipeline {
    ID3D12RootSignature* root{}; // t0 sizes,t1 work,u0 addresses,u1 ranges,u2 gaps,b0 8 constants
    ID3D12PipelineState* pso{};
};
// Builds up to 32 newly resident groups, allocates from actual GPU sizes and
// moves into the persistent arena. Vertex/index buffers already contain the
// pending transfers. Returned upload resources are owned by the submission.
// The sizes, address, scratch, range and gap buffers enter/leave in UAV state.
// AS resources remain in AS state. No CPU waits or per-cluster readback.
std::vector<ComPtr<ID3D12Resource>> RecordClasBatch(ID3D12Device*,ID3D12GraphicsCommandList4*,
    const Catalog&,const Cuts&,const AccelerationPlan&,std::span<const Residency::Transfer>,
    const ClasBuffers&,const AllocatorPipeline&,uint32_t backedUnits);
// Release a group range only after the last referencing BLAS/PTLAS and ray
// submission retire. The same allocator performs release on the GPU.
ComPtr<ID3D12Resource> RecordClasRelease(ID3D12Device*,ID3D12GraphicsCommandList4*,
    const Catalog&,std::span<const uint32_t>,const ClasBuffers&,const AllocatorPipeline&,uint32_t backedUnits,uint32_t groupCount=0);
// Build one shared BLAS from the actual resident GPU CLAS address list.
// All variants sharing this cut reuse the resulting address. Destination
// address/size buffers are UAV, refs are COPY_DEST on entry and exit.
ComPtr<ID3D12Resource> RecordSharedBlas(ID3D12Device5*,ID3D12GraphicsCommandList4*,
    const Variant&,ID3D12Resource* clasAddresses,ID3D12Resource* refs,
    ID3D12Resource* storage,ID3D12Resource* scratch,ID3D12Resource* addresses,
    ID3D12Resource* sizes,uint32_t variantIndex);
// Reserved, non-relocating arena. Map backing on the SAME producer queue
// before recording any writes into it. Caller owns queue fences and leases.
class SparseGpuArena {
    ComPtr<ID3D12Resource> resource_;
    std::vector<ComPtr<ID3D12Heap>> heaps_;
    std::map<uint32_t,uint32_t> mapped_; // disjoint physical tile runs [begin,end)
    uint64_t backedBytes_{},prefixBytes_{};
    uint32_t tiles_{};
public:
    void Init(ID3D12Device*,uint64_t bytes,D3D12_RESOURCE_STATES,D3D12_RESOURCE_FLAGS);
    void EnsureBytes(ID3D12Device*,ID3D12CommandQueue*,uint64_t bytes);
    void EnsureRange(ID3D12Device*,ID3D12CommandQueue*,uint64_t offset,uint64_t bytes);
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
