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
    float firShare_{},spruceShare_{},fullness_{},bladeSize_{1.f},regression_{},curveX_{42.f},curveY_{1.f};
    XMFLOAT3 recipeViewer_{};
    float recipeReach_{112.f};
    bool recipeViewValid_{};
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
    unsigned ModelFor(uint32_t seed,XMFLOAT3 pos)const{
        const unsigned species=SpeciesFor(seed);
        if(species!=2u||trees_.size()==3u||(fullness_==0.f&&bladeSize_==1.f))return species;
        const float distance=std::hypot(pos.x-recipeViewer_.x,pos.z-recipeViewer_.z);
        const float pivot=std::clamp(curveX_,1.f,recipeReach_-1.f);
        const float x=std::clamp((distance-pivot)/(recipeReach_-pivot),0.f,1.f);
        const float weight=distance<=pivot?std::lerp(1.f,curveY_,std::clamp(distance/pivot,0.f,1.f)):
            curveY_*std::lerp(1.f-x,1.f-std::log1p(9.f*x)/std::log(10.f),regression_);
        // Form choice is a stable property of the tree, never a camera LOD.
        const float fullness=fullness_;
        const float bladeSize=std::lerp(1.f,bladeSize_,std::clamp(weight,0.f,1.f));
        const unsigned full=fullness>=1.f||(fullness>0.f&&BotanicalVariation::Random(seed^0x46554c4cu)<fullness)?1u:0u;
        unsigned blade=0u;
        while(blade+1u<BroadleafBladeSizes.size()&&bladeSize>=BroadleafBladeSizes[blade+1u])++blade;
        if(blade+1u<BroadleafBladeSizes.size()){
            const float mix=(bladeSize-BroadleafBladeSizes[blade])/(BroadleafBladeSizes[blade+1u]-BroadleafBladeSizes[blade]);
            if(mix>0.f&&BotanicalVariation::Random(seed^0x424c4144u)<mix)++blade;
        }
        return BroadleafPaletteIndex(full,blade);
    }
    std::optional<Specimen> TreeAt(const BuildingCampus& building,TerritorialCatalog::Cell c,unsigned ordinal)const{
        if(ordinal>1u)return {};
        const auto& cat=building.Territory();
        const uint32_t seed=TerritorialCatalog::Seed(c,ordinal?0x23u:0x03u);
        if(ordinal){
            if(density_<=1.f||(density_<2.f&&BotanicalVariation::Random(seed^0x44454e53u)>=density_-1.f))return {};
        }else if(!Includes(seed))return {};
        const auto pos=cat.Position(c,ordinal?0x54455253u:0x54455252u);
        const unsigned species=ModelFor(seed,pos);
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
    static std::vector<XMFLOAT3> ContactSamples(const SceneData& scene,const WorldObject& source){
        const auto& range=scene.meshes.ranges.at(source.mesh);
        std::array<uint32_t,128> selected{},rank{};
        selected.fill(Invalid);rank.fill(Invalid);
        for(uint32_t i=range.firstVertex;i<range.firstVertex+range.vertexCount;++i){
            const auto p=scene.meshes.vertices[i].position;
            if(p.y<.03f||p.y>=8.f)continue;
            const unsigned h=std::min(15u,unsigned(p.y*2.f));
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
    void SetDistribution(float lo,float hi,float density=1.f,float fir=0.f,float spruce=0.f,float fullness=0.f,float bladeSize=1.f,float regression=0.f,float curveX=42.f,float curveY=1.f){
        if(lo==minimum_&&hi==maximum_&&density==density_&&fir==firShare_&&spruce==spruceShare_&&fullness==fullness_&&bladeSize==bladeSize_&&regression==regression_&&curveX==curveX_&&curveY==curveY_)return;
        minimum_=lo;maximum_=hi;density_=density;firShare_=fir;spruceShare_=spruce;fullness_=fullness;bladeSize_=bladeSize;regression_=regression;curveX_=curveX;curveY_=curveY;distributionDirty_=true;
    }
    bool SetRecipeView(XMFLOAT3 viewer,float reach,bool force){
        const bool active=bladeSize_!=1.f;
        if(recipeViewValid_&&reach==recipeReach_&&!force&&(!active||std::hypot(viewer.x-recipeViewer_.x,viewer.z-recipeViewer_.z)<2.f))return false;
        recipeViewValid_=true;recipeViewer_=viewer;recipeReach_=reach;
        if(active)distributionDirty_=true;
        return active;
    }
    void Prepare(SceneData& scene,bool contactSamples=false){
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
        const auto sources=BuildOrganicTreeSources(scene,1u,contactSamples);
        const auto envelopes=BuildOrganicTreeEnvelopes(1u,contactSamples);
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
                model.barkContact=ContactSamples(scene,model.parts[0]);
                // Keep bounded samples from the actual leaf mesh too; no new geometry.
                const auto leaves=ContactSamples(scene,model.parts[1]);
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
    uint64_t Routes()const noexcept{return live_;}
    bool SpawnClear(const BuildingCampus& building,XMFLOAT3 site,float clearance,float height)const{
        const auto& cat=building.Territory();
        const auto cell=cat.Locate(site.x,site.z);
        if(!prepared_||!cell)return false;
        float maxRadius=fruit_?0.f:trees_[2].radius*maximum_;
        if(!fruit_&&firShare_>0.f)maxRadius=std::max(maxRadius,trees_[0].radius*maximum_);
        if(!fruit_&&spruceShare_>0.f)maxRadius=std::max(maxRadius,trees_[1].radius*maximum_);
        if(!fruit_&&(fullness_!=0.f||bladeSize_!=1.f))for(size_t i=3;i<trees_.size();++i)maxRadius=std::max(maxRadius,trees_[i].radius*maximum_);
        if(fruit_)for(const auto& model:fruitSources_)maxRadius=std::max(maxRadius,model.boundRadius*maximum_);
        const int reach=int(std::ceil((maxRadius+clearance)/float(TerritorialTileMeters)))+1;
        for(int z=-reach;z<=reach;++z)for(int x=-reach;x<=reach;++x){
            const TerritorialCatalog::Cell c{cell->x+x,cell->z+z};
            if(!TerritorialCatalog::Valid(c))continue;
            if(fruit_){
                const auto pos=cat.Position(c,0x46525549u);
                const auto seed=TerritorialCatalog::Seed(c,0x04u);
                if(!Includes(seed))continue;
                const auto species=FruitSpecies[seed%FruitSpecies.size()];
                const auto variant=TerritorialCatalog::Seed(c,0x46564152u)%Understory::Variants;
                const float full=fruitSources_[species*Understory::Variants+variant].boundRadius*ScaleFor(seed);
                if(building.AllowsTree(pos,full)&&std::hypot(pos.x-site.x,pos.z-site.z)<clearance+full)return false;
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
        if(!prepared_||!TerritorialCatalog::Valid(c)||
           !std::binary_search(pages_.begin(),pages_.end(),TerritorialCatalog::Owner(c)))return;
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
        if(!prepared_||!TerritorialCatalog::Valid(c)||
           !std::binary_search(pages_.begin(),pages_.end(),TerritorialCatalog::Owner(c)))return {};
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
    bool RefreshPending()const noexcept{return !pendingRefresh_.empty();}
    bool SpatialPending()const noexcept{return !pendingAdmit_.empty()||!pendingEvict_.empty();}
    void Update(WorldRegistry& world,const BuildingCampus& building,XMFLOAT3 viewer,float reach,bool enabled,bool incremental=false){
        // Initial normal ground view retains the legacy synchronous preload.
        incremental=incremental&&(haveBounds_||reach>300.f);
        bool refresh=enabled&&distributionDirty_;
        distributionDirty_=false;
        const auto& cat=building.Territory();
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
    std::optional<WorldObject> swarmSource_;
    std::array<WorldObject,3> weatherSources_{};
    bool weatherReady_{};
    RenderContributions base_{};
    const AtmosphereSettings* atmosphere_{};
    struct FloraRecipe {
        float treeReach{112.f},fruitReach{112.f},treeMin{.35f},treeMax{4.f},fruitMin{.4f},fruitMax{2.2f},treeDensity{1.f},fir{},spruce{},fruitDensity{1.f},fullness{},blade{1.f},regression{},curveX{42.f},curveY{1.f};
        bool operator==(const FloraRecipe&)const=default;
        static FloraRecipe Read(const AtmosphereSettings& a){return {a.treeReach,a.fruitReach,a.treeMin,a.treeMax,a.fruitMin,a.fruitMax,a.treeDensity,a.firShare,a.spruceShare,a.fruitDensity,a.broadleafFullness,a.broadleafBladeSize,a.broadleafRegression,a.broadleafCurveX,a.broadleafCurveY};}
    };
    FloraRecipe applied_{},requested_{};
    uint64_t changedAt_{},lastSpatial_{},floraRevision_{};
    float altitudeReach_{};
    uint64_t altitudeShrinkAt_{};
    bool recipePublishing_{};
    bool recipeInitialized_{},markPending_{},appliedMark_{};
    unsigned floraStatus_{};
    void ApplyRecipe(const FloraRecipe& a){
        broadleaf_.SetDistribution(a.treeMin,a.treeMax,a.treeDensity,a.fir,a.spruce,a.fullness,a.blade,a.regression,a.curveX,a.curveY);
        fruit_.SetDistribution(a.fruitMin,a.fruitMax,a.fruitDensity);
    }
    struct FlyTrack {
        bool initialized{},contact{},lit{};
        XMFLOAT3 position{},target{},surface{},grazing{};
        float peak{};
        double retargetAt{-1.};
    };
    struct FlyMemory {XMFLOAT3 surface{};double time{};float strength{};};
    std::array<FlyTrack,Fireflies::Count> flyTracks_{};
    std::array<FlyMemory,Fireflies::MemoryCount> flyMemory_{};
    double flyTime_{-1.},flyContactTime_{-1.};
    std::optional<TerritorialCatalog::Cell> flyCell_;
    std::vector<XMFLOAT3> flyContacts_;
    size_t flyMemoryNext_{};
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
    void Prepare(SceneData& scene,bool beta=false){
        broadleaf_.Prepare(scene,beta);fruit_.Prepare(scene,beta);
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
            const auto sun=OasisSunPosition(std::max(0.,input.skyTime>=0.?input.skyTime:input.solarTime));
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
            if(applied_.treeDensity>1.f)consider(broadleaf_.WeatherEmitter(building,candidate,1u));
            consider(fruit_.WeatherEmitter(building,candidate));
        }
        return result;
    }
    // E-065: twelve persistent local world tracks, guided by nearby resident flora. Dark
    // flights can retarget; a luminous flight never snaps to the head/gaze.
    // E-066: three bounded surface anchors, independent of flight positions.
    void UpdateFireflyFlights(FrameInput& input,const WorldRegistry& world,const BuildingCampus& building){
        input.fireflyFlightsPrepared=false;
        input.fireflyFlights={};input.fireflyMemory={};
        const auto head=input.head.p;
        const float height=head.y-input.forestGroundY;
        const double now=input.weatherTime;
        const auto sun=OasisSunPosition(std::max(0.,input.skyTime>=0.?input.skyTime:input.solarTime));
        const auto cell=building.Territory().Locate(head.x,head.z);
        if(!atmosphere_||!input.forestExterior||height<0.f||height>4.f||sun.y>atmosphere_->center.y||
           !cell||!std::isfinite(now)){
            flyTracks_={};flyMemory_={};flyCell_.reset();flyTime_=flyContactTime_=-1.;return;
        }
        input.fireflyFlightsPrepared=true;
        const bool changed=!flyCell_||*flyCell_!=*cell;
        const float dt=flyTime_<0.?0.f:float(std::clamp(now-flyTime_,0.,.10));
        if(flyTime_>=0.&&now<flyTime_){flyTracks_={};flyMemory_={};flyContactTime_=-1.;}
        flyTime_=now;
        if(changed){flyCell_=cell;flyMemory_={};flyContactTime_=-1.;}
        if(flyContactTime_<0.||now-flyContactTime_>=.25){
            flyContacts_.clear();
            const auto collect=[&](XMFLOAT3 p){flyContacts_.push_back(p);};
            // A tile boundary is not a visibility boundary. At most nine
            // cells can contain vegetation within the 7 m flight envelope.
            for(int z=-1;z<=1;++z)for(int x=-1;x<=1;++x){
                const TerritorialCatalog::Cell candidate{cell->x+x,cell->z+z};
                if(!TerritorialCatalog::Valid(candidate))continue;
                broadleaf_.VisitFireflyContacts(world,building,candidate,collect);
                fruit_.VisitFireflyContacts(world,building,candidate,collect);
            }
            flyContactTime_=now;
            // Retired flora must immediately retire its light and surface memory.
            const auto exists=[&](XMFLOAT3 anchor){
                return std::any_of(flyContacts_.begin(),flyContacts_.end(),[&](XMFLOAT3 p){
                    const auto delta=Sub(p,anchor);return Dot(delta,delta)<.035f*.035f;
                });
            };
            for(auto& track:flyTracks_)if(track.contact&&!exists(track.surface)){
                track.contact=false;track.peak=0.f;track.retargetAt=now;
            }
            for(auto& m:flyMemory_)if(m.strength!=0.f&&!exists(m.surface))m={};
        }
        if(flyContacts_.empty()){
            flyTracks_={};flyMemory_={};return;
        }
        const auto basis=Matrix(input.head);
        const auto forward=Unit(TransformDirection({0,0,1},basis));
        const auto right=Unit(TransformDirection({1,0,0},basis));
        const auto up=Unit(TransformDirection({0,1,0},basis));
        const auto admission=[&](XMFLOAT3 p){
            const auto delta=Sub(p,head);const float r=Length(delta),z=Dot(delta,forward);
            if(p.y<input.forestGroundY+.12f||r<1.8f||r>7.f)return 0.f;
            const float view=Fireflies::Smooth(0.f,.15f,z)*
                (1.f-Fireflies::Smooth(.52f,.70f,std::abs(Dot(delta,right))/std::max(.01f,z)))*
                (1.f-Fireflies::Smooth(.38f,.58f,std::abs(Dot(delta,up))/std::max(.01f,z)));
            // Even at zero guidance, never light a point behind the player.
            const float nearFade=Fireflies::Smooth(1.8f,2.6f,r);
            const float farFade=1.f-Fireflies::Smooth(6.f,7.f,r);
            return nearFade*farFade*view;
        };
        const float memorySeconds=.001f*std::clamp(atmosphere_->fireflyMemoryMs,0.f,5000.f);
        const auto remember=[&](const FlyTrack& track){
            if(memorySeconds<=0.f||!track.contact||std::abs(track.peak)<.05f||Length(Sub(track.surface,head))>7.2f)return;
            // Merge revisits of the same actual sampled surface, not screen pixels.
            for(auto& m:flyMemory_)if(std::abs(m.strength)>0.f&&Length(Sub(m.surface,track.surface))<.14f){
                m={track.surface,now,track.peak};return;
            }
            flyMemory_[flyMemoryNext_++%flyMemory_.size()]={track.surface,now,track.peak};
        };
        for(unsigned i=0;i<Fireflies::Count;++i){
            const auto fly=Fireflies::Evaluate(i,now,-height,atmosphere_->fireflyDuty);
            auto& track=flyTracks_[i];
            // Stagger the luminous phase across one 2.4 s cycle. At maximum
            // guidance overlap adjacent pulses even at the lowest duty setting.
            const double cycle=now/2.4+double(i)/Fireflies::Count;
            const float phase=float(cycle-std::floor(cycle));
            const float duty=std::lerp(atmosphere_->fireflyDuty,std::max(.12f,atmosphere_->fireflyDuty),atmosphere_->fireflyGuide);
            const float coordinated=Fireflies::Smooth(0.f,duty/3.f,phase)*(1.f-Fireflies::Smooth(2.f*duty/3.f,duty,phase));
            const float pulse=std::lerp(std::abs(fly.flash),coordinated,atmosphere_->fireflyGuide);
            const bool lit=pulse>.0001f;
            const bool finished=track.lit&&!lit;
            if(finished){remember(track);track.peak=0.f;}
            // Retain viable contacts through dark transit instead of chasing
            // a new target every 200 ms before reaching the previous one.
            if(now>=track.retargetAt&&(!track.initialized||(!lit&&
                (finished||!track.contact||changed||admission(track.target)<=.05f)))){
                track.retargetAt=now+.20;
                // The only legal target is a sample of resident vegetation.
                // Never substitute a head-relative flight, bare ground or a
                // synthetic frustum grid when the forest offers no contact.
                float best=1.e20f;XMFLOAT3 target{},surface{};
                for(const auto anchor:flyContacts_){
                    const auto toward=Sub(head,anchor);const float distance=Length(toward);
                    if(distance<2.05f||distance>7.1f)continue;
                    const auto p=Add(anchor,Scale(toward,.12f/distance));
                    const float visible=admission(p);
                    if(visible<=.05f)continue;
                    const auto delta=Sub(anchor,head);
                    const float preferred=3.0f+2.5f*Fireflies::Unit(i*73u+17u);
                    const float lateral=Dot(delta,right)/distance;
                    const float band=.48f*std::sin(float(i)*2.399963f);
                    float score=std::abs(distance-preferred)+(1.f-visible)*2.f+
                        atmosphere_->fireflyGuide*2.f*std::abs(lateral-band);
                    // Distribute the finite budget across different details;
                    // do not stack twelve emitters onto the same leaf.
                    bool occupied=false;
                    for(unsigned j=0;j<Fireflies::Count;++j)if(j!=i&&flyTracks_[j].contact){
                        const auto gap=Sub(anchor,flyTracks_[j].surface);
                        if(Dot(gap,gap)<.24f*.24f){occupied=true;break;}
                    }
                    if(occupied)continue;
                    if(track.initialized)score+=.18f*Length(Sub(track.position,p));
                    if(score<best){best=score;target=p;surface=anchor;}
                }
                if(best<1.e19f){
                    track.target=target;track.surface=surface;track.contact=true;
                    // An adjacent real sample defines a short grazing arc.
                    // Do not interpolate across empty gaps between branches.
                    track.grazing={};
                    float nearest=.18f*.18f;
                    for(const auto neighbour:flyContacts_){
                        const auto offset=Sub(neighbour,surface);const float d2=Dot(offset,offset);
                        if(d2>.035f*.035f&&d2<nearest){nearest=d2;track.grazing=Scale(offset,.45f);}
                    }
                    if(!track.initialized){track.position=target;track.initialized=true;}
                }else{track.contact=false;track.peak=0.f;}
            }
            track.lit=lit;
            if(!track.initialized||!track.contact)continue;
            // No teleport on tile crossings, even for dark flights. Visibility
            // is evaluated in world space against distance and the head view.
            const auto goal=Add(track.target,Scale(track.grazing,.5f+.5f*float(std::sin(now*3.1+i*1.7))));
            const auto delta=Sub(goal,track.position);const float r=Length(delta);
            if(r>.0001f)track.position=Add(track.position,Scale(delta,std::min(1.f,3.f*dt/r)));
            const float visible=admission(track.position);
            const float sign=Fireflies::Hash(i^uint32_t(std::fmod(std::floor(cycle),4294967296.)))%100u==0u?-1.f:1.f;
            // Dark travel between samples; illuminate only within the
            // vegetation's immediate skin. Small continuous grazing motion
            // while lit, with no camera-relative luminous orbit.
            const float touchDistance=Length(Sub(track.position,track.surface));
            const float contactWeight=1.f-Fireflies::Smooth(.15f,.27f,touchDistance);
            const float strength=sign*pulse*visible*contactWeight;
            if(std::abs(strength)>std::abs(track.peak))track.peak=strength;
            input.fireflyFlights[i]={track.position.x,track.position.y,track.position.z,strength};
        }
        if(memorySeconds<=0.f){flyMemory_={};return;}
        for(size_t i=0;i<flyMemory_.size();++i){
            auto& m=flyMemory_[i];const double age=now-m.time;
            if(age<0.||age>=memorySeconds||Length(Sub(m.surface,head))>7.2f){m={};continue;}
            const float decay=1.f-float(age)/memorySeconds;
            input.fireflyMemory[i]={m.surface.x,m.surface.y,m.surface.z,m.strength*decay*decay};
        }
    }
    uint64_t BroadleafRoutes()const noexcept{return broadleaf_.Routes();}
    uint64_t FruitRoutes()const noexcept{return fruit_.Routes();}
    uint64_t Routes()const noexcept{return BroadleafRoutes()+FruitRoutes();}
    void Update(WorldRegistry& world,const BuildingCampus& building,XMFLOAT3 viewer,float reach,bool broadleaf,bool fruit){
        broadleaf_.Update(world,building,viewer,reach,broadleaf);
        fruit_.Update(world,building,viewer,reach,fruit);
    }
    void UpdateFreeplay(WorldRegistry& world,const BuildingCampus& building,XMFLOAT3 viewer,
                        uint64_t gpuRevision=0u,bool expectMg2=false){
        if(!atmosphere_){Update(world,building,viewer,FreeplayReach,true,true);return;}
        const auto now=GetTickCount64();
        if(!recipeInitialized_){
            recipeInitialized_=true;
            broadleaf_.SetRecipeView(viewer,applied_.treeReach,true);
            lastSpatial_=now;
        }
        const auto desired=FloraRecipe::Read(*atmosphere_);
        if(desired!=requested_){requested_=desired;changedAt_=now;}
        const bool acknowledged=!recipePublishing_&&(!expectMg2||gpuRevision>=floraRevision_);
        if(acknowledged&&markPending_){markPending_=false;appliedMark_=true;}
        bool transaction=false;
        if(acknowledged&&requested_!=applied_&&now-changedAt_>=1000u){
            applied_=requested_;ApplyRecipe(applied_);
            broadleaf_.SetRecipeView(viewer,applied_.treeReach,true);
            lastSpatial_=now;transaction=true;markPending_=true;
        }else if(acknowledged&&requested_==applied_&&now-lastSpatial_>=1000u&&viewer.y-atmosphere_->center.y<=30.f&&!broadleaf_.SpatialPending()){
            lastSpatial_=now;
            transaction=broadleaf_.SetRecipeView(viewer,applied_.treeReach,false);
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
        broadleaf_.Update(world,building,viewer,std::max(10.f,altitudeReach_),true,true);
        fruit_.Update(world,building,viewer,applied_.fruitReach,true);
        recipePublishing_|=transaction;
        if(recipePublishing_&&!broadleaf_.RefreshPending()){
            recipePublishing_=false;
            world.SetFloraRevision(++floraRevision_);
            char line[192];
            std::snprintf(line,sizeof(line),"flora_recipe revision=%llu reach=%.1f fullness=%.3f blade=%.3f regression=%.3f\r\n",
                static_cast<unsigned long long>(floraRevision_),double(applied_.treeReach),double(applied_.fullness),double(applied_.blade),double(applied_.regression));
            DiagnosticLine(line);
        }
        floraStatus_=requested_!=applied_?(acknowledged?1u:2u):((recipePublishing_||broadleaf_.SpatialPending()||(expectMg2&&(transaction||!acknowledged)))?2u:3u);
    }
};
}
