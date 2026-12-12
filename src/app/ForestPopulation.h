#pragma once
#include "../forest/ForestCuts.h"
#include "Graphics.h"
#include "BuildingCampus.h"

namespace OASIS { struct VisualHydrography; }
namespace OASIS::Forest {
// Stable IDs are grouped by actual spatial cell, independently of GPU sorting.
// Two adult candidates and eight regeneration candidates; density is continuous.
inline constexpr uint32_t TreeSlotsPerCell=10u,FernSlotsPerCell=2u,FruitSlotsPerCell=4u;
inline constexpr uint32_t ContinentalCells=uint32_t(TerritorialCatalog::CellCount);
inline constexpr uint32_t TreeIdLimit=TreeSlotsPerCell*ContinentalCells;
inline constexpr uint32_t FernIdLimit=TreeIdLimit+FernSlotsPerCell*ContinentalCells;
inline constexpr uint32_t FruitIdLimit=FernIdLimit+FruitSlotsPerCell*ContinentalCells;
// Preserve the original three tall-grass IDs per block; append one low stand ID.
// Botanical IDs are uint32_t. The PTLAS uses the actual sorted GPU array index.
inline constexpr uint32_t GrassHighIdLimit=FruitIdLimit+3u*(ContinentalCells/4u);
inline constexpr uint32_t GrassIdLimit=GrassHighIdLimit+ContinentalCells/4u;
static_assert(TerritorialCatalog::CellsPerSide%2u==0u&&GrassHighIdLimit==16750000u);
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
// The existing 2x2 block has three high IDs and one low ID. Keep the
// mapping shared between the producer and local interaction queries.
inline uint32_t ContinentalGrassId(TerritorialCatalog::Cell c)noexcept{
    if(!TerritorialCatalog::Valid(c))return 0u;
    const TerritorialCatalog::Cell block{c.x&~1,c.z&~1};
    const uint32_t blockIndex=uint32_t(block.z/2)*(TerritorialCatalog::CellsPerSide/2u)+uint32_t(block.x/2);
    const unsigned q=unsigned(c.x-block.x)+2u*unsigned(c.z-block.z);
    const unsigned low=TerritorialCatalog::Seed(block,0x47524153u)%4u;
    return q==low?1u+GrassHighIdLimit+blockIndex:
        1u+FruitIdLimit+3u*blockIndex+q-unsigned(q>low);
}
inline Pose ContinentalPose(const Population& population,const Instance& plant){
    const auto a=population.OrientationOf(plant);
    Pose result{{plant.x,population.groundY,plant.z},{0.f,std::sin(.5f*a.yaw),0.f,std::cos(.5f*a.yaw)}};
    if(a.pitch!=0.f||a.roll!=0.f){
        // DirectX row-vector convention: identical rotation order to HLSL.
        XMStoreFloat4(&result.q,XMQuaternionRotationMatrix(
            XMMatrixRotationY(a.yaw)*XMMatrixRotationX(a.pitch)*XMMatrixRotationZ(a.roll)));
    }
    return result;
}
inline bool ContinentalFruitVisible(const Instance& plant,float density)noexcept{
    return density>=1.f||(density>0.f&&float(plant.pad[1]&0x00ffffffu)/16777215.f<density);
}
// Immutable CPU catalogue, like the donor's offline Populate. No per-frame
// per-tree selection or WorldRegistry publication. The GPU will own the cut.
Population BuildPopulation(const SceneData&,const BuildingCampus&,const AtmosphereSettings&,const VisualHydrography* hydro=nullptr);
}
