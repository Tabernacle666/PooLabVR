#pragma once
#include "ForestAcceleration.h"
#include <cstddef>
namespace OASIS::Forest {
using PtlasInput=NVAPI_D3D12_BUILD_RAYTRACING_PARTITIONED_TLAS_INDIRECT_INPUTS;
using PtlasRequirements=NVAPI_D3D12_BUILD_RAYTRACING_PARTITIONED_TLAS_INDIRECT_PREBUILD_INFO;
using PtlasWrite=NVAPI_D3D12_BUILD_RAYTRACING_PARTITIONED_TLAS_OP_ARG_WRITE_INSTANCE;
using PtlasUpdate=NVAPI_D3D12_BUILD_RAYTRACING_PARTITIONED_TLAS_OP_ARG_UPDATE_INSTANCE;
using PtlasTranslation=NVAPI_D3D12_BUILD_RAYTRACING_PARTITIONED_TLAS_OP_ARG_WRITE_PARTITION;
static_assert(sizeof(PtlasTranslation)==16&&offsetof(PtlasTranslation,partitionTranslation)==4);
static_assert(NVAPI_D3D12_BUILD_RAYTRACING_PARTITIONED_TLAS_OP_WRITE_PARTITION==2);
using PtlasOperation=NVAPI_D3D12_BUILD_RAYTRACING_PARTITIONED_TLAS_OP;
static_assert(sizeof(PtlasWrite)==104&&offsetof(PtlasWrite,userAABB)==48&&offsetof(PtlasWrite,instanceID)==72&&offsetof(PtlasWrite,partitionIndex)==92&&offsetof(PtlasWrite,accelerationStructure)==96);
static_assert(sizeof(PtlasUpdate)==16&&offsetof(PtlasUpdate,accelerationStructure)==8);
static_assert(sizeof(PtlasOperation)==24&&offsetof(PtlasOperation,data)==8);
static_assert(NVAPI_D3D12_BUILD_RAYTRACING_PARTITIONED_TLAS_OP_WRITE_INSTANCE==0&&NVAPI_D3D12_BUILD_RAYTRACING_PARTITIONED_TLAS_OP_UPDATE_INSTANCE==1);
static_assert((NVAPI_D3D12_RAYTRACING_PARTITIONED_TLAS_INSTANCE_FLAG_TRIANGLE_CULL_DISABLE|NVAPI_D3D12_RAYTRACING_PARTITIONED_TLAS_INSTANCE_FLAG_ENABLE_EXPLICIT_AABB)==17);
struct PtlasPlan {
    PtlasInput input{};
    PtlasRequirements requirements{};
    uint64_t argsBytes{};
};
// No architectural PTLAS ownership or 256-slot lease dependency.
PtlasPlan PlanPtlas(ID3D12Device5*,const PartitionedPopulation&);
// args and operations have been emitted by ForestAssignBlas and
// ForestPtlasFinalize; both must be in NON_PIXEL_SHADER_RESOURCE.
void RecordPtlas(ID3D12GraphicsCommandList4*,const PtlasPlan&,bool initial,
    ID3D12Resource* result,ID3D12Resource* scratch,ID3D12Resource* operations);
}
