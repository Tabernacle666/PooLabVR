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
    result.instances.reserve(size_t(cells)*result.treesPerCell);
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
    return result;
}
}
