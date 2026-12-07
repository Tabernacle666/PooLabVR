#include "ForestPopulation.h"
#include "BotanicalVariation.h"
#include "OrganicForest.h"
#include <algorithm>
#include <cmath>

namespace OASIS::Forest {
Population BuildPopulation(const SceneData& scene,const BuildingCampus& building,const AtmosphereSettings& atmosphere){
    const auto& territory=building.Territory();
    Population result;
    result.groundY=territory.Position({0,0},0u).y;
    // C2 reception: exactly the donor's nominal density. No live population
    // rebuild, no profile override, no new PTLAS allocation strategy.
    result.treesPerCell=1u;
    constexpr uint32_t cells=uint32_t(TerritorialCatalog::CellCount);
    static_assert(TerritorialCatalog::CellsPerSide==1000);
    result.instances.reserve(size_t(cells)*(scene.forestUnderstory.empty()?1u:3u));
    std::array<uint32_t,4> models{};
    std::array<float,4> radius{};
    for(uint32_t species=0;species<4u;++species){
        const auto& assemblies=scene.canopy.species[std::min(species,2u)].assemblies;
        if(assemblies.empty()||(species==3u&&assemblies.size()!=2u))Fail("Forest population missing canonical species");
        models[species]=species==3u?assemblies.back():assemblies.front();
        if(species==3u&&scene.canopy.assemblies.at(models[species]).variation!=BushyBroadleafVariant)
            Fail("Forest population missing donor bushy model");
        const auto& assembly=scene.canopy.assemblies.at(models[species]);
        for(auto mesh:assembly.meshes){
            const auto b=scene.meshes.ranges.at(mesh).bounds;
            radius[species]=std::max(radius[species],std::hypot(b.x,b.z)+b.w);
        }
    }
    // The C3 population extension may reuse the same stable cell identity.
    {
        for(int z=0;z<TerritorialCatalog::CellsPerSide;++z)for(int x=0;x<TerritorialCatalog::CellsPerSide;++x){
            const TerritorialCatalog::Cell cell{x,z};
            const uint32_t seed=TerritorialCatalog::Seed(cell,0x03u);
            const auto pos=territory.Position(cell,0x54455252u);
            const float roll=BotanicalVariation::Random(seed^0x53504543u);
            uint32_t species=roll<atmosphere.firShare?0u:roll<atmosphere.firShare+atmosphere.spruceShare?1u:2u;
            const float scale=BotanicalVariation::Plant(BotanicalVariation::Random(seed),atmosphere.treeMin,atmosphere.treeMax);
            // Identical donor rule: the fourth model is a botanical variant,
            // not an LOD or a new tree placement.
            if(species==2u&&BotanicalVariation::TreeForm(seed,4u,scale)==2u)species=3u;
            if(!building.AllowsTree(pos,radius[species]*scale))continue;
            const uint32_t id=1u+uint32_t(z*TerritorialCatalog::CellsPerSide+x);
            result.instances.push_back({pos.x,pos.z,scale,XM_2PI*BotanicalVariation::Random(seed^0x816u),models[species],id});
        }
    }
    if(!scene.forestUnderstory.empty()){
        if(scene.forestUnderstory.size()!=6u||scene.canopy.assemblies.size()!=4u)Fail("Continental understory model order");
        result.fernBakedDensity=.25f*float(std::clamp(std::lround(atmosphere.fernDensity*4.f),4l,16l));
        // Stable, non-overlapping ID bands, sorted by ID for contact queries.
        for(unsigned family=0;family<2u;++family)
            for(int z=0;z<TerritorialCatalog::CellsPerSide;++z)for(int x=0;x<TerritorialCatalog::CellsPerSide;++x){
                const TerritorialCatalog::Cell cell{x,z};
                const uint32_t seed=TerritorialCatalog::Seed(cell,family?0x04u:0x4645524eu);
                const unsigned form=seed%3u,model=family*3u+form;
                auto pos=territory.Position(cell,family?0x46525549u:0x4645524eu);
                float scale=1.f,yaw=XM_2PI*BotanicalVariation::Random(seed^0x816u);
                if(!family){
                    const auto bounds=territory.Bounds(cell);
                    pos.x=float((bounds.left+bounds.right)*.5);pos.z=float((bounds.front+bounds.back)*.5);
                    yaw=XM_PIDIV2*float((seed>>8u)%4u);
                }else{
                    constexpr float lo[]{.75f,.667f,.727f},hi[]{1.25f,1.333f,1.273f};
                    scale=std::clamp(BotanicalVariation::Plant(BotanicalVariation::Random(seed^0x5343414cu),
                        atmosphere.fruitMin,atmosphere.fruitMax),lo[form],hi[form]);
                }
                if(!building.AllowsTree(pos,scene.forestUnderstory[model].radius*scale))continue;
                const uint32_t id=1u+uint32_t(z*TerritorialCatalog::CellsPerSide+x)+(family+1u)*cells;
                const uint32_t densityKey=uint32_t(BotanicalVariation::Random(seed^0x44454e53u)*16777215.f);
                result.instances.push_back({pos.x,pos.z,scale,yaw,4u+model,id,{0u,densityKey}});
            }
    }
    return result;
}
}
