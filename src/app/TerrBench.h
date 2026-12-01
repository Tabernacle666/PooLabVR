#pragma once
#include "BuildingCampus.h"
#include "OrganicForest.h"
#include "BotanicalVariation.h"
#include "Understory.h"
#include "ForestFloor.h"
#include "WeatherParticles.h"
#include <iterator>
#include <span>
namespace OASIS {
struct TerrBenchPhase {double start;bool campus,flora,fruit;const char* name;};
inline constexpr std::array<TerrBenchPhase,10> TerrBenchPhases{{
    {0.,false,false,false,"ground"}, {10.,true,false,false,"building"},
    {55.,false,false,false,"ground_after_building"}, {75.,false,false,true,"fruit"},
    {100.,false,false,false,"ground_after_fruit"}, {115.,false,true,false,"broadleaf"},
    {130.,false,false,false,"ground_after_flora"}, {140.,true,false,false,"building_return"},
    {155.,true,true,false,"combined"}, {165.,true,true,true,"combined_fruit"}
}};
inline constexpr std::array<TerrBenchPhase,1> ChokepointBenchPhases{{{0.,true,false,false,"architecture_continuous"}}};
inline constexpr unsigned TerrBenchExpectedMask=(1u<<TerrBenchPhases.size())-1u;
// TERR-06.B: same real admission/retirement, mirrored around coexistence.
inline constexpr std::array<TerrBenchPhase,9> CoolpritBenchPhases{{
    {0.,false,false,false,"ground"}, {20.,true,false,false,"building"},
    {40.,false,true,false,"broadleaf"}, {60.,false,false,true,"fruit"},
    {80.,true,true,true,"all"}, {100.,false,false,true,"fruit_return"},
    {120.,false,true,false,"broadleaf_return"}, {140.,true,false,false,"building_return"},
    {160.,false,false,false,"ground_return"}
}};
inline unsigned TerrBenchPhaseAt(double seconds,
        std::span<const TerrBenchPhase> phases=TerrBenchPhases)noexcept{
    unsigned i=0;
    while(i+1<phases.size()&&seconds>=phases[i+1].start)++i;
    return i;
}
class TerrBenchPlantProducer {
    bool fruit_{};
    // Existing fruit-bearing shrub species; no new botanical assets or patches.
    static constexpr std::array<unsigned,4> FruitSpecies{1u,3u,4u,30u};
    std::array<WorldObject,Understory::ModelCount> fruitSources_{};
    bool prepared_{};
    std::array<WorldObject,2> parts_{};
    uint32_t assembly_{Invalid};
    float radius_{};
    using Page=TerritorialCatalog::Page;
    std::vector<Page> pages_;
    std::array<int,4> bounds_{};
    bool haveBounds_{};
    uint64_t live_{};
public:
    explicit TerrBenchPlantProducer(bool fruit):fruit_(fruit){}
    void Prepare(SceneData& scene){
        if(fruit_){
            std::array<bool,Understory::ModelCount> used{};
            for(const unsigned species:FruitSpecies)
                for(unsigned variant=0;variant<Understory::Variants;++variant)
                    used[species*Understory::Variants+variant]=true;
            fruitSources_=BuildUnderstorySources(scene,used,true);
            for(size_t i=0;i<used.size();++i)if(used[i]){
                auto& source=fruitSources_[i];
                if(source.mesh>=scene.meshes.ranges.size()||source.material>=scene.materials.size()||
                   !std::isfinite(source.boundRadius)||source.boundRadius<=0.f)
                    Fail("TERR-05 fruit source unavailable");
                // AppendGeometry already registers the unchanged opaque, two-sided
                // fruit mesh in MG2. Keep exactly one source and one resident route.
                // Unlike a tree, this geometry is not a bark/alpha-card assembly.
                const auto registered=std::count_if(scene.mg2ForestParts.begin(),scene.mg2ForestParts.end(),
                    [&](const auto& part){return part.mesh==source.mesh&&part.material==source.material;});
                if(registered!=1||(source.flags&OASIS_INSTANCE_FOREST)==0u||
                   scene.materials[source.material].alphaMode!=0u)
                    Fail("TERR-05 fruit MG2 source contract");
                // Same physical 4x4-cell pages as MG2 broadleaf, instead of
                // thousands of single-cell native-domain tiles. Producer/cell
                // identity remains distinct; no second route or canopy pair.
                source.tileLayer=ExpansionCanopyTileLayer;
            }
            prepared_=true;
            return;
        }
        const auto sources=BuildOrganicTreeSources(scene,1u);
        const auto envelopes=BuildOrganicTreeEnvelopes(1u);
        constexpr unsigned broadleaf=2;
        if(sources.size()<=broadleaf||envelopes.size()<=broadleaf||
           sources[broadleaf].parts.size()!=2u||scene.canopy.assemblies.size()<=broadleaf)
            Fail("TERR-03 broadleaf source unavailable");
        assembly_=broadleaf;
        std::copy_n(sources[broadleaf].parts.begin(),2,parts_.begin());
        radius_=envelopes[broadleaf].radius;
        for(auto& part:parts_)part.tileLayer=ExpansionCanopyTileLayer;
        prepared_=true;
    }
    uint64_t Routes()const noexcept{return live_;}
    // Reuse precisely the resident plant recipe, not a synthetic audio forest.
    std::optional<XMFLOAT3> WeatherEmitter(const BuildingCampus& building,TerritorialCatalog::Cell c)const{
        if(!prepared_||!TerritorialCatalog::Valid(c)||
           !std::binary_search(pages_.begin(),pages_.end(),TerritorialCatalog::Owner(c)))return {};
        const auto& cat=building.Territory();
        if(fruit_){
            auto pos=cat.Position(c,0x46525549u);
            const auto seed=TerritorialCatalog::Seed(c,0x04u);
            const auto species=FruitSpecies[seed%FruitSpecies.size()];
            const auto variant=TerritorialCatalog::Seed(c,0x46564152u)%Understory::Variants;
            const float scale=BotanicalVariation::Plant(BotanicalVariation::Random(seed^0x5343414cu),.4f,2.2f);
            const float radius=fruitSources_[species*Understory::Variants+variant].boundRadius*scale;
            if(!building.AllowsTree(pos,radius))return {};
            pos.y+=std::clamp(radius*.45f,.25f,2.4f);
            return pos;
        }
        auto pos=cat.Position(c,0x54455252u);
        const auto seed=TerritorialCatalog::Seed(c,0x03u);
        const float scale=BotanicalVariation::Tree(BotanicalVariation::Random(seed));
        if(!building.AllowsTree(pos,radius_*scale))return {};
        pos.y+=std::clamp(radius_*scale*.65f,1.2f,7.f);
        return pos;
    }
    void Update(WorldRegistry& world,const BuildingCampus& building,XMFLOAT3 viewer,float reach,bool enabled){
        const auto& cat=building.Territory();
        std::vector<Page> wanted;
        if(enabled){
            if(!prepared_||!std::isfinite(reach)||reach<=0.f)Fail("TERR plant invalid demand");
            const auto d=cat.Domain();
            constexpr double step=TerritorialTileMeters*TerritorialCatalog::PageCells;
            const auto lo=[&](double x){return int(std::floor(x/step));};
            const auto hi=[&](double x){return int(std::ceil(x/step));};
            const std::array<int,4> bounds{lo(viewer.x-reach-d.left),lo(viewer.z-reach-d.front),
                                           hi(viewer.x+reach-d.left),hi(viewer.z+reach-d.front)};
            if(haveBounds_&&bounds==bounds_)return;
            bounds_=bounds;haveBounds_=true;
            wanted=cat.Intersecting({viewer.x-reach,viewer.z-reach,viewer.x+reach,viewer.z+reach});
        }else{
            haveBounds_=false;
            if(pages_.empty())return;
        }
        std::sort(wanted.begin(),wanted.end());
        std::vector<Page> admit,evict;
        std::set_difference(wanted.begin(),wanted.end(),pages_.begin(),pages_.end(),std::back_inserter(admit));
        std::set_difference(pages_.begin(),pages_.end(),wanted.begin(),wanted.end(),std::back_inserter(evict));
        const auto start=GetTickCount64();
        const auto delta=cat.Publish(world,fruit_?TerritorialProducer::Fruit:TerritorialProducer::Tree,admit,evict,[&](TerritorialCatalog::Cell c){
            TerritorialCatalog::Recipe recipe{};
            if(fruit_){
                const auto pos=cat.Position(c,0x46525549u);
                const auto seed=TerritorialCatalog::Seed(c,0x04u);
                const auto species=FruitSpecies[seed%FruitSpecies.size()];
                const auto variant=TerritorialCatalog::Seed(c,0x46564152u)%Understory::Variants;
                auto part=fruitSources_[species*Understory::Variants+variant];
                const float scale=BotanicalVariation::Plant(BotanicalVariation::Random(seed^0x5343414cu),.4f,2.2f);
                if(!building.AllowsTree(pos,part.boundRadius*scale))return recipe;
                const float halfYaw=XM_PI*BotanicalVariation::Random(seed^0x816u);
                part.current=part.previous=Pose{pos,{0.f,std::sin(halfYaw),0.f,std::cos(halfYaw)}};
                part.scale={scale,scale,scale};
                recipe.count=1;recipe.routes[0]=part;
                return recipe;
            }
            const auto pos=cat.Position(c,0x54455252u);
            const auto seed=TerritorialCatalog::Seed(c,0x03u);
            const float scale=BotanicalVariation::Tree(BotanicalVariation::Random(seed));
            if(!building.AllowsTree(pos,radius_*scale))return recipe;
            const float halfYaw=XM_PI*BotanicalVariation::Random(seed^0x816u);
            const Pose pose{pos,{0.f,std::sin(halfYaw),0.f,std::cos(halfYaw)}};
            recipe.count=2;recipe.assembly=assembly_;
            for(unsigned i=0;i<2;++i){
                auto part=parts_[i];part.current=part.previous=pose;part.scale={scale,scale,scale};
                recipe.routes[i]=part;
            }
            return recipe;
        });
        if(delta.retired>live_)Fail("TERR plant retirement accounting");
        live_=live_-delta.retired+delta.admitted;
        pages_=std::move(wanted);
        if(!enabled&&live_)Fail("TERR plant not fully retired");
        char line[384];
        std::snprintf(line,sizeof(line),"%s enabled=%u demand_m=%.1f pages=%zu admitted=%zu retired=%zu routes=%llu publish_ms=%llu\r\n",
            fruit_?"terr04_publish":"terr03_publish",unsigned(enabled),double(reach),pages_.size(),delta.admitted,delta.retired,
            static_cast<unsigned long long>(live_),static_cast<unsigned long long>(GetTickCount64()-start));
        DiagnosticLine(line);
    }
};
class TerrBenchFlora {
    TerrBenchPlantProducer broadleaf_{false},fruit_{true};
    std::optional<WorldObject> swarmSource_;
    std::array<WorldObject,3> weatherSources_{};
    bool weatherReady_{};
    RenderContributions base_{};
    const AtmosphereSettings* atmosphere_{};
public:
    // Same residence distance as the tested vehicle laboratory.
    static constexpr float FreeplayReach=112.f;
    void Prepare(SceneData& scene,bool beta=false){
        broadleaf_.Prepare(scene);fruit_.Prepare(scene);
        if(beta){
            swarmSource_=ForestFloor::BuildInsectSource(scene);
            for(unsigned i=0;i<weatherSources_.size();++i)weatherSources_[i]=BuildWeatherSource(scene,i);
            weatherReady_=true;
        }
    }
    // One player-local particle source through the existing dynamic snapshot.
    // No territorial colonies, resident-tile updates, BLAS or shadow work.
    RenderContributions BindFreeplay(RenderContributions base,const AtmosphereSettings& atmosphere){
        base_=base;atmosphere_=&atmosphere;
        auto result=base;
        result.context=this;
        result.appendContext=[](void* context,RenderScene& scene,const FrameInput& input,double time){
            const auto& c=*static_cast<TerrBenchFlora*>(context);
            if(c.base_.appendContext)c.base_.appendContext(c.base_.context,scene,input,time);
            if(c.weatherReady_&&c.atmosphere_&&input.forestExterior){
                const auto& a=*c.atmosphere_;
                for(unsigned kind=0;kind<3;++kind){
                    if(kind==0&&a.weatherRain<=0.f)continue;
                    if(kind==1&&a.weatherSnow<=0.f)continue;
                    const auto& source=c.weatherSources_[kind];
                    RenderObject object{};
                    object.current=object.previous=Pose{input.head.p};
                    object.scale=source.scale;object.mesh=source.mesh;object.material=source.material;
                    object.id=0x53000001u+kind;
                    object.flags=(source.flags&~uint32_t(BuildingObject))|DynamicObject|SolarWorldVisual;
                    scene.objects.push_back(object);
                }
                scene.count=uint32_t(scene.objects.size());
            }
            if(!c.swarmSource_||!c.atmosphere_||c.atmosphere_->forestInsects<=0.f||!input.forestExterior)return;
            // BETA flies are diurnal. Same astronomical horizon as the renderer.
            const auto sun=OasisSunPosition(std::max(0.,input.solarTime));
            if(c.atmosphere_->betaDayNight&&sun.y<=c.atmosphere_->center.y)return;
            const float aboveGround=input.head.p.y-input.forestGroundY;
            if(aboveGround<0.f||aboveGround>4.f)return;
            const auto& source=*c.swarmSource_;
            RenderObject swarm{};
            // World-up swarm, independent of gaze and head rotation.
            swarm.current=swarm.previous=Pose{{input.head.p.x,input.head.p.y-1.15f,input.head.p.z}};
            swarm.scale=source.scale;
            swarm.mesh=source.mesh;swarm.material=source.material;
            swarm.id=0x53000000u;
            swarm.flags=(source.flags&~uint32_t(BuildingObject))|DynamicObject|SolarWorldVisual;
            scene.objects.push_back(swarm);
            scene.count=uint32_t(scene.objects.size());
        };
        if(base.lightContext)result.lightContext=[](void* context,SceneLight& light,double time){
            const auto& c=*static_cast<TerrBenchFlora*>(context);
            c.base_.lightContext(c.base_.context,light,time);
        };
        if(base.residentTiles)result.residentTiles=[](void* context){
            const auto& c=*static_cast<TerrBenchFlora*>(context);
            return c.base_.residentTiles(c.base_.context);
        };
        return result;
    }
    // One candidate per world-fixed compass sector; bounded local query (not every frame).
    std::array<std::optional<XMFLOAT3>,8> WeatherEmitters(const BuildingCampus& building,XMFLOAT3 viewer,float radius)const{
        std::array<std::optional<XMFLOAT3>,8> result{};
        std::array<float,8> score{};score.fill(1.e20f);
        const auto cell=building.Territory().Locate(viewer.x,viewer.z);
        if(!cell)return result;
        const int reach=int(std::ceil(std::clamp(radius,3.f,112.f)/float(TerritorialTileMeters)))+1;
        for(int z=-reach;z<=reach;++z)for(int x=-reach;x<=reach;++x){
            const TerritorialCatalog::Cell candidate{cell->x+x,cell->z+z};
            if(!TerritorialCatalog::Valid(candidate))continue;
            const auto consider=[&](std::optional<XMFLOAT3> source){
                if(!source)return;
                const auto d=Sub(*source,viewer);const float dist=Length(d);
                if(dist>=radius||dist<.05f)return;
                const float phase=std::atan2(d.z,d.x)+XM_PI;
                const unsigned sector=unsigned(std::floor(phase*(8.f/XM_2PI)+.5f))%8u;
                const float preferred=(sector&1u)?std::min(7.f,radius*.35f):std::min(28.f,radius*.65f);
                const float s=std::abs(dist-preferred);
                if(s<score[sector]){score[sector]=s;result[sector]=source;}
            };
            consider(broadleaf_.WeatherEmitter(building,candidate));
            consider(fruit_.WeatherEmitter(building,candidate));
        }
        return result;
    }
    uint64_t BroadleafRoutes()const noexcept{return broadleaf_.Routes();}
    uint64_t FruitRoutes()const noexcept{return fruit_.Routes();}
    uint64_t Routes()const noexcept{return BroadleafRoutes()+FruitRoutes();}
    void Update(WorldRegistry& world,const BuildingCampus& building,XMFLOAT3 viewer,float reach,bool broadleaf,bool fruit){
        broadleaf_.Update(world,building,viewer,reach,broadleaf);
        fruit_.Update(world,building,viewer,reach,fruit);
    }
    void UpdateFreeplay(WorldRegistry& world,const BuildingCampus& building,XMFLOAT3 viewer){
        Update(world,building,viewer,FreeplayReach,true,true);
    }
};
}
