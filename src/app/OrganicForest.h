#pragma once
#include "Assets.h"
#include "WorldRegistry.h"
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
struct OrganicTreeSource {
    std::vector<WorldObject> parts;
    uint64_t triangles{};
};
std::vector<OrganicTreeSource> BuildOrganicTreeSources(SceneData& scene,unsigned variantsPerSpecies=1u,bool betaPalette=false);
}
