#pragma once
#include "Assets.h"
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
// Slots: adult conifers, established broadleaf, mature bushy, young broadleaf,
// veteran broadleaf, young conifers.
inline constexpr uint32_t YoungBroadleafVariantB=0x594f554fu, VeteranBroadleafVariantB=0x56455446u;
inline constexpr unsigned ContinentalTreeModels=10u;
inline constexpr unsigned WillowStudyCount=3u;
inline constexpr unsigned WillowReviewCount=1u,WillowReviewFirst=0u;
inline constexpr uint64_t WillowTrianglePlateau=10000000ull;
inline constexpr uint32_t WillowVariantFirst=0x57494c50u;
inline constexpr std::array<const char*,WillowStudyCount> WillowNames{"FONTAINE","RIDEAUX","CASCADE"};
inline constexpr double WillowReviewOffset(unsigned i){return double(i)*44.;}
inline constexpr bool IsWillowVariant(uint32_t v){return v>=WillowVariantFirst&&v<WillowVariantFirst+WillowStudyCount;}
inline constexpr std::array<std::array<uint32_t,2>,7> ContinentalExtraRecipes{{
    {2u,BushyBroadleafVariant},{2u,YoungTreeVariant},{2u,VeteranBroadleafVariant},
    {0u,YoungTreeVariant},{1u,YoungTreeVariant},
    {2u,YoungBroadleafVariantB},{2u,VeteranBroadleafVariantB}
}};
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
