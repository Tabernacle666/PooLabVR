#pragma once
#include "../forest/ForestCuts.h"
#include "Graphics.h"
#include "Jobs.h"
#include <memory>
#include "BuildingCampus.h"

namespace OASIS { struct VisualHydrography; }
namespace OASIS::Forest {
inline constexpr double BurnX(unsigned i){return Yard::SandX+(i?2.8:-2.8);}
inline constexpr double BurnZ=Yard::SandZ-2.;
inline PlantAddress BurnAddress(const PlantStock& stock,unsigned index){
    const auto root=stock.body.center+Yard::Point(BurnX(index),BurnZ);
    const int x=int(SectorIndex(root.x-stock.left,stock.step)),z=int(SectorIndex(root.z-stock.front,stock.step));
    return {stock.Owner(x,z,0).value(),LocalCell(x,z)*TreeSlotsPerCell+index};
}
inline uint32_t PlantHandle(const Population& p,TerritorialCatalog::Cell c,uint32_t ordinal){
    const auto key=p.stock.Owner(c.x,c.z,c.face);
    return key?p.handles.Handle({*key,ordinal}):0;
}
inline uint32_t ContinentalTreeId(const Population& p,TerritorialCatalog::Cell c,unsigned ordinal){
    return ordinal<TreeSlotsPerCell?PlantHandle(p,c,LocalCell(c.x,c.z)*TreeSlotsPerCell+ordinal):0u;
}
inline const Instance* FindContinentalInstance(const Population& population,uint32_t id){
    return population.Find(id);
}
inline std::span<const Instance> ContinentalCellInstances(const Population& population,TerritorialCatalog::Cell c,bool fruit=false){
    const auto count=fruit?FruitSlotsPerCell:TreeSlotsPerCell;
    const auto first=PlantHandle(population,c,(fruit?FruitStart:0u)+count*LocalCell(c.x,c.z));
    return population.Range(first,count);
}
inline uint32_t ContinentalGrassId(const Population& p,TerritorialCatalog::Cell c){
    return PlantHandle(p,c,GrassStart+LocalCell(c.x,c.z));
}
inline Pose ContinentalPose(const Population& population,const Instance& plant){
    const auto a=population.OrientationOf(plant);
    const auto p=population.Position(plant);
    Pose result{{float(p.x),float(p.y),float(p.z)},{0.f,std::sin(.5f*a.yaw),0.f,std::cos(.5f*a.yaw)}};
    if(a.pitch!=0.f||a.roll!=0.f){
        // DirectX row-vector convention: identical rotation order to HLSL.
        XMStoreFloat4(&result.q,XMQuaternionRotationMatrix(
            XMMatrixRotationY(a.yaw)*XMMatrixRotationX(a.pitch)*XMMatrixRotationZ(a.roll)));
    }
    return result;
}
inline bool ContinentalFruitVisible(const Instance& plant,float density)noexcept{
    return density>=1.f||(density>0.f&&float(plant.attribute&0x00ffffffu)/16777215.f<density);
}
Population BuildPopulation(JobSystem&,WorldPoint viewer,const SceneData&,const BuildingCampus&,const AtmosphereSettings&,std::shared_ptr<const VisualHydrography> hydro={});
}
