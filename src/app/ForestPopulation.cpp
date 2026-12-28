#include "ForestPopulation.h"
#include "KenogamiSurvey.h"
#include "../forest/PlantStock.h"
#include "BotanicalVariation.h"
#include "OrganicForest.h"
#include "Hydrography.h"
#include "OceanGeography.h"
#include "WorldPlantBake.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <exception>

namespace OASIS::Forest {
Population BuildPopulation(JobSystem& jobs,WorldPoint viewer,const SceneData& scene,const BuildingCampus& building,const AtmosphereSettings& atmosphere,std::shared_ptr<const VisualHydrography> hydro){
    const auto sites=std::make_shared<const BuildingCampus::PlantSites>(building.SnapshotPlantSites());
    const auto& territory=sites->terrain.Catalogue();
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
    const PlantStock stock{territory.Body(),domain.left,domain.front,TerritorialTileMeters};
    const auto allows=[sites](XMFLOAT3 p,float extent,int face){
        if(!std::isfinite(p.y))return false;
        return face||!sites->terrain.Catalogue().Contains(p.x,p.z)||
            BuildingCampus::PlantSites::Allows(sites->terrain,sites->clearances,p,extent);
    };
    const auto densityAt=[stock](WorldPoint p,int face){
        return stock.Field(p,face,[](double x,double z){return BotanicalVariation::ForestDensity(float(x),float(z));});
    };
    const auto field=[stock](WorldPoint p,int face,float period,uint32_t salt){
        return stock.Field(p,face,[=](double x,double z){return BotanicalVariation::Field(float(x),float(z),period,salt);});
    };
    const auto random=[](uint32_t seed,uint32_t salt){return BotanicalVariation::Random(seed^salt);};
    result.habitat=[](WorldPoint relative,double radius){
        return EarthFreeRoam()?ActiveEarthAtlas->MayContainVegetation(relative,radius):FirstPlanetReception||OceanGeography::Coast(relative)<=radius;
    };
    const auto habitat=[hydro,stock,domain](XMFLOAT3 pos,int face,bool shore){
        if(EarthFreeRoam()){
            const auto relative=PlantStock::Global(WorldPoint{pos.x,pos.y,pos.z}-stock.body.center,face);
            if(!ActiveEarthAtlas->At(relative).Grass())return VisualHydrography::Lake;
            return VisualHydrography::Forest;
        }
        if(!face&&pos.x>=domain.left&&pos.x<domain.right&&pos.z>=domain.front&&pos.z<domain.back)
            return hydro?hydro->At(pos):VisualHydrography::Forest;
        if(!shore)return VisualHydrography::Forest;
        const auto relative=PlantStock::Global(WorldPoint{pos.x,pos.y,pos.z}-stock.body.center,face);
        return OceanGeography::Coast(relative)>0.f?VisualHydrography::Lake:VisualHydrography::Forest;
    };
    const auto isYoung=[](unsigned model){return model==4u||model>=6u;};
    const auto candidates=[=,&territory](int x,int z,int face,WorldPoint anchor,bool shore,auto emit){
        const TerritorialCatalog::Cell cell{x,z,face};
        for(unsigned ordinal=0;ordinal<TreeSlotsPerCell;++ordinal){
            const uint32_t seed=TerritorialCatalog::Seed(cell,0x54524545u^(ordinal+1u)*0x9e3779b9u);
            const auto root=territory.PlantPosition(cell,0x504c414eu^(ordinal+1u)*0x85ebca6bu);
            const XMFLOAT3 pos{float(root.x),float(root.y),float(root.z)};
            // A glade, marsh or lake is not an accepted tree habitat.
            if(!std::isfinite(pos.y)||habitat(pos,face,shore)!=VisualHydrography::Forest)continue;
            float d=densityAt(root,face);
            EarthSample geo{};float geoScale=1.f;
            if(EarthFreeRoam()){
                const auto relative=PlantStock::Global(root-stock.body.center,face);
                geo=ActiveEarthAtlas->At(relative);
                if(ReceptionHasCrops()&&(!KenogamiSurvey::Wooded(geo)||
                   !KenogamiSurvey::InArea(relative)||
                   (relative-KenogamiSurvey::Centre()).Length()<12.))continue;
                if(geo.TreeWeight()<=0.f)continue;
                if(KenoMode==KenoPass::Works&&KenogamiSurvey::Works().Clearance(relative,2.5))continue;
                if(geo.Tropical())d=std::max(d,.75f); // existing HIGH recipe
                d*=geo.TreeWeight();                   // MED remains the normal dense forest
                if(geo.biome==6||geo.biome==11){
                    const auto latitude=std::abs(EarthGeo::Geographic(relative).lat);
                    const float north=float(std::clamp((latitude-57.)/17.,0.,1.));
                    d*=std::lerp(1.f,.20f,north);
                    geoScale=std::lerp(1.f,.35f,north);
                }
            }
            if(EarthFreeRoam()&&SweniFrame().contains(PlantStock::Global(root-stock.body.center,face)))continue;
            if(!EarthFreeRoam()&&FirstPlanetReception&&ReceptionTreeProfile==ReceptionTrees::High)d=std::max(d,.75f);
            if(FirstPlanetReception&&ReceptionTreeProfile==ReceptionTrees::Max)d=1.f;
            const bool young=ordinal>=2u;
            const float grove=field(root,face,37.f,0x47524f56u);
            // Eight young candidate slots vs two established-tree slots:
            // fourfold regeneration opportunity, strongest in dense groves.
            const float chance=young?std::clamp(d*(.5f+.5f*d)*(.65f+.7f*grove),0.f,1.f):std::min(1.f,1.12f*d);
            if(random(seed,0x44454e53u)>=chance)continue;
            const float roll=random(seed,0x53504543u);
            // In the mixed Lac Saint-Jean woodland retain pockets of hardwoods
            // among spruce and fir. Density still comes from surveyed cover.
            float conifers=geo.ConiferShare();
            if(EarthFreeRoam()&&KenoMode==KenoPass::Works)
                conifers=std::clamp(.3f*conifers+.18f+.5f*grove,.28f,.91f);
            const float fir=EarthFreeRoam()?conifers*.5f:atmosphere.firShare;
            const float spruce=EarthFreeRoam()?conifers*.5f:atmosphere.spruceShare;
            unsigned species=roll<fir?0u:roll<fir+spruce?1u:2u;
            const float growth=BotanicalVariation::Plant(random(seed,0x414745u),atmosphere.treeMin,atmosphere.treeMax);
            // Rare conifers are emergent adults, not saplings hidden among
            // the deciduous canopy. Preserve the species roll and candidate IDs.
            const bool conifer=species<2u;
            unsigned model=species;
            if(!conifer)model=young?4u:growth<.80f?2u:growth<1.25f?3u:5u;
            const bool youngTree=isYoung(model);
            const float sizeRoll=random(seed,0x53495a45u);
            const float scale=(conifer?std::lerp(2.1f,2.7f,sizeRoll):std::lerp(.85f,1.15f,sizeRoll))*
                (hydro&&youngTree?1.5f:1.f)*geoScale;
            if(FirstPlanetReception&&!EarthFreeRoam()){
                const auto world=stock.body.center+PlantStock::Global(root-stock.body.center,face);
                if(ReceptionGrid::RoadDistance(world,stock.body)<ReceptionGrid::RoadHalf+radius[model]*scale)continue;
            }
            if(!allows(pos,radius[model]*scale,face))continue;
            const auto offset=RelativeTo(root,anchor);
            emit({offset.x,offset.z,scale,XM_2PI*random(seed,0x816u),model,ordinal,0u,0u,offset.y},root);
        }
    };
    if(!scene.forestUnderstory.empty()&&scene.forestUnderstory.size()!=7u)Fail("Continental understory model order");
    result.fernBakedDensity=.25f*float(std::clamp(std::lround(atmosphere.fernDensity*4.f),4l,16l));
    // A queued recipe may finish after RunVr returns. The allows closure
    // owns the snapshot that also backs the referenced territorial catalogue.
    const bool understory=!scene.forestUnderstory.empty();
    std::array<float,7> coverRadius{};
    if(understory)for(size_t i=0;i<coverRadius.size();++i)coverRadius[i]=scene.forestUnderstory[i].radius;
    const auto recipe=[=,&territory](PlantPage& page,uint32_t base){
        page.plants.clear();page.grassExcluded.clear();
        // Include jitter, terrain grading and the entire creation box.
        // A straddling page is always resolved at the individual roots.
        const auto coast=OceanGeography::Coast(page.origin-stock.body.center);
        const double margin=stock.Width()+2.*stock.step;
        if(EarthFreeRoam()){
            if(!ActiveEarthAtlas->MayContainVegetation(page.origin-stock.body.center,margin))return;
        }else if(coast>margin)return;
        const bool shore=EarthFreeRoam()||coast>=-margin;
        const auto face=page.key.layer;
        const auto anchor=PlantStock::Local(page.origin-stock.body.center,face)+stock.body.center;
        const auto owns=[&](int x,int z){return stock.Owner(x,z,face)==page.key;};
        auto& plants=page.plants;
        if(FirstPlanetReception&&!EarthFreeRoam()&&ReceptionTreeProfile==ReceptionTrees::Low){
            for(int z=page.z;z<page.z+page.depth;++z)for(int x=page.x;x<page.x+page.width;++x){
                if(!owns(x,z))continue;
                const int group=int(std::floor(double(x)/20.));
                const int chosen=group*20+int(ReceptionGrid::Hash(group,z,uint32_t(face)+666u)%20u);
                if(x!=chosen)continue;
                const TerritorialCatalog::Cell cell{x,z,face};
                const auto root=territory.PlantPosition(cell,0x504c414eu);
                if(!std::isfinite(root.y))continue;
                const auto world=stock.body.center+PlantStock::Global(root-stock.body.center,face);
                if(ReceptionGrid::RoadDistance(world,stock.body)<ReceptionGrid::RoadHalf+radius[5])continue;
                const auto offset=RelativeTo(root,anchor);
                const auto id=base+TreeSlotsPerCell*LocalCell(x,z);
                plants.push_back({offset.x,offset.z,1.f,float(ReceptionGrid::Unit(x,z,666u)*XM_2PI),5u,id,0u,0u,offset.y});
            }
        }else if(!FirstPlanetReception||ReceptionTreeProfile!=ReceptionTrees::None)PopulateTrees(page,[&](int x,int z,int orientation,auto emit){
            const auto owner=stock.Owner(x,z,orientation);
            if(!owner)return;
            candidates(x,z,orientation,anchor,shore||*owner!=page.key,[&](Instance i,WorldPoint root){
                i.id+=base+TreeSlotsPerCell*LocalCell(x,z);
                emit(i,root);
            });
        },[](int,int){return true;},isYoung,[&](WorldPoint root,int orientation,double gap,auto visit){
            return stock.Earlier(root,orientation,gap,visit);
        });
        std::erase_if(plants,[&](const Instance& i){
            const int cell=int((i.id-base)/TreeSlotsPerCell);
            return !owns(page.x+cell%PageWidth,page.z+cell/PageWidth);
        });
        const bool sweniPage=EarthFreeRoam()&&SweniFrame().contains(page.origin-stock.body.center,margin);
        if(sweniPage){
            const auto& grove=Sweni::trees();
            for(unsigned j=0;j<grove.size();++j){
                const auto& t=grove[j];
                const auto root=PlantStock::Local(SweniFrame().at(t.p),face)+stock.body.center;
                if(root.y<stock.body.center.y)continue;
                const int x=int(std::floor((root.x-domain.left)/TerritorialTileMeters));
                const int z=int(std::floor((root.z-domain.front)/TerritorialTileMeters));
                if(x<page.x||x>=page.x+page.width||z<page.z||z>=page.z+page.depth||!owns(x,z))continue;
                const auto b=territory.Bounds(TerritorialCatalog::Cell{x,z,face});
                if(std::abs(stock.body.TangentHeight((b.left+b.right)*.5,(b.front+b.back)*.5)-root.y)>32.)continue;
                const auto offset=RelativeTo(root,anchor);
                uint32_t id=base+TreeSlotsPerCell*LocalCell(x,z);
                while(std::any_of(plants.begin(),plants.end(),[&](auto& i){return i.id==id;}))++id;
                plants.push_back({offset.x,offset.z,t.size,float(XM_2PI*Sweni::unit(j+14)),t.model,id,0u,0u,offset.y});
            }
            std::sort(plants.begin(),plants.end(),[](auto& a,auto& b){return a.id<b.id;});
        }
        if(understory&&(!FirstPlanetReception||sweniPage)){
            for(unsigned family=0;family<2u;++family)
                for(int z=page.z;z<page.z+page.depth;++z)for(int x=page.x;x<page.x+page.width;++x){
                    if(!owns(x,z))continue;
                    const TerritorialCatalog::Cell cell{x,z,face};
                    const unsigned slots=family?FruitSlotsPerCell:FernSlotsPerCell;
                    for(unsigned ordinal=0;ordinal<slots;++ordinal){
                        const uint32_t seed=TerritorialCatalog::Seed(cell,(family?0x46525549u:0x4645524eu)^(ordinal+1u)*0x9e3779b9u);
                        const auto root=territory.PlantPosition(cell,(family?0x42555348u:0x46524f54u)^(ordinal+1u)*0x85ebca6bu);
                        const XMFLOAT3 pos{float(root.x),float(root.y),float(root.z)};
                        if(!std::isfinite(pos.y))continue;
                        if(sweniPage){
                            const auto q=SweniFrame().local(PlantStock::Global(root-stock.body.center,face));
                            if(family||!Sweni::edge(q)||Sweni::bank(q)< -27.)continue;
                        }
                        const auto biome=habitat(pos,face,shore);
                        if(biome>=VisualHydrography::Marsh||(!family&&biome==VisualHydrography::Clearing))continue;
                        const float d=densityAt(root,face);
                        const float patch=field(root,face,19.f,family?0x46525549u:0x4645524eu);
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
                        if(!allows(pos,coverRadius[model]*scale,face))continue;
                        const uint32_t id=base+(family?FruitStart:FernStart)+slots*LocalCell(x,z)+ordinal;
                        const uint32_t densityKey=uint32_t(random(seed,0x44454e53u)*16777215.f);
                        const auto offset=RelativeTo(root,anchor);
                        plants.push_back({offset.x,offset.z,scale,XM_2PI*random(seed,0x816u),ContinentalTreeModels+model,id,0u,densityKey,offset.y});
                    }
                }
        }
        if(understory&&(!FirstPlanetReception||ReceptionHasGrass())){
            constexpr unsigned grassModel=ContinentalTreeModels+6u;
            const auto layout=Grass::ActiveLayout();
            static_assert(TerritorialTileMeters==Grass::CellSize);
            for(int z=page.z;z<page.z+page.depth;++z)for(int x=page.x;x<page.x+page.width;++x){
                const TerritorialCatalog::Cell cell{x,z,face};
                if(!owns(x,z))continue;
                const auto bounds=territory.Bounds(cell);
                const auto seedCell=TerritorialCatalog::Seed(cell,0x47524153u);
                for(unsigned patch=0;patch<layout.Count();++patch){
                    const uint32_t id=base+GrassStart+layout.Ordinal(LocalCell(x,z),patch);
                    const bool low=!layout.meadow&&(unsigned(x&1)+2u*unsigned(z&1))==LowQuadrant(x,z);
                    const auto seed=layout.meadow?PlantSeed(x,z,seedCell+patch):seedCell;
                    const double px=(bounds.left+bounds.right)*.5+layout.Offset(patch%layout.Side());
                    const double pz=(bounds.front+bounds.back)*.5+layout.Offset(patch/layout.Side());
                    const double py=!face&&TerritorialCatalog::Valid(cell)?territory.Support(px,pz):stock.body.TangentHeight(px,pz);
                    const XMFLOAT3 pos{float(px),float(py),float(pz)};
                    if(!std::isfinite(pos.y)||(!FirstPlanetReception&&!EarthFreeRoam()&&habitat(pos,face,shore)==VisualHydrography::Lake))continue;
                    EarthCover crop=EarthCover::None;
                    float prairieHeight=.15f,dry=1.f;bool dryField=false;
                    if(EarthFreeRoam()){
                        const auto relative=PlantStock::Global(WorldPoint{px,py,pz}-stock.body.center,face);
                        const auto geo=ActiveEarthAtlas->At(relative);
                        const auto sweni=sweniPage?SweniFrame().local(relative):Sweni::P{};
                        const bool localMeadow=layout.meadow&&sweniPage&&std::hypot(sweni.x,sweni.z+35.)<260.;
                        if(!geo.Grass()&&!localMeadow)continue;
                        if(Lamar::population&&!localMeadow){
                            static const LamarValley valley;
                            const auto p=valley.Local(relative);
                            if(std::abs(p.x)<26000.&&p.z> -750.&&p.z<Lamar::width+700.){
                                dryField=true;
                                prairieHeight=float(Lamar::PrairieHeight(p.x,p.z,BotanicalVariation::Field(float(p.x),float(p.z),Grass::CellSize,91u)));
                            }
                        }
                        if(localMeadow){
                            // Let fringe roots reach dry ground even with a wet
                            // centre. The exact bank test follows ground projection.
                            dry=float(Sweni::dryWeight(sweni));dryField=dry>0.f;
                            const float growth=BotanicalVariation::Field(float(sweni.x),float(sweni.z),Grass::CellSize,91u);
                            prairieHeight=float(Sweni::grass(sweni,growth));
                        }else if(sweniPage&&Sweni::bank(sweni)> -2.)continue;
                        if(ReceptionHasCrops()){
                            if(!KenogamiSurvey::InArea(relative)||geo.bank> -5.f)continue;
                            if(KenoMode==KenoPass::Works){
                                if(KenogamiSurvey::Works().Clearance(relative,1.))continue;
                                if(!KenogamiSurvey::CropHeight(geo.land)&&!KenogamiSurvey::Meadow(geo))continue;
                            }else if(!KenogamiSurvey::CropHeight(geo.land))continue;
                            crop=geo.land;
                        }
                    }else if(FirstPlanetReception){
                        const auto world=stock.body.center+PlantStock::Global(WorldPoint{px,py,pz}-stock.body.center,face);
                        if(ReceptionGrid::RoadDistance(world,stock.body)<ReceptionGrid::RoadHalf+5.)continue;
                    }
                    // Keep the open glades tall and the understory below most shrub
                    // crowns. The transition changes only height, never stand density.
                    // This is a world-space habitat field, not a camera distance fade.
                    constexpr float clearingHeight=1.68f,understoryHeight=.65f;
                    const float forestWeight=FirstPlanetReception?0.f:std::clamp((densityAt({px,py,pz},face)-.15f)/.25f,0.f,1.f);
                    const float coverHeight=KenogamiSurvey::CropHeight(crop);
                    const float background=coverHeight>0.f?coverHeight:
                        crop!=EarthCover::None?std::lerp(.22f,.69f,random(seed,0x42414e4bu)):
                        FirstPlanetReception?.15f:std::lerp(clearingHeight,understoryHeight,
                        forestWeight*forestWeight*(3.f-2.f*forestWeight));
                    const float height=dryField?std::lerp(background,prairieHeight,dry):background;
                    if(!FirstPlanetReception&&!allows(pos,coverRadius[6],face))continue;
                    const float yaw=float(seed&3u)*XM_PIDIV2;
                    const auto offset=RelativeTo({px,py,pz},anchor);
                    const auto cover=uint32_t(dryField?EarthCover::FieldDry:crop);
                    const auto attr=layout.meadow?MeadowAttribute(height,cover,dryField?dry:0.f):GrassAttribute(height,low,cover);
                    plants.push_back({offset.x,offset.z,1.f,yaw,grassModel,id,0u,attr,offset.y});
                }
            }
        }
        const auto& body=territory.Body();
        const PlanetSurface surface{body,TerritorialCatalog::Side*.5};
        PlanetSurface::ContactFacet facet{};
        for(auto& plant:plants){
            auto offset=PlantStock::Global({plant.x,plant.y,plant.z},face);
            // Keep creation cells, ordinals and habitat unchanged. Seat roots
            // and grass on the same native triangles as physical contact.
            auto up=body.Up(page.origin+offset);
            if(FirstPlanetReception){
                WorldPoint normal=up;
                const bool meadow=Grass::ActiveLayout().meadow&&plant.species==ContinentalTreeModels+6u;
                if(const auto contact=surface.RadialContact(page.origin+offset,nullptr,nullptr,&normal,meadow?&facet:nullptr)){
                    offset=*contact-page.origin;
                    up=EarthFreeRoam()&&plant.species==ContinentalTreeModels+6u?normal:body.Up(*contact);
                }
            }
            plant.x=float(offset.x);plant.y=float(offset.y);plant.z=float(offset.z);
            plant.pitch=float(std::asin(std::clamp(up.z,-1.,1.)));
            plant.roll=float(std::atan2(-up.x,up.y));
        }
        if(sweniPage&&Grass::ActiveLayout().meadow){
            const auto& frame=SweniFrame();
            const auto layout=Grass::ActiveLayout();
            const Grass::Chart chart{stock,face};
            std::erase_if(plants,[&](const Instance& plant){
                if(plant.species!=ContinentalTreeModels+6u)return false;
                const auto center=page.origin+WorldPoint{plant.x,plant.y,plant.z};
                const auto relative=center-body.center;
                const auto q=frame.local(relative);
                // Reject distant supports using the analytic outer box of
                // bank=-2, expanded by the two projected footprint columns.
                const auto basis=Grass::Project(chart,center,InstanceOrientation(plant),plant.scale);
                const double span=(basis.x.Length()+basis.z.Length())*layout.HalfExtent();
                const double radius=Planet::Radius;
                const double reach=span*(radius+q.norm())/(Sweni::Frame::dot(frame.up,relative)-span);
                if(std::abs(q.x)>52.*(1.+2./16.)+reach||
                   std::abs(q.z)>3.8+.91+(16.+1.65)*(1.+2./16.)+reach)return false;
                Grass::Crushed excluded;
                for(unsigned tuft=0;tuft<layout.Tufts();++tuft){
                    const auto root=Grass::Root(tuft,layout);
                    if(Sweni::bank(frame.local(relative+basis.x*root.x+basis.z*root.z))> -2.)
                        excluded.set(tuft);
                }
                if(excluded.count()==layout.Tufts())return true;
                if(excluded.any())page.grassExcluded.emplace(plant.id-base,excluded);
                return false;
            });
        }
        if(!std::is_sorted(plants.begin(),plants.end(),[](const Instance& a,const Instance& b){return a.id<b.id;}))
            Fail("Continental biology identity order");
    };
    // Cache only the deterministic reception world; mutable player deltas,
    // physical instance handles and GPU allocations are deliberately absent.
    auto bake=FirstPlanetReception&&!Lamar::population&&!Sweni::visit?WorldPlantBake::Open(stock,territory,sites->clearances,
        radius,coverRadius,understory,atmosphere):nullptr;
    if(PlanetBakeOnly&&!bake)Fail("World bake directory unavailable");
    result.prepare=[recipe,bake](PlantPage& page,uint32_t base){
        if(bake)bake->Prepare(page,base,recipe);
        else recipe(page,base);
    };
    result.stock=stock;
    result.residentRadius=FirstPlanetReception?ReceptionResidentRadius:0.;
    std::vector<std::pair<PlantPage*,uint32_t>> requested;
    // Build the initial reception stock before the first GPU allocation.
    const auto initial=result.residentRadius>0.?stock.Request(viewer,result.residentRadius):stock.Contacts(viewer);
    for(const auto key:initial){
        auto& page=result.pages[key];
        page=result.stock.Page(key);
        requested.emplace_back(&page,result.handles.Admit(key));
    }
    result.workers=std::max(1u,jobs.WorkerCount());
    result.dispatch=[&jobs](uint32_t count,const PlantStream::Work& work){
        std::vector<std::exception_ptr> failures(count);
        auto run=[&](uint32_t first,uint32_t last){
            for(auto i=first;i<last;++i)try{work(i);}catch(...){failures[i]=std::current_exception();}
        };
        jobs.ParallelFor(count,1,[](void* context,uint32_t first,uint32_t last){
            (*static_cast<decltype(run)*>(context))(first,last);
        },&run);
        for(const auto& error:failures)if(error)std::rethrow_exception(error);
    };
    if(bake)bake->Begin(requested.size());
    result.dispatch(uint32_t(requested.size()),[&](uint32_t i){
        result.prepare(*requested[i].first,requested[i].second);
    });
    if(bake)bake->Finish();
    return result;
}
}
