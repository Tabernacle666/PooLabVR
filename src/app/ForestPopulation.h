#pragma once
#include "../forest/ForestCuts.h"
#include "Graphics.h"
#include "BuildingCampus.h"

namespace OASIS::Forest {
// Stable IDs are grouped by actual spatial cell, independently of GPU sorting.
// Two adult candidates and eight regeneration candidates; density is continuous.
inline constexpr uint32_t TreeSlotsPerCell=10u,FernSlotsPerCell=2u,FruitSlotsPerCell=4u;
inline constexpr uint32_t ContinentalCells=uint32_t(TerritorialCatalog::CellCount);
inline constexpr uint32_t TreeIdLimit=TreeSlotsPerCell*ContinentalCells;
inline constexpr uint32_t FernIdLimit=TreeIdLimit+FernSlotsPerCell*ContinentalCells;
inline constexpr uint32_t FruitIdLimit=FernIdLimit+FruitSlotsPerCell*ContinentalCells;
// Three grass stands per four cells, in a deterministic shuffled order.
inline constexpr uint32_t GrassIdLimit=FruitIdLimit+3u*(ContinentalCells/4u);
static_assert(TerritorialCatalog::CellsPerSide%2u==0u&&GrassIdLimit<0x1000000u);
inline uint32_t ContinentalCellIndex(TerritorialCatalog::Cell c)noexcept{
    return uint32_t(c.z*TerritorialCatalog::CellsPerSide+c.x);
}
inline uint32_t ContinentalTreeId(TerritorialCatalog::Cell c,unsigned ordinal)noexcept{
    return ordinal<TreeSlotsPerCell?1u+TreeSlotsPerCell*ContinentalCellIndex(c)+ordinal:0u;
}
inline uint32_t ContinentalFruitId(TerritorialCatalog::Cell c,unsigned ordinal)noexcept{
    return ordinal<FruitSlotsPerCell?1u+FernIdLimit+FruitSlotsPerCell*ContinentalCellIndex(c)+ordinal:0u;
}
inline const Instance* FindContinentalInstance(const Population& population,uint32_t id){
    if(!id)return nullptr;
    const auto& instances=population.instances;
    const auto at=std::lower_bound(instances.begin(),instances.end(),id,
        [](const Instance& i,uint32_t key){return i.id<key;});
    return at!=instances.end()&&at->id==id?&*at:nullptr;
}
inline std::span<const Instance> ContinentalCellInstances(const Population& population,TerritorialCatalog::Cell c,bool fruit=false){
    if(!TerritorialCatalog::Valid(c))return {};
    const uint32_t first=fruit?ContinentalFruitId(c,0u):ContinentalTreeId(c,0u);
    const auto count=fruit?FruitSlotsPerCell:TreeSlotsPerCell;
    const auto& v=population.instances;
    const auto begin=std::lower_bound(v.begin(),v.end(),first,[](const Instance& i,uint32_t key){return i.id<key;});
    const auto end=std::lower_bound(begin,v.end(),first+count,[](const Instance& i,uint32_t key){return i.id<key;});
    return {begin,end};
}
inline bool ContinentalFruitVisible(const Instance& plant,float density)noexcept{
    return density>=1.f||(density>0.f&&float(plant.pad[1]&0x00ffffffu)/16777215.f<density);
}
// Immutable CPU catalogue, like the donor's offline Populate. No per-frame
// per-tree selection or WorldRegistry publication. The GPU will own the cut.
Population BuildPopulation(const SceneData&,const BuildingCampus&,const AtmosphereSettings&);
}
