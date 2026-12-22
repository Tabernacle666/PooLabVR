#pragma once
#include "Assets.h"
#include "../forest/ForestModels.h"
#include "WorldRegistry.h"
#include <array>
#include <vector>

namespace OASIS {
// Opaque woody geometry plus fixed 3D cutout sprigs with shared OMM atlases.
// Recipe-derived placement envelope, in model metres, independent of GPU LOD.
struct OrganicTreeEnvelope { float radius{},low{},high{}; };
inline constexpr uint32_t BushyBroadleafVariant=0x42555348u;
inline constexpr uint32_t YoungTreeVariant=0x594f554eu;
inline constexpr uint32_t VeteranBroadleafVariant=0x56455445u;
// Botanical species 2, four dense continental model IDs.
inline constexpr std::array<uint32_t,4> ContinentalRecipes{
    0u,BushyBroadleafVariant,YoungTreeVariant,VeteranBroadleafVariant
};
inline constexpr unsigned ContinentalTreeModels=unsigned(ContinentalRecipes.size());
static_assert(ContinentalTreeModels==OASIS_FOREST_TREE_MODELS);
std::vector<OrganicTreeEnvelope> BuildOrganicTreeEnvelopes(unsigned variantsPerSpecies,bool betaPalette=false,bool includeBushy=false);
// CPU interaction uses the exact authored ring frames, not the render LOD.
struct ClimbWoodSection {
    uint32_t placement{},sides{};
    XMFLOAT3 axis0{},axis1{},side0{},side1{};
};
std::vector<ClimbWoodSection> BuildClimbWoodSections(const CanopyLibrary&,const CanopyAssembly&);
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
std::vector<OrganicTreeSource> BuildOrganicTreeSources(SceneData& scene,unsigned variantsPerSpecies=1u,bool betaPalette=false,bool includeBushy=false);
}
