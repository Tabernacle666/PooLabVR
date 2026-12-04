#pragma once
#include "Assets.h"
#include "WorldRegistry.h"
#include "CanopyFoliagePolicy.h"
#include <array>
#include <vector>

namespace OASIS {
// Opaque woody geometry plus fixed 3D cutout sprigs with shared OMM atlases.
// Recipe-derived placement envelope, in model metres, independent of GPU LOD.
struct OrganicTreeEnvelope { float radius{},low{},high{}; };
// BETA shared broadleaf palette. Intermediate controls select the adjacent
// authored forms deterministically per specimen; no runtime mesh recooking.
inline constexpr std::array<float,4> BroadleafBladeSizes{.15f,.5f,1.f,1.5f};
inline constexpr unsigned BroadleafPaletteBase=1000u;
inline constexpr unsigned BroadleafPaletteExtra=7u;
inline constexpr unsigned BroadleafPaletteIndex(unsigned fullness,unsigned blade){
    const unsigned code=fullness*4u+blade;
    return code==2u?2u:3u+code-unsigned(code>2u);
}
std::vector<OrganicTreeEnvelope> BuildOrganicTreeEnvelopes(unsigned variantsPerSpecies,bool betaPalette=false);
// CPU interaction uses the exact authored ring frames, not the render LOD.
struct ClimbWoodSection {
    uint32_t placement{},sides{};
    XMFLOAT3 axis0{},axis1{},side0{},side1{};
};
std::vector<ClimbWoodSection> BuildClimbWoodSections(const CanopyLibrary&,const CanopyAssembly&);
// Shared sparse geometry, independent size/count axes. Four canonical
// crown forms, including the bushy broadleaf. No new logical plant.
struct FarCanopySources {
    static constexpr unsigned Forms=4u;
    std::array<std::array<std::array<WorldObject,CanopyFoliagePolicy::Sizes.size()>,CanopyFoliagePolicy::Counts.size()>,Forms> parts{};
};
FarCanopySources BuildFarCanopySources(SceneData&);
// TERRITORY-02: source supports from the actual canonical foliage mesh.
// Local block-space geometry, no camera-facing billboard or per-tree route.
struct TerritoryCrown {
    XMFLOAT3 center{},half{};
    float yaw{};
    XMFLOAT2 pigment{};
    float scale{1.f}; // uniform specimen scale, including the card extent floor
};
struct Mg2TerritoryTreeLevels;
WorldObject BuildTerritoryCrownBlock(SceneData&,uint32_t material,
                                    std::span<const TerritoryCrown> crowns,unsigned cardsPerCrown=2u);
Mg2TerritoryTreeLevels BuildTerritoryTreeLevels(SceneData&,const std::array<WorldObject,2>&,
                                               const TerritoryCrown&,const FarCanopySources&);
struct FernCoverSources {
    // One collective source per 40m page; a 10m cell source only where
    // whole-page admission intersects a protected building/site.
    std::array<std::array<WorldObject,4>,4> page{},cell{};
};
FernCoverSources BuildFernCoverSources(SceneData&);
struct OrganicTreeSource {
    std::vector<WorldObject> parts;
    uint64_t triangles{};
};
std::vector<OrganicTreeSource> BuildOrganicTreeSources(SceneData& scene,unsigned variantsPerSpecies=1u,bool betaPalette=false);
}
