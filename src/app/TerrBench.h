#pragma once
#include "BuildingCampus.h"
#include "OrganicForest.h"
#include "BotanicalVariation.h"
#include "Understory.h"
#include "ForestFloor.h"
#include "WeatherParticles.h"
#include "Fireflies.h"
#include <iterator>
#include <span>
#include <map>
#include <set>
#include "TerrFernCover.h"
#include "ForestPopulation.h"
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
    struct TreeModel {std::array<WorldObject,2> parts{};float radius{};std::array<float,64> lowRadius{};std::vector<XMFLOAT3> barkContact;};
    std::vector<TreeModel> trees_;
    const Forest::Population* continental_{};
    uint32_t continentalFruitBase_{Invalid};
    std::span<const Forest::Instance> ContinentalPlants(TerritorialCatalog::Cell c)const{
        if(!continental_)return {};
        return Forest::ContinentalCellInstances(*continental_,c,fruit_);
    }
    unsigned ContinentalSpecies(const Forest::Instance& tree)const{
        if(tree.species>=trees_.size())Fail("Continental contact model mismatch");
        return tree.species;
    }
    float firShare_{},spruceShare_{};
    float minimum_{},maximum_{},density_{1.f};
    bool distributionDirty_{};
    float ScaleFor(uint32_t seed)const{
        if(fruit_)return BotanicalVariation::Plant(BotanicalVariation::Random(seed^0x5343414cu),minimum_,maximum_);
        const float t=BotanicalVariation::Tree(BotanicalVariation::Random(seed));
        if(minimum_==.35f&&maximum_==4.f)return t;
        return t<=1.f?std::lerp(minimum_,1.f,(t-.35f)/.65f):std::lerp(1.f,maximum_,(t-1.f)/3.f);
    }
    bool Includes(uint32_t seed)const{return density_>=1.f||(density_>0.f&&BotanicalVariation::Random(seed^0x44454e53u)<density_);}
    struct Specimen {XMFLOAT3 pos{};uint32_t seed{},species{};float scale{};};
    unsigned SpeciesFor(uint32_t seed)const{
        const float r=BotanicalVariation::Random(seed^0x53504543u);
        return firShare_>=1.f||r<firShare_?0u:firShare_+spruceShare_>=1.f||r<firShare_+spruceShare_?1u:2u;
    }
    std::optional<Specimen> TreeAt(const BuildingCampus& building,TerritorialCatalog::Cell c,unsigned ordinal)const{
        if(ordinal>1u)return {};
        const auto& cat=building.Territory();
        const uint32_t seed=TerritorialCatalog::Seed(c,ordinal?0x23u:0x03u);
        if(ordinal){
            if(density_<=1.f||(density_<2.f&&BotanicalVariation::Random(seed^0x44454e53u)>=density_-1.f))return {};
        }else if(!Includes(seed))return {};
        const auto pos=cat.Position(c,ordinal?0x54455253u:0x54455252u);
        const unsigned species=SpeciesFor(seed);
        const float scale=ScaleFor(seed);
        if(!building.AllowsTree(pos,trees_[species].radius*scale))return {};
        if(ordinal){
            const auto first=TreeAt(building,c,0u);
            if(!first)return {};
            const float separation=trees_[first->species].lowRadius[0]*first->scale+trees_[species].lowRadius[0]*scale;
            if(std::hypot(pos.x-first->pos.x,pos.z-first->pos.z)<separation)return {};
        }
        return Specimen{pos,seed,species,scale};
    }
    using Page=TerritorialCatalog::Page;
    std::vector<Page> pages_;
    std::array<int,4> bounds_{};
    bool haveBounds_{};
    std::vector<Page> pendingAdmit_,pendingEvict_,pendingRefresh_;
    uint64_t live_{};
    // Sparse, deterministic points on authored surfaces, never collision meshes.
    std::array<std::vector<XMFLOAT3>,Understory::ModelCount> fruitContact_{};
    static std::vector<XMFLOAT3> ContactSamples(const SceneData& scene,const WorldObject& source,bool canopy=false){
        const auto& range=scene.meshes.ranges.at(source.mesh);
        const unsigned heightBands=canopy?32u:16u;
        std::array<uint32_t,256> selected{},rank{};
        selected.fill(Invalid);rank.fill(Invalid);
        for(uint32_t i=range.firstVertex;i<range.firstVertex+range.vertexCount;++i){
            const auto p=scene.meshes.vertices[i].position;
            if(p.y<.03f||p.y>=.5f*heightBands)continue;
            const unsigned h=unsigned(p.y*2.f);
            const unsigned a=std::min(7u,unsigned((std::atan2(p.z,p.x)+XM_PI)*(8.f/XM_2PI)));
            const unsigned bin=h*8u+a;
            const uint32_t key=Fireflies::Hash(i-range.firstVertex);
            if(key<rank[bin]){rank[bin]=key;selected[bin]=i;}
        }
        std::vector<XMFLOAT3> result;
        for(const auto i:selected)if(i!=Invalid)result.push_back(scene.meshes.vertices[i].position);
        return result;
    }
public:
    explicit TerrBenchPlantProducer(bool fruit):fruit_(fruit),minimum_(fruit?.4f:.35f),maximum_(fruit?2.2f:4.f){}
    void SetDistribution(float lo,float hi,float density=1.f,float fir=0.f,float spruce=0.f){
        if(lo==minimum_&&hi==maximum_&&density==density_&&fir==firShare_&&spruce==spruceShare_)return;
        minimum_=lo;maximum_=hi;density_=density;firShare_=fir;spruceShare_=spruce;distributionDirty_=true;
    }
    void Prepare(SceneData& scene,bool contactSamples=false,bool includeBushy=false){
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
                if(contactSamples)fruitContact_[i]=ContactSamples(scene,source);
            }
            prepared_=true;
            return;
        }
        const auto sources=BuildOrganicTreeSources(scene,1u,contactSamples,includeBushy);
        const auto envelopes=BuildOrganicTreeEnvelopes(1u,contactSamples,includeBushy);
        trees_.resize(sources.size());
        for(unsigned species=0;species<trees_.size();++species){
            if(sources.size()<=species||envelopes.size()<=species||
               sources[species].parts.size()!=2u||scene.canopy.assemblies.size()<=species)
                Fail("TERR-03 tree source unavailable");
            auto& model=trees_[species];
            std::copy_n(sources[species].parts.begin(),2,model.parts.begin());
            model.radius=envelopes[species].radius;
            for(auto& part:model.parts)part.tileLayer=ExpansionCanopyTileLayer;
            if(contactSamples){
                model.barkContact=ContactSamples(scene,model.parts[0],true);
                // Keep bounded samples from the actual leaf mesh too; no new geometry.
                const auto leaves=ContactSamples(scene,model.parts[1],true);
                model.barkContact.insert(model.barkContact.end(),leaves.begin(),leaves.end());
                for(const auto& part:model.parts){
                    const auto& range=scene.meshes.ranges.at(part.mesh);
                    for(uint32_t i=range.firstIndex;i+2<range.firstIndex+range.indexCount;i+=3){
                        const auto a=scene.meshes.vertices.at(scene.meshes.indices.at(i)).position;
                        const auto b=scene.meshes.vertices.at(scene.meshes.indices.at(i+1)).position;
                        const auto c=scene.meshes.vertices.at(scene.meshes.indices.at(i+2)).position;
                        const auto bin=std::clamp(int(std::floor(4.f*std::min({a.y,b.y,c.y}))),0,63);
                        const auto reach=std::max({std::hypot(a.x,a.z),std::hypot(b.x,b.z),std::hypot(c.x,c.z)});
                        model.lowRadius[bin]=std::max(model.lowRadius[bin],reach);
                    }
                }
                for(size_t i=1;i<model.lowRadius.size();++i)model.lowRadius[i]=std::max(model.lowRadius[i],model.lowRadius[i-1]);
            }
        }
        prepared_=true;
    }
    void PrepareContinentalFruit(const SceneData& scene,const std::array<WorldObject,6>& sources){
        continentalFruitBase_=uint32_t(scene.canopy.assemblies.size())+3u;
        for(unsigned i=0;i<3u;++i){
            fruitSources_[i]=sources[i+3u];
            fruitContact_[i]=ContactSamples(scene,fruitSources_[i]);
        }
        prepared_=true;
    }
    void BindContinental(const Forest::Population& population){
        continental_=&population;
    }
    uint64_t Routes()const noexcept{return live_;}
    bool SpawnClear(const BuildingCampus& building,XMFLOAT3 site,float clearance,float height)const{
        const auto& cat=building.Territory();
        const auto cell=cat.LocatePlant(site,continental_!=nullptr);
        if(!prepared_||!cell)return false;
        float maxRadius=0.f;
        if(!fruit_)for(const auto& tree:trees_)maxRadius=std::max(maxRadius,tree.radius*(continental_?1.15f:maximum_));
        if(fruit_)for(const auto& model:fruitSources_)maxRadius=std::max(maxRadius,model.boundRadius*(continental_?1.3334f:maximum_));
        const int reach=int(std::ceil((maxRadius+clearance)/float(TerritorialTileMeters)))+1;
        for(int z=-reach;z<=reach;++z)for(int x=-reach;x<=reach;++x){
            const TerritorialCatalog::Cell c{cell->x+x,cell->z+z,cell->face};
            if(!continental_&&!TerritorialCatalog::Valid(c))continue;
            if(fruit_){
                if(continental_){
                    for(const auto& plant:ContinentalPlants(c)){
                        if(!Forest::ContinentalFruitVisible(plant,density_))continue;
                        const auto type=plant.species-continentalFruitBase_;
                        if(type>=3u)Fail("Continental fruit contact model");
                        const float full=fruitSources_[type].boundRadius*plant.scale;
                        const auto point=continental_->Position(plant);
                        if(std::hypot(point.x-site.x,point.z-site.z)<clearance+full)return false;
                    }
                    continue;
                }
                const auto pos=cat.Position(c,0x46525549u);
                const auto seed=TerritorialCatalog::Seed(c,0x04u);
                if(!Includes(seed))continue;
                const auto species=FruitSpecies[seed%FruitSpecies.size()];
                const auto variant=TerritorialCatalog::Seed(c,0x46564152u)%Understory::Variants;
                const float full=fruitSources_[species*Understory::Variants+variant].boundRadius*ScaleFor(seed);
                if(building.AllowsTree(pos,full)&&std::hypot(pos.x-site.x,pos.z-site.z)<clearance+full)return false;
            }else if(continental_){
                for(const auto& tree:ContinentalPlants(c)){
                    if(tree.scale<=0.f)continue;
                    const auto& model=trees_[ContinentalSpecies(tree)];
                    const int bin=int(std::ceil(4.f*height/tree.scale));
                    const float lower=bin>=int(model.lowRadius.size())?model.radius*tree.scale:
                        (model.lowRadius[std::max(0,bin)]+.15f)*tree.scale;
                    const auto point=continental_->Position(tree);
                    if(std::hypot(point.x-site.x,point.z-site.z)<clearance+lower)return false;
                }
            }else for(unsigned ordinal=0;ordinal<(density_>1.f?2u:1u);++ordinal){
                const auto tree=TreeAt(building,c,ordinal);
                if(!tree)continue;
                const auto& model=trees_[tree->species];
                const float full=model.radius*tree->scale;
                const int bin=int(std::ceil(4.f*height/tree->scale));
                const float lower=bin>=int(model.lowRadius.size())?full:(model.lowRadius[std::max(0,bin)]+.15f)*tree->scale;
                if(std::hypot(tree->pos.x-site.x,tree->pos.z-site.z)<clearance+lower)return false;
            }
        }
        return true;
    }
    // The same seed, scale, pose and stable ID as the published instance.
    template<class Visit> void VisitFireflyContacts(const WorldRegistry& world,const BuildingCampus& building,
                                                    TerritorialCatalog::Cell c,Visit&& visit)const{
        if(!prepared_||(!continental_&&!TerritorialCatalog::Valid(c)))return;
        if(fruit_&&continental_){
            for(const auto& plant:ContinentalPlants(c)){
                if(!Forest::ContinentalFruitVisible(plant,density_))continue;
                const auto type=plant.species-continentalFruitBase_;
                if(type>=3u)Fail("Continental fruit contact model");
                const Pose pose=Forest::ContinentalPose(*continental_,plant);
                for(const auto point:fruitContact_[type])visit(Transform(Scale(point,plant.scale),pose));
            }
            return;
        }
        if(!fruit_&&continental_){
            for(const auto& tree:ContinentalPlants(c)){
                if(tree.scale<=0.f)continue;
                const Pose pose=Forest::ContinentalPose(*continental_,tree);
                for(const auto point:trees_[ContinentalSpecies(tree)].barkContact)
                    visit(Transform(Scale(point,tree.scale),pose));
            }
            return;
        }
        if(!std::binary_search(pages_.begin(),pages_.end(),TerritorialCatalog::Owner(c)))return;
        const auto& cat=building.Territory();
        auto emit=[&](XMFLOAT3 pos,uint32_t seed,float scale,const std::vector<XMFLOAT3>& points){
            const float halfYaw=XM_PI*BotanicalVariation::Random(seed^0x816u);
            const Pose pose{pos,{0.f,std::sin(halfYaw),0.f,std::cos(halfYaw)}};
            for(const auto point:points)visit(Transform(Scale(point,scale),pose));
        };
        if(fruit_){
            if(world.RenderId(TerritorialCatalog::Identity(TerritorialProducer::Fruit,c))==Invalid)return;
            const auto seed=TerritorialCatalog::Seed(c,0x04u);
            const auto species=FruitSpecies[seed%FruitSpecies.size()];
            const auto variant=TerritorialCatalog::Seed(c,0x46564152u)%Understory::Variants;
            emit(cat.Position(c,0x46525549u),seed,ScaleFor(seed),fruitContact_[species*Understory::Variants+variant]);
        }else for(unsigned ordinal=0;ordinal<(density_>1.f?2u:1u);++ordinal){
            if(world.RenderId(TerritorialCatalog::Identity(TerritorialProducer::Tree,c,2u*ordinal))==Invalid)continue;
            if(const auto tree=TreeAt(building,c,ordinal))emit(tree->pos,tree->seed,tree->scale,trees_[tree->species].barkContact);
        }
    }
    // Reuse precisely the resident plant recipe, not a synthetic audio forest.
    std::optional<XMFLOAT3> WeatherEmitter(const BuildingCampus& building,TerritorialCatalog::Cell c,unsigned ordinal=0u)const{
        if(!prepared_||(!continental_&&!TerritorialCatalog::Valid(c)))return {};
        if(continental_){
            const auto plants=ContinentalPlants(c);
            if(ordinal>=plants.size())return {};
            const auto* plant=&plants[ordinal];
            if(plant->scale<=0.f)return {};
            const auto point=continental_->Position(*plant);
            XMFLOAT3 pos{float(point.x),float(point.y),float(point.z)};
            if(fruit_){
                if(!Forest::ContinentalFruitVisible(*plant,density_))return {};
                const auto type=plant->species-continentalFruitBase_;
                if(type>=3u)return {};
                pos.y+=std::clamp(fruitSources_[type].boundRadius*plant->scale*.45f,.25f,2.4f);
            }else pos.y+=std::clamp(trees_[ContinentalSpecies(*plant)].radius*plant->scale*.65f,1.2f,7.f);
            return pos;
        }
        if(!std::binary_search(pages_.begin(),pages_.end(),TerritorialCatalog::Owner(c)))return {};
        const auto& cat=building.Territory();
        if(fruit_){
            auto pos=cat.Position(c,0x46525549u);
            const auto seed=TerritorialCatalog::Seed(c,0x04u);
            if(!Includes(seed))return {};
            const auto species=FruitSpecies[seed%FruitSpecies.size()];
            const auto variant=TerritorialCatalog::Seed(c,0x46564152u)%Understory::Variants;
            const float scale=ScaleFor(seed);
            const float radius=fruitSources_[species*Understory::Variants+variant].boundRadius*scale;
            if(!building.AllowsTree(pos,radius))return {};
            pos.y+=std::clamp(radius*.45f,.25f,2.4f);
            return pos;
        }
        const auto tree=TreeAt(building,c,ordinal);
        if(!tree)return {};
        auto pos=tree->pos;
        pos.y+=std::clamp(trees_[tree->species].radius*tree->scale*.65f,1.2f,7.f);
        return pos;
    }
    bool RefreshPending()const noexcept{return distributionDirty_||!pendingRefresh_.empty();}
    bool SpatialPending()const noexcept{return !pendingAdmit_.empty()||!pendingEvict_.empty();}
    void Update(WorldRegistry& world,const BuildingCampus& building,XMFLOAT3 viewer,float reach,bool enabled,bool incremental=false){
        // Initial normal ground view retains the legacy synchronous preload.
        incremental=incremental&&(haveBounds_||reach>300.f);
        const auto& cat=building.Territory();
        bool refresh=enabled&&distributionDirty_;
        distributionDirty_=false;
        std::vector<Page> wanted;
        if(enabled){
            if(!prepared_||!std::isfinite(reach)||reach<=0.f)Fail("TERR plant invalid demand");
            const auto d=cat.Domain();
            constexpr double step=TerritorialTileMeters*TerritorialCatalog::PageCells;
            const auto lo=[&](double x){return int(std::floor(x/step));};
            const auto hi=[&](double x){return int(std::ceil(x/step));};
            const int maxPage=TerritorialCatalog::PagesPerSide;
            const auto clampPage=[&](int i){return std::clamp(i,0,maxPage);};
            const std::array<int,4> bounds{clampPage(lo(viewer.x-reach-d.left)),clampPage(lo(viewer.z-reach-d.front)),
                                           clampPage(hi(viewer.x+reach-d.left)),clampPage(hi(viewer.z+reach-d.front))};
            if(!incremental&&haveBounds_&&bounds==bounds_&&!refresh)return;
            if(!incremental||!haveBounds_||bounds!=bounds_){
                wanted=cat.Intersecting({viewer.x-reach,viewer.z-reach,viewer.x+reach,viewer.z+reach});
                if(incremental){
                    std::sort(wanted.begin(),wanted.end());
                    pendingAdmit_.clear();pendingEvict_.clear();
                    std::set_difference(wanted.begin(),wanted.end(),pages_.begin(),pages_.end(),std::back_inserter(pendingAdmit_));
                    std::set_difference(pages_.begin(),pages_.end(),wanted.begin(),wanted.end(),std::back_inserter(pendingEvict_));
                    const auto dist=[&](Page page){const auto b=cat.Bounds(page);return std::max(std::abs((b.left+b.right)*.5-viewer.x),std::abs((b.front+b.back)*.5-viewer.z));};
                    std::sort(pendingAdmit_.begin(),pendingAdmit_.end(),[&](Page a,Page b){return dist(a)>dist(b);});
                    std::sort(pendingEvict_.begin(),pendingEvict_.end(),[&](Page a,Page b){return dist(a)<dist(b);});
                }
            }
            bounds_=bounds;haveBounds_=true;
        }else{
            haveBounds_=false;
            if(pages_.empty())return;
        }
        std::sort(wanted.begin(),wanted.end());
        std::vector<Page> admit,evict;
        if(incremental&&enabled){
            // No geometry build or full-continent publication on altitude change.
            // Resident page identities survive; pending pages are re-planned only
            // when the clamped page bounds change.
            if(refresh)pendingRefresh_=pages_;
            refresh=false;
            constexpr unsigned Budget=2;
            if(!pendingAdmit_.empty()){admit.push_back(pendingAdmit_.back());pendingAdmit_.pop_back();}
            if(!pendingEvict_.empty()){evict.push_back(pendingEvict_.back());pendingEvict_.pop_back();}
            while(!pendingAdmit_.empty()&&admit.size()+evict.size()<Budget){admit.push_back(pendingAdmit_.back());pendingAdmit_.pop_back();}
            while(!pendingEvict_.empty()&&admit.size()+evict.size()<Budget){evict.push_back(pendingEvict_.back());pendingEvict_.pop_back();}
            if(admit.empty()&&evict.empty()){
                unsigned visited=0;
                while(!pendingRefresh_.empty()&&visited++<Budget){
                    const auto page=pendingRefresh_.back();pendingRefresh_.pop_back();
                    if(std::binary_search(pages_.begin(),pages_.end(),page))admit.push_back(page);
                }
                refresh=!admit.empty();
            }
            if(admit.empty()&&evict.empty())return;
        }else{
            pendingAdmit_.clear();pendingEvict_.clear();pendingRefresh_.clear();
            if(refresh)admit=wanted;
            else std::set_difference(wanted.begin(),wanted.end(),pages_.begin(),pages_.end(),std::back_inserter(admit));
            std::set_difference(pages_.begin(),pages_.end(),wanted.begin(),wanted.end(),std::back_inserter(evict));
        }
        const auto start=GetTickCount64();
        const auto delta=cat.Publish(world,fruit_?TerritorialProducer::Fruit:TerritorialProducer::Tree,admit,evict,[&](TerritorialCatalog::Cell c){
            TerritorialCatalog::Recipe recipe{};
            if(fruit_){
                const auto pos=cat.Position(c,0x46525549u);
                const auto seed=TerritorialCatalog::Seed(c,0x04u);
                if(!Includes(seed))return recipe;
                const auto species=FruitSpecies[seed%FruitSpecies.size()];
                const auto variant=TerritorialCatalog::Seed(c,0x46564152u)%Understory::Variants;
                auto part=fruitSources_[species*Understory::Variants+variant];
                const float scale=ScaleFor(seed);
                if(!building.AllowsTree(pos,part.boundRadius*scale))return recipe;
                const float halfYaw=XM_PI*BotanicalVariation::Random(seed^0x816u);
                part.current=part.previous=Pose{pos,{0.f,std::sin(halfYaw),0.f,std::cos(halfYaw)}};
                part.scale={scale,scale,scale};
                recipe.count=1;recipe.routes[0]=part;
                return recipe;
            }
            for(unsigned ordinal=0;ordinal<(density_>1.f?2u:1u);++ordinal){
                const auto tree=TreeAt(building,c,ordinal);
                if(!tree)break;
                const float halfYaw=XM_PI*BotanicalVariation::Random(tree->seed^0x816u);
                const Pose pose{tree->pos,{0.f,std::sin(halfYaw),0.f,std::cos(halfYaw)}};
                if(ordinal)recipe.secondAssembly=tree->species;else recipe.assembly=tree->species;
                for(auto part:trees_[tree->species].parts){
                    part.current=part.previous=pose;part.scale={tree->scale,tree->scale,tree->scale};
                    recipe.routes[recipe.count++]=part;
                }
            }
            return recipe;
        },refresh);
        if(delta.retired>live_)Fail("TERR plant retirement accounting");
        live_=live_-delta.retired+delta.admitted;
        if(incremental&&enabled){
            if(!refresh){
                for(const auto page:evict){
                    const auto at=std::lower_bound(pages_.begin(),pages_.end(),page);
                    if(at!=pages_.end()&&*at==page)pages_.erase(at);
                }
                for(const auto page:admit){
                    const auto at=std::lower_bound(pages_.begin(),pages_.end(),page);
                    if(at==pages_.end()||!(*at==page))pages_.insert(at,page);
                }
            }
        }else pages_=std::move(wanted);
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
    TerrFernCover ferns_;
    std::optional<WorldObject> swarmSource_;
    std::array<WorldObject,5> weatherSources_{};
    bool weatherReady_{},continentalReception_{};
    RenderContributions base_{};
    const AtmosphereSettings* atmosphere_{};
    struct FloraRecipe {
        float treeReach{112.f},fruitReach{112.f},treeMin{.35f},treeMax{4.f},fruitMin{.4f},fruitMax{2.2f},treeDensity{1.f},fir{},spruce{},fruitDensity{1.f};
        bool operator==(const FloraRecipe&)const=default;
        static FloraRecipe Read(const AtmosphereSettings& a){return {a.treeReach,a.fruitReach,a.treeMin,a.treeMax,a.fruitMin,a.fruitMax,std::clamp(std::round(a.treeDensity),1.f,5.f),a.firShare,a.spruceShare,a.fruitDensity};}
    };
    FloraRecipe applied_{},requested_{};
    uint64_t changedAt_{},floraRevision_{};
    float altitudeReach_{};
    uint64_t altitudeShrinkAt_{};
    bool recipePublishing_{};
    bool markPending_{},appliedMark_{};
    unsigned floraStatus_{};
    void ApplyRecipe(const FloraRecipe& a){
        // C1 native path only; C2 consumes the 1..5 population contract, not this CPU publisher.
        if(!continentalReception_)broadleaf_.SetDistribution(a.treeMin,a.treeMax,1.f,a.fir,a.spruce);
        fruit_.SetDistribution(a.fruitMin,a.fruitMax,a.fruitDensity);
    }
    struct FlyTrack {
        bool initialized{},contact{};
        XMFLOAT3 position{},target{},surface{},grazing{},velocity{};
        double retargetAt{-1.};
        uint32_t generation{};
    };
    std::array<FlyTrack,Fireflies::Count> flyTracks_{};
    double flyTime_{-1.},flyContactTime_{-1.};
    std::optional<TerritorialCatalog::Cell> flyCell_;
    XMFLOAT3 flyPreviousHead_{},flyViewerVelocity_{};
    std::vector<XMFLOAT3> flyContacts_;
public:
    // Same residence distance as the tested vehicle laboratory.
    static constexpr float FreeplayReach=112.f;
    void ConfigureFreeplay(const AtmosphereSettings& a){
        requested_=applied_=FloraRecipe::Read(a);ApplyRecipe(applied_);
    }
    unsigned FloraStatus()const noexcept{return floraStatus_;}
    bool ConsumeAppliedMark()noexcept{const bool mark=appliedMark_;appliedMark_=false;return mark;}
    bool VehicleSpawnClear(const BuildingCampus& building,XMFLOAT3 p,float radius,float height)const{
        return broadleaf_.SpawnClear(building,p,radius,height)&&fruit_.SpawnClear(building,p,radius,height);
    }
    void Prepare(SceneData& scene,bool beta=false,bool mg2Review=false,bool continentalReception=false){
        continentalReception_=continentalReception;
        broadleaf_.Prepare(scene,beta,continentalReception);
        if(mg2Review)return;
        if(!continentalReception_)fruit_.Prepare(scene,beta);
        if(beta){
            if(!continentalReception_)ferns_.Prepare(scene);
            if(!FirstPlanetReception)swarmSource_=ForestFloor::BuildInsectSource(scene);
            // Weather is a player-local contribution, not a forest publisher.
            for(unsigned i=0;i<weatherSources_.size();++i)weatherSources_[i]=BuildWeatherSource(scene,i);
            weatherReady_=true;
        }
    }
    void PrepareContinentalUnderstory(SceneData& scene,const AtmosphereSettings& atmosphere){
        // Bake at least the nominal stand: live thinning can decrease density;
        // larger stands use the saved density at the next launch.
        const unsigned count=4u*unsigned(std::clamp(std::lround(atmosphere.fernDensity*4.f),4l,16l));
        auto sources=BuildContinentalUnderstorySources(scene,count);
        fruit_.PrepareContinentalFruit(scene,sources);
    }
    void BindContinental(const Forest::Population& population){
        broadleaf_.BindContinental(population);
        if(continentalReception_)fruit_.BindContinental(population);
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
                for(unsigned kind=0;kind<c.weatherSources_.size();++kind){
                    if(input.earthBareTerrain){
                        if(kind!=input.earthBarrenKind+2u||input.earthGust<=.001f)continue;
                    }else if(kind>=3u)continue;
                    if(kind==0&&(input.weatherRainEffective>=0.f?input.weatherRainEffective:a.weatherRain)<=0.f)continue;
                    if(kind==1&&(a.weatherSnow<=0.f||input.weatherRainEffective>0.f))continue;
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
            if(!c.swarmSource_||!c.atmosphere_||c.atmosphere_->forestInsects<=0.f||!input.forestExterior||input.earthBareTerrain)return;
            // BETA flies are diurnal. Same astronomical horizon as the renderer.
            const auto sun=SkySunPosition(c.atmosphere_->center,input.skyTime,input.solarTime);
            if(c.atmosphere_->betaDayNight&&sun.y<=c.atmosphere_->center.y)return;
            const float aboveGround=input.head.p.y-input.forestGroundY;
            if(aboveGround<0.f||aboveGround>4.f)return;
            const auto& source=*c.swarmSource_;
            RenderObject swarm{};
            // World-up swarm, independent of gaze and head rotation.
            swarm.current=swarm.previous=Pose{{input.head.p.x,input.head.p.y-c.atmosphere_->flyHeight,input.head.p.z}};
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
        const auto cell=building.Territory().LocatePlant(viewer,continentalReception_);
        if(!cell)return result;
        const int reach=int(std::ceil(std::clamp(radius,3.f,112.f)/float(TerritorialTileMeters)))+1;
        for(int z=-reach;z<=reach;++z)for(int x=-reach;x<=reach;++x){
            const TerritorialCatalog::Cell candidate{cell->x+x,cell->z+z,cell->face};
            if(!continentalReception_&&!TerritorialCatalog::Valid(candidate))continue;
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
            if(continentalReception_){
                for(unsigned i=0;i<Forest::TreeSlotsPerCell;++i)consider(broadleaf_.WeatherEmitter(building,candidate,i));
                for(unsigned i=0;i<Forest::FruitSlotsPerCell;++i)consider(fruit_.WeatherEmitter(building,candidate,i));
            }else{
                consider(broadleaf_.WeatherEmitter(building,candidate));
                if(applied_.treeDensity>1.f)consider(broadleaf_.WeatherEmitter(building,candidate,1u));
                consider(fruit_.WeatherEmitter(building,candidate));
            }
        }
        return result;
    }
    // Two cohorts share the resident-flora query, not a light clock.
    // Admit within 7 m, retain until 8.5 m or well behind the observer.
    // Retire outside the visible envelope only; an already visible fly never teleports.
    void UpdateFireflyFlights(FrameInput& input,const WorldRegistry& world,const BuildingCampus& building){
        input.fireflyFlightsPrepared=false;input.fireflyFlights={};
        const auto head=input.head.p;
        const float height=head.y-input.forestGroundY;
        const double now=input.weatherTime;
        const auto sun=SkySunPosition(atmosphere_?atmosphere_->center:SpectacleCenter,input.skyTime,input.solarTime);
        const auto cell=building.Territory().LocatePlant(head,continentalReception_);
        if(!atmosphere_||!input.forestExterior||height<0.f||height>Fireflies::MaxViewerHeight||sun.y>atmosphere_->center.y||
           !cell||!std::isfinite(now)){
            flyTracks_={};flyCell_.reset();flyTime_=flyContactTime_=-1.;flyViewerVelocity_={};return;
        }
        input.fireflyFlightsPrepared=true;
        const bool discontinuity=flyTime_<0.||now<flyTime_||now-flyTime_>.5||
            Length(Sub(head,flyPreviousHead_))>12.f;
        const float dt=discontinuity?0.f:float(std::clamp(now-flyTime_,0.,.10));
        if(discontinuity){flyTracks_={};flyContactTime_=-1.;flyViewerVelocity_={};}
        else if(dt>.0001f){
            const auto measured=Scale(Sub(head,flyPreviousHead_),1.f/dt);
            flyViewerVelocity_=Add(flyViewerVelocity_,Scale(Sub(measured,flyViewerVelocity_),1.f-std::exp(-dt*5.f)));
        }
        flyPreviousHead_=head;flyTime_=now;
        const bool changed=!flyCell_||*flyCell_!=*cell;
        if(changed){flyCell_=cell;flyContactTime_=-1.;}
        if(flyContactTime_<0.||now-flyContactTime_>=.25){
            flyContacts_.clear();
            const auto collect=[&](XMFLOAT3 p){
                const auto delta=Sub(p,head);
                if(Dot(delta,delta)<=100.f)flyContacts_.push_back(p);
            };
            for(int z=-1;z<=1;++z)for(int x=-1;x<=1;++x){
                const TerritorialCatalog::Cell candidate{cell->x+x,cell->z+z,cell->face};
                if(!continentalReception_&&!TerritorialCatalog::Valid(candidate))continue;
                broadleaf_.VisitFireflyContacts(world,building,candidate,collect);
                fruit_.VisitFireflyContacts(world,building,candidate,collect);
            }
            flyContactTime_=now;
            // Loss of a vegetation sample triggers steering, not disappearance.
            for(auto& track:flyTracks_)if(track.contact){
                const bool exists=std::any_of(flyContacts_.begin(),flyContacts_.end(),[&](XMFLOAT3 p){
                    const auto d=Sub(p,track.surface);return Dot(d,d)<.035f*.035f;
                });
                if(!exists){track.contact=false;track.retargetAt=now;}
            }
        }
        const auto basis=Matrix(input.head);
        const auto forward=Unit(TransformDirection({0,0,1},basis));
        const auto right=Unit(TransformDirection({1,0,0},basis));
        const auto up=Unit(TransformDirection({0,1,0},basis));
        const auto visibility=[&](XMFLOAT3 p){
            const auto delta=Sub(p,head);const float r=Length(delta),z=Dot(delta,forward);
            if(p.y<input.forestGroundY+.12f||r>=8.5f||z<=0.f)return 0.f;
            const float view=(1.f-Fireflies::Smooth(.60f,.85f,std::abs(Dot(delta,right))/std::max(.01f,z)))*
                (1.f-Fireflies::Smooth(.48f,.72f,std::abs(Dot(delta,up))/std::max(.01f,z)));
            return (1.f-Fireflies::Smooth(7.f,8.5f,r))*view;
        };
        // Predict where the incoming cohort will be useful; the positions
        // themselves remain world-space and are never translated with the head.
        auto lead=flyViewerVelocity_;lead.y=0.f;
        const float leadSpeed=Length(lead);
        if(leadSpeed>7.f)lead=Scale(lead,7.f/leadSpeed);
        for(unsigned i=0;i<Fireflies::Count;++i){
            auto& track=flyTracks_[i];
            const unsigned group=i/Fireflies::GroupSize;
            const auto relative=Sub(track.position,head);
            if(track.initialized&&(Length(relative)>8.5f||Dot(relative,forward)<-1.5f)){
                // Reuse only a retired, out-of-view world track.
                const uint32_t generation=track.generation+1u;
                track={};track.generation=generation;
            }
            const unsigned identity=i+track.generation*Fireflies::Count;
            const float pulse=Fireflies::Flash(identity,now,atmosphere_->fireflyDuty);
            const float angle=float(identity)*2.399963f;
            const XMFLOAT3 driftAxis{std::cos(angle),0.f,std::sin(angle)};
            if(now>=track.retargetAt&&(!track.initialized||!track.contact||
                Length(Sub(track.target,track.position))<.16f)){
                track.retargetAt=now+.20+.10*Fireflies::Unit(identity^0xa2u);
                float best=1.e20f;XMFLOAT3 target{},surface{};
                const auto prediction=Add(head,Scale(lead,group?.55f:.12f));
                for(const auto anchor:flyContacts_){
                    const auto delta=Sub(anchor,head);
                    const float distance=Length(delta);
                    if(!track.initialized&&distance>7.1f)continue;
                    const auto p=Add(anchor,Scale(driftAxis,.20f+.42f*Fireflies::Unit(identity^17u)));
                    float score;
                    if(track.initialized){
                        // Existing tracks steer in world space, independently of the player.
                        score=Length(Sub(track.position,p));
                    }else{
                        const float visible=visibility(p);
                        if(visible<=.05f)continue;
                        const float preferred=(group?4.6f:2.7f)+1.7f*Fireflies::Unit(identity*73u+17u);
                        const float lateral=Dot(delta,right)/std::max(.01f,distance);
                        const float band=.55f*std::sin(angle);
                        score=std::abs(distance-preferred)+(1.f-visible)*2.f+
                            atmosphere_->fireflyGuide*(1.6f*std::abs(lateral-band)+.25f*Length(Sub(p,prediction)));
                    }
                    // Keep different individuals distributed without forbidding
                    // natural overlap between the two cohorts.
                    for(unsigned j=group*Fireflies::GroupSize;j<(group+1u)*Fireflies::GroupSize;++j){
                        if(j==i||!flyTracks_[j].contact)continue;
                        const auto gap=Sub(anchor,flyTracks_[j].surface);
                        if(Dot(gap,gap)<.24f*.24f)score+=2.f;
                    }
                    if(score<best){best=score;target=p;surface=anchor;}
                }
                if(best<1.e19f){
                    track.target=target;track.surface=surface;track.contact=true;
                    track.grazing={};
                    float nearest=.30f*.30f;
                    for(const auto neighbour:flyContacts_){
                        const auto offset=Sub(neighbour,surface);const float d2=Dot(offset,offset);
                        if(d2>.035f*.035f&&d2<nearest){nearest=d2;track.grazing=Scale(offset,.65f);}
                    }
                    // A newly admitted track starts only while dark. No pop
                    // into a flash; its independent biological clock continues.
                    if(!track.initialized&&std::abs(pulse)<.0001f){
                        track.position=target;track.initialized=true;
                    }
                }
            }
            if(!track.initialized)continue;
            if(track.contact){
                const auto drift=Scale(driftAxis,.10f*float(std::sin(now*2.7+identity*1.31)));
                const auto goal=Add(Add(track.target,drift),Scale(track.grazing,.5f+.5f*float(std::sin(now*3.1+identity*1.7))));
                const auto delta=Sub(goal,track.position);const float r=Length(delta);
                const auto desired=r>.0001f?Scale(delta,std::min(Fireflies::MaxFlightSpeed,5.f*r)/r):XMFLOAT3{};
                track.velocity=Add(track.velocity,Scale(Sub(desired,track.velocity),1.f-std::exp(-dt*9.f)));
            }
            track.position=Add(track.position,Scale(track.velocity,dt));
            const float visible=visibility(track.position);
            // The lantern can flash in flight. Vegetation is an attraction,
            // not a contact-dependent switch. The optical directionality is
            // approximate and bounded, with no residual light after extinction.
            const float speed=Length(track.velocity);
            const auto toViewer=Unit(Sub(head,track.position));
            const float aspect=speed>.05f?.70f+.30f*std::abs(Dot(Scale(track.velocity,1.f/speed),toViewer)):1.f;
            const float strength=pulse*visible*aspect;
            input.fireflyFlights[i]={track.position.x,track.position.y,track.position.z,strength};
        }
    }
    uint64_t BroadleafRoutes()const noexcept{return broadleaf_.Routes();}
    uint64_t FruitRoutes()const noexcept{return fruit_.Routes();}
    uint64_t Routes()const noexcept{return BroadleafRoutes()+FruitRoutes()+ferns_.Routes();}
    void Update(WorldRegistry& world,const BuildingCampus& building,XMFLOAT3 viewer,float reach,bool broadleaf,bool fruit){
        broadleaf_.Update(world,building,viewer,reach,broadleaf);
        fruit_.Update(world,building,viewer,reach,fruit);
    }
    void UpdateFreeplay(WorldRegistry& world,const BuildingCampus& building,XMFLOAT3 viewer,
                        uint64_t gpuRevision=0u,bool expectMg2=false){
        if(!atmosphere_){
            if(continentalReception_)Fail("C3 flora contributions not bound");
            Update(world,building,viewer,FreeplayReach,true,true);return;
        }
        const auto now=GetTickCount64();
        const auto desired=FloraRecipe::Read(*atmosphere_);
        if(desired!=requested_){requested_=desired;changedAt_=now;}
        const bool acknowledged=!recipePublishing_;
        if(acknowledged&&markPending_){markPending_=false;appliedMark_=true;}
        bool transaction=false;
        if(acknowledged&&requested_!=applied_&&now-changedAt_>=1000u){
            applied_=requested_;ApplyRecipe(applied_);
            transaction=true;markPending_=true;
        }
        static_assert(ForestAltitudeCurve::MaxRadius==TerritorialCatalog::Side);
        const float altitude=std::max(0.f,viewer.y-atmosphere_->center.y);
        const auto domain=building.Territory().Domain();
        const float cover=float(std::max({std::abs(viewer.x-domain.left),std::abs(viewer.x-domain.right),std::abs(viewer.z-domain.front),std::abs(viewer.z-domain.back)}));
        const float target=std::min(cover,atmosphere_->forestAltitude.Radius(altitude));
        if(target>=altitudeReach_){altitudeReach_=target;altitudeShrinkAt_=0;}
        else if(target<altitudeReach_*.9f){
            if(!altitudeShrinkAt_)altitudeShrinkAt_=now;
            if(now-altitudeShrinkAt_>=2000u){altitudeReach_=target;altitudeShrinkAt_=0;}
        }else altitudeShrinkAt_=0;
        // C2 continental PTLAS exclusively owns tree rendering. Native CPU
        // admission is deliberately disconnected in beta freeplay.
        if(!continentalReception_){
            fruit_.Update(world,building,viewer,applied_.fruitReach,true);
            ferns_.Update(world,building,viewer,atmosphere_->fernReach,atmosphere_->fernDensity);
        }
        recipePublishing_|=transaction;
        if(recipePublishing_&&(continentalReception_||!fruit_.RefreshPending())){
            recipePublishing_=false;
            world.SetFloraRevision(++floraRevision_);
            char line[192];
            std::snprintf(line,sizeof(line),"flora_recipe revision=%llu reach=%.1f\r\n",
                static_cast<unsigned long long>(floraRevision_),double(applied_.treeReach));
            DiagnosticLine(line);
        }
        floraStatus_=requested_!=applied_?(acknowledged?1u:2u):((recipePublishing_||(!continentalReception_&&fruit_.SpatialPending()))?2u:3u);
    }
};
}
