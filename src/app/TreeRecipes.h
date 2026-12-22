#pragma once
#include "../forest/ForestModels.inc"
#include <array>
#include <cstdint>

namespace OASIS {
inline constexpr uint32_t BushyBroadleafVariant=0x42555348u;
inline constexpr uint32_t YoungTreeVariant=0x594f554eu;
inline constexpr uint32_t VeteranBroadleafVariant=0x56455445u;
inline constexpr std::array<std::array<uint32_t,2>,6> ContinentalRecipes{{
    {0u,YoungTreeVariant},{1u,YoungTreeVariant},{2u,0u},
    {2u,BushyBroadleafVariant},{2u,YoungTreeVariant},{2u,VeteranBroadleafVariant}
}};
inline constexpr unsigned ContinentalTreeModels=unsigned(ContinentalRecipes.size());
static_assert(ContinentalTreeModels==OASIS_TREE_MODELS);
inline constexpr bool YoungModel(unsigned model){
    return model<ContinentalTreeModels&&ContinentalRecipes[model][1]==YoungTreeVariant;
}
// The legacy catalogue adds broadleaf variants only. It shares the two saplings.
inline constexpr unsigned TreeRecipeCount(unsigned variants,bool continental){
    return continental?ContinentalTreeModels:2u+variants;
}
inline constexpr std::array<uint32_t,2> TreeRecipe(unsigned model,bool continental){
    if(continental||model<2u)return ContinentalRecipes[model];
    return {2u,model-2u};
}
}
