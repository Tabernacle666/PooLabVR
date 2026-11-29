#pragma once
#include "Assets.h"
#include "GpuSceneCache.h"
#include <filesystem>
#include <span>

namespace OASIS {
class WorldRegistry;
class BuildingCampus;
// Opt-in intact benchmark; source geometry is exact before MG2 simplification.
void PrepareArchitecturalBenchmark(SceneData&,WorldRegistry&,BuildingCampus&);
// Source ownership is retained separately from the collective mesh.
// Context is shared architecture, never an exclusive substitution claim.
struct ArchitecturalInput {
    GpuResidentTileObject object;
    bool context{};
};
struct ArchitecturalGroup {
    uint32_t material{},flags{};
    bool context{};
    std::vector<uint64_t> identities;
    std::vector<Vertex> vertices;
    std::vector<uint32_t> exactIndices,candidateIndices;
    float simplifyMetric{};
};
struct ArchitecturalAggregate {
    XMFLOAT3 origin{};
    std::vector<ArchitecturalGroup> groups;
    uint64_t exactTriangles{},candidateTriangles{},sources{};
};
// Input is the actual resolved render population. No asset whitelist,
// camera, distance bands, or changes to the source scene or world.
ArchitecturalAggregate FabricateArchitecturalAggregate(const SceneData&,
    std::span<const ArchitecturalInput>,XMFLOAT3 origin,float targetErrorMeters,bool certify=false);
// Standalone inspection output; GLB has original UVs and material IDs in
// extras, factor-only PBR preview. Not a runtime replacement or error certificate.
void ExportArchitecturalAggregate(const SceneData&,const ArchitecturalAggregate&,
    const std::filesystem::path&,uint64_t building,int level,uint64_t room,uint64_t revision);
}
