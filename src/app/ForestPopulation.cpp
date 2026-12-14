#include "ForestPopulation.h"
#include "BotanicalVariation.h"
#include "OrganicForest.h"
#include "Hydrography.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <exception>

namespace OASIS::Forest {
Population BuildPopulation(JobSystem& jobs,WorldPoint viewer,const SceneData& scene,const BuildingCampus& building,const AtmosphereSettings& atmosphere,std::shared_ptr<const VisualHydrography> hydro){
    const auto& territory=building.Territory();
    Population result;
    result.treesPerCell=TreeSlotsPerCell; // candidate capacity, never a compulsory occupancy
    if(scene.canopy.assemblies.size()!=ContinentalTreeModels)Fail("Forest biology model order");
    if(scene.canopy.assemblies[3].variation!=BushyBroadleafVariant||
       scene.canopy.assemblies[4].variation!=YoungTreeVariant||
       scene.canopy.assemblies[5].variation!=VeteranBroadleafVariant||
       scene.canopy.assemblies[6].variation!=YoungTreeVariant||
       scene.canopy.assemblies[7].variation!=YoungTreeVariant)Fail("Forest biology age recipes");
    std::array<float,ContinentalTreeModels> radius{};
    for(unsigned model=0;model<radius.size();++model){
        const auto& assembly=scene.canopy.assemblies[model];
        // Actual horizontal crown/root envelope, not a height-inflated sphere.
        for(const auto& p:assembly.placements)for(const auto& end:{p.root,p.tip})
            radius[model]=std::max(radius[model],std::hypot(end.x,end.z)+std::max(p.radius0,p.radius1));
    }
    const auto domain=territory.Domain();
    const auto densityAt=[domain](XMFLOAT3 p){
        return BotanicalVariation::ForestDensity(float(p.x-domain.left),float(p.z-domain.front));
    };
    const auto random=[](uint32_t seed,uint32_t salt){return BotanicalVariation::Random(seed^salt);};
    const auto habitat=[hydro](XMFLOAT3 pos){return hydro?hydro->At(pos):VisualHydrography::Forest;};
    const auto isYoung=[](unsigned model){return model==4u||model>=6u;};
    const auto candidates=[=,&building,&territory](int x,int z,auto emit){
        const TerritorialCatalog::Cell cell{x,z};
        for(unsigned ordinal=0;ordinal<TreeSlotsPerCell;++ordinal){
            const uint32_t seed=TerritorialCatalog::Seed(cell,0x54524545u^(ordinal+1u)*0x9e3779b9u);
            const auto pos=territory.Position(cell,0x504c414eu^(ordinal+1u)*0x85ebca6bu);
            // A glade, marsh or lake is not an accepted tree habitat.
            if(habitat(pos)!=VisualHydrography::Forest)continue;
            const float d=densityAt(pos);
            const bool young=ordinal>=2u;
            const float grove=BotanicalVariation::Field(float(pos.x-domain.left),float(pos.z-domain.front),37.f,0x47524f56u);
            // Eight young candidate slots vs two established-tree slots:
            // fourfold regeneration opportunity, strongest in dense groves.
            const float chance=young?std::clamp(d*(.5f+.5f*d)*(.65f+.7f*grove),0.f,1.f):std::min(1.f,1.12f*d);
            if(random(seed,0x44454e53u)>=chance)continue;
            const float roll=random(seed,0x53504543u);
            unsigned species=roll<atmosphere.firShare?0u:roll<atmosphere.firShare+atmosphere.spruceShare?1u:2u;
            const float growth=BotanicalVariation::Plant(random(seed,0x414745u),atmosphere.treeMin,atmosphere.treeMax);
            // Rare conifers are emergent adults, not saplings hidden among
            // the deciduous canopy. Preserve the species roll and candidate IDs.
            const bool conifer=species<2u;
            unsigned model=species;
            if(!conifer)model=young?4u:growth<.80f?2u:growth<1.25f?3u:5u;
            const bool youngTree=isYoung(model);
            const float sizeRoll=random(seed,0x53495a45u);
            const float scale=(conifer?std::lerp(2.1f,2.7f,sizeRoll):std::lerp(.85f,1.15f,sizeRoll))*
                (hydro&&youngTree?1.5f:1.f);
            if(!building.AllowsTree(pos,radius[model]*scale))continue;
            emit({pos.x,pos.z,scale,XM_2PI*random(seed,0x816u),model,ordinal,0u,0u,pos.y});
        }
    };
    if(!scene.forestUnderstory.empty()&&scene.forestUnderstory.size()!=7u)Fail("Continental understory model order");
    result.fernBakedDensity=.25f*float(std::clamp(std::lround(atmosphere.fernDensity*4.f),4l,16l));
    // BuildingCampus belongs to the enclosing session. Keep only its immutable
    // placement inputs and copy all short-lived recipe data, including mesh radii.
    const bool understory=!scene.forestUnderstory.empty();
    std::array<float,7> coverRadius{};
    if(understory)for(size_t i=0;i<coverRadius.size();++i)coverRadius[i]=scene.forestUnderstory[i].radius;
    result.prepare=[=,&building,&territory](PlantPage& page,uint32_t base){
        page.plants.clear();
        auto& plants=page.plants;
        PopulateTrees(page,[&](int x,int z,auto emit){
            candidates(x,z,[&](Instance i){
                i.id+=base+TreeSlotsPerCell*LocalCell(x,z);
                emit(i);
            });
        },[](int x,int z){return TerritorialCatalog::Valid(TerritorialCatalog::Cell{x,z});},isYoung);
        if(understory){
            for(unsigned family=0;family<2u;++family)
                for(int z=page.z;z<page.z+page.depth;++z)for(int x=page.x;x<page.x+page.width;++x){
                    const TerritorialCatalog::Cell cell{x,z};
                    const unsigned slots=family?FruitSlotsPerCell:FernSlotsPerCell;
                    for(unsigned ordinal=0;ordinal<slots;++ordinal){
                        const uint32_t seed=TerritorialCatalog::Seed(cell,(family?0x46525549u:0x4645524eu)^(ordinal+1u)*0x9e3779b9u);
                        const auto pos=territory.Position(cell,(family?0x42555348u:0x46524f54u)^(ordinal+1u)*0x85ebca6bu);
                        const auto biome=habitat(pos);
                        if(biome>=VisualHydrography::Marsh||(!family&&biome==VisualHydrography::Clearing))continue;
                        const float d=densityAt(pos);
                        const float patch=BotanicalVariation::Field(float(pos.x-domain.left),float(pos.z-domain.front),19.f,family?0x46525549u:0x4645524eu);
                        const float chance=std::clamp(d*(.65f+.70f*patch)*(family?1.f:.92f),0.f,1.f);
                        if(random(seed,0x434f5645u)>=chance)continue;
                        const unsigned form=seed%3u,model=family*3u+form;
                        float scale=1.f;
                        if(family){
                            constexpr float lo[]{.75f,.667f,.727f},hi[]{1.25f,1.333f,1.273f};
                            scale=std::clamp(BotanicalVariation::Plant(random(seed,0x5343414cu),
                                atmosphere.fruitMin,atmosphere.fruitMax),lo[form],hi[form]);
                        }
                        if(hydro)scale*=family?3.f:2.f;
                        if(!building.AllowsTree(pos,coverRadius[model]*scale))continue;
                        const uint32_t id=base+(family?FruitStart:FernStart)+slots*LocalCell(x,z)+ordinal;
                        const uint32_t densityKey=uint32_t(random(seed,0x44454e53u)*16777215.f);
                        plants.push_back({pos.x,pos.z,scale,XM_2PI*random(seed,0x816u),ContinentalTreeModels+model,id,0u,densityKey,pos.y});
                    }
                }
        }
        if(understory){
            constexpr unsigned grassModel=ContinentalTreeModels+6u;
            // Stand heights and quarter turns depend only on the creation cell.
            for(int z=page.z;z<page.z+page.depth;++z)for(int x=page.x;x<page.x+page.width;++x){
                const TerritorialCatalog::Cell cell{x,z};
                const auto q=unsigned(x&1)+2u*unsigned(z&1);
                const uint32_t id=base+GrassStart+LocalCell(cell.x,cell.z);
                const bool low=q==LowQuadrant(x,z);
                const auto seed=TerritorialCatalog::Seed(cell,0x47524153u);
                const auto bounds=territory.Bounds(cell);
                const float x=float((bounds.left+bounds.right)*.5),z=float((bounds.front+bounds.back)*.5);
                const XMFLOAT3 pos{x,territory.Support(x,z),z};
                if(habitat(pos)==VisualHydrography::Lake)continue;
                // Keep the open glades tall and the understory below most shrub
                // crowns. The transition changes only height, never stand density.
                // This is a world-space habitat field, not a camera distance fade.
                constexpr float clearingHeight=1.68f,understoryHeight=.65f;
                const float forestWeight=std::clamp((densityAt(pos)-.15f)/.25f,0.f,1.f);
                const float height=std::lerp(clearingHeight,understoryHeight,
                    forestWeight*forestWeight*(3.f-2.f*forestWeight));
                if(!building.AllowsTree(pos,coverRadius[6]))continue;
                const float yaw=float(seed&3u)*XM_PIDIV2;
                plants.push_back({pos.x,pos.z,1.f,yaw,
                    grassModel,id,0u,GrassAttribute(height,low),pos.y});
            }
        }
        const auto& body=territory.Body();
        for(auto& plant:plants){
            const auto up=body.Up({plant.x,plant.y,plant.z});
            plant.pitch=float(std::asin(std::clamp(up.z,-1.,1.)));
            plant.roll=float(std::atan2(-up.x,up.y));
        }
        if(!std::is_sorted(plants.begin(),plants.end(),[](const Instance& a,const Instance& b){return a.id<b.id;}))
            Fail("Continental biology identity order");
    };
    // The campus biome supplies its intersection with the geodesic stock.
    // Include the original campus while the entire native surface contributes.
    const auto center=territory.Body().Surface(viewer);
    const auto reach=std::max(7000.,double(building.OpticalFarMeters({float(viewer.x),float(viewer.y),float(viewer.z)},0.f)));
    const auto axis=[](double value,double origin){
        return std::clamp(int(std::floor((value-origin)/TerritorialTileMeters/PageWidth)),0,
            (TerritorialCatalog::CellsPerSide-1)/PageWidth);
    };
    std::vector<std::pair<PlantPage*,uint32_t>> requested;
    for(int z=axis(center.z-reach,domain.front);z<=axis(center.z+reach,domain.front);++z)
    for(int x=axis(center.x-reach,domain.left);x<=axis(center.x+reach,domain.left);++x){
        auto& page=result.pages[{x,z}];
        page.x=x*PageWidth;page.z=z*PageWidth;
        page.width=std::min(PageWidth,TerritorialCatalog::CellsPerSide-page.x);
        page.depth=std::min(PageWidth,TerritorialCatalog::CellsPerSide-page.z);
        requested.emplace_back(&page,result.handles.Admit({x,z}));
    }
    std::vector<std::exception_ptr> failures(requested.size());
    auto run=[&](uint32_t first,uint32_t last){
        for(auto i=first;i<last;++i)try{result.prepare(*requested[i].first,requested[i].second);}catch(...){failures[i]=std::current_exception();}
    };
    jobs.ParallelFor(uint32_t(requested.size()),1,[](void* context,uint32_t first,uint32_t last){
        (*static_cast<decltype(run)*>(context))(first,last);
    },&run);
    for(const auto& error:failures)if(error)std::rethrow_exception(error);
    return result;
}
}
