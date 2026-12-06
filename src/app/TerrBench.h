#pragma once
#include "BuildingCampus.h"
#include "OrganicForest.h"
#include "Mg2Territory.h"
#include "BotanicalVariation.h"
#include "Understory.h"
#include "ForestFloor.h"
#include "WeatherParticles.h"
#include "Fireflies.h"
#include <iterator>
#include <span>
#include <map>
#include <set>
#include "CanopyWoodPolicy.h"
#include "TerrFernCover.h"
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
    std::optional<FarCanopySources> farCanopy_;
    CanopyFoliagePolicy foliagePolicy_{},foliagePlanned_{};
    XMFLOAT3 foliageViewer_{};
    bool foliagePlanValid_{},foliageUsed_{};
    size_t foliageCursor_{},foliageRemaining_{};
    uint64_t foliageChanges_{},foliageLogAt_{};
    const WorldObject& FoliageFor(unsigned assembly,uint32_t seed,XMFLOAT3 pos,float scale,XMFLOAT3 viewer)const{
        const auto& original=trees_[assembly].parts[1];
        if(!farCanopy_||!foliagePolicy_.on)return original;
        const float horizontal=std::hypot(pos.x-viewer.x,pos.z-viewer.z);
        // The reference is horizontal at ground level; altitude above the
        // conservative crown support contributes to the optical distance.
        const float above=std::max(0.f,viewer.y-pos.y-original.boundRadius*scale);
        const float d=std::hypot(horizontal,above);
        if(!foliagePolicy_.Sparse(d,BotanicalVariation::Random(seed^0x43414e32u)))return original;
        const unsigned form=assembly<3u?assembly:assembly>=BroadleafPaletteIndex(1u,0u)?3u:2u;
        const unsigned size=CanopyFoliagePolicy::Bin(CanopyFoliagePolicy::Sizes,
            foliagePolicy_.Size(d)/std::max(.01f,scale),BotanicalVariation::Random(seed^0x53495a45u));
        const unsigned count=CanopyFoliagePolicy::Bin(CanopyFoliagePolicy::Counts,
            foliagePolicy_.Count(d),BotanicalVariation::Random(seed^0x434f554eu));
        return farCanopy_->parts[form][count][size];
    }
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
    using WoodMode=CanopyWoodPolicy::Mode;
    CanopyWoodPolicy woodPolicy_{},woodPlannedPolicy_{};
    XMFLOAT3 woodPlannedViewer_{};
    bool woodPlanValid_{};
    float maxWoodRadius_{};
    // Near is implicit. Track only pages with a boundary/far classification.
    std::map<Page,WoodMode> woodPageModes_;
    struct WoodWork {Page page;WoodMode mode;float distance;};
    std::vector<WoodWork> woodWork_;
    uint64_t woodHiddenTransitions_{},woodRestoredTransitions_{},woodLogAt_{};
    float WoodRadiusLimit()const noexcept{
        return maxWoodRadius_*maximum_+float(TerritorialTileMeters*.7071067811865476);
    }
    std::pair<WoodMode,float> WoodPage(const TerritorialCatalog& cat,Page page,XMFLOAT3 viewer)const{
        const auto b=cat.Bounds(page);
        const float y=cat.Position({page.x*TerritorialCatalog::PageCells,page.z*TerritorialCatalog::PageCells},0u).y;
        const double dx=std::max({b.left-viewer.x,0.,viewer.x-b.right});
        const double dz=std::max({b.front-viewer.z,0.,viewer.z-b.back});
        const double dy=double(y)-viewer.y;
        const float lower=CanopyWoodPolicy::SupportDistance(float(dx),float(dy),float(dz),WoodRadiusLimit());
        const float upper=float(std::hypot(std::max(std::abs(b.left-viewer.x),std::abs(b.right-viewer.x)),dy,
                                          std::max(std::abs(b.front-viewer.z),std::abs(b.back-viewer.z))));
        return {woodPolicy_.Classify(lower,upper),lower};
    }
    void RememberWoodPage(Page p,WoodMode mode){
        if(mode==WoodMode::Near)woodPageModes_.erase(p);
        else woodPageModes_.insert_or_assign(p,mode);
    }
    bool ProcessWood(WorldRegistry& world,const TerritorialCatalog& cat,XMFLOAT3 viewer){
        if(!woodPolicy_.on&&woodPageModes_.empty()&&woodWork_.empty()){
            woodPlanValid_=false;return false;
        }
        if(!woodPlanValid_||woodPolicy_!=woodPlannedPolicy_||Length(Sub(viewer,woodPlannedViewer_))>=1.f){
            woodPlanValid_=true;woodPlannedViewer_=viewer;woodPlannedPolicy_=woodPolicy_;
            woodWork_.clear();
            for(const auto page:pages_){
                const auto found=woodPageModes_.find(page);
                const auto old=found==woodPageModes_.end()?WoodMode::Near:found->second;
                const auto [mode,distance]=WoodPage(cat,page,viewer);
                if(mode!=old||mode==WoodMode::Boundary)woodWork_.push_back({page,mode,distance});
            }
            // Pop from the back: potential restorations, nearest first.
            std::sort(woodWork_.begin(),woodWork_.end(),[](const WoodWork& a,const WoodWork& b){
                const bool af=a.mode==WoodMode::Far,bf=b.mode==WoodMode::Far;
                if(af!=bf)return af;
                return a.distance>b.distance;
            });
        }
        unsigned processed=0;
        constexpr unsigned Budget=4;
        while(!woodWork_.empty()){
            const auto work=woodWork_.back();
            // Nearby contact protection cannot be deferred behind a far admission.
            if(processed>=Budget&&work.distance>CanopyWoodPolicy::NearSafety)break;
            woodWork_.pop_back();
            if(!std::binary_search(pages_.begin(),pages_.end(),work.page))continue;
            const auto [mode,unused]=WoodPage(cat,work.page,viewer);
            TerritorialCatalog::Visit(work.page,[&](TerritorialCatalog::Cell c){
                for(unsigned ordinal=0;ordinal<2u;++ordinal){
                    const auto id=TerritorialCatalog::Identity(TerritorialProducer::Tree,c,2u*ordinal);
                    const auto* r=world.CanopyWoodRecord(id);
                    if(!r)continue;
                    const float d=CanopyWoodPolicy::SupportDistance(r->position.x-viewer.x,r->position.y-viewer.y,
                                                                 r->position.z-viewer.z,r->cellRadius);
                    const bool hidden=woodPolicy_.Hidden(d,r->woodLodHidden);
                    const bool wasHidden=r->woodLodHidden;
                    if(world.SetCanopyWoodHidden(id,hidden)){
                        if(wasHidden)++woodRestoredTransitions_;else ++woodHiddenTransitions_;
                    }
                }
            });
            RememberWoodPage(work.page,mode);++processed;
        }
        const auto now=GetTickCount64();
        if(processed&&now-woodLogAt_>=1000u){
            woodLogAt_=now;char line[256];
            std::snprintf(line,sizeof(line),"canopy01 wood_on=%u d_m=%.1f h_m=%.1f boundary_far_pages=%zu pending=%zu hidden_transitions=%llu restored_transitions=%llu\r\n",
                unsigned(woodPolicy_.on),double(woodPolicy_.distance),double(woodPolicy_.hysteresis),woodPageModes_.size(),woodWork_.size(),
                static_cast<unsigned long long>(woodHiddenTransitions_),static_cast<unsigned long long>(woodRestoredTransitions_));
            DiagnosticLine(line);
        }
        return !woodWork_.empty()&&woodWork_.back().mode!=WoodMode::Far;
    }
    void ProcessFoliage(WorldRegistry& world,const TerritorialCatalog& cat,XMFLOAT3 viewer,bool woodPriority){
        if(!farCanopy_||(!foliagePolicy_.on&&!foliageUsed_))return;
        const bool changed=!foliagePlanValid_||foliagePolicy_!=foliagePlanned_;
        const bool moved=!foliagePlanValid_||Length(Sub(viewer,foliageViewer_))>=4.f;
        auto process=[&](Page page){
            if(!std::binary_search(pages_.begin(),pages_.end(),page))return;
            TerritorialCatalog::Visit(page,[&](TerritorialCatalog::Cell c){
                for(unsigned ordinal=0;ordinal<2u;++ordinal){
                    const auto id=TerritorialCatalog::Identity(TerritorialProducer::Tree,c,2u*ordinal);
                    const auto* plant=world.FindCanopyPlant(id);
                    const auto* wood=world.CanopyWoodRecord(id);
                    if(!plant||!wood||plant->woodLodProtected||plant->assembly>=trees_.size())continue;
                    const auto seed=TerritorialCatalog::Seed(c,ordinal?0x23u:0x03u);
                    const auto& part=FoliageFor(plant->assembly,seed,{wood->position.x,wood->position.y,wood->position.z},wood->scale.x,viewer);
                    foliageChanges_+=world.SetCanopyFoliageSource(id,part);
                }
            });
        };
        if(changed||moved){
            foliagePlanValid_=true;foliagePlanned_=foliagePolicy_;foliageViewer_=viewer;
            // Don't restart the cursor during continuous movement: each
            // resident page gets a turn. Immediate near restoration is local.
            foliageRemaining_=pages_.size();
            for(const auto page:cat.Intersecting({viewer.x-48.f,viewer.z-48.f,viewer.x+48.f,viewer.z+48.f}))process(page);
        }
        if(!woodPriority&&!pages_.empty()){
            constexpr unsigned Budget=8u;
            for(unsigned k=0;k<Budget&&foliageRemaining_;++k){
                foliageCursor_%=pages_.size();process(pages_[foliageCursor_++]);--foliageRemaining_;
            }
        }
        if(foliagePolicy_.on)foliageUsed_=true;
        else if(!foliageRemaining_)foliageUsed_=false;
        const auto now=GetTickCount64();
        if((changed||foliageRemaining_)&&now-foliageLogAt_>=1000u){
            foliageLogAt_=now;char line[300];
            std::snprintf(line,sizeof(line),"canopy02 on=%u size112=%.2f size10km=%.2f count112=%.1f count10km=%.1f pages_pending=%zu swaps=%llu\r\n",
                unsigned(foliagePolicy_.on),double(foliagePolicy_.size112),double(foliagePolicy_.size10k),
                double(foliagePolicy_.count112),double(foliagePolicy_.count10k),foliageRemaining_,static_cast<unsigned long long>(foliageChanges_));
            DiagnosticLine(line);
        }
    }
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
    void SetDistribution(float lo,float hi,float density=1.f,float fir=0.f,float spruce=0.f,float fullness=0.f,float bladeSize=1.f,float regression=0.f,float curveX=42.f,float curveY=1.f){
        if(lo==minimum_&&hi==maximum_&&density==density_&&fir==firShare_&&spruce==spruceShare_&&fullness==fullness_&&bladeSize==bladeSize_&&regression==regression_&&curveX==curveX_&&curveY==curveY_)return;
        if(maximum_!=hi)woodPlanValid_=false;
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
            maxWoodRadius_=std::max(maxWoodRadius_,model.parts[0].boundRadius);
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
        if(contactSamples)farCanopy_=BuildFarCanopySources(scene);
        prepared_=true;
    }
    // Cook the collective parents and the child-instance catalogue before DX12.
    // The 250 m parents retain TERRITORY-02's source layout. Their 50 m
    // children allow refinement to be local inside that layout.
    template<class Progress> void InstallMg2Territory(SceneData& scene,
                                    const BuildingCampus& building,Progress&& progress){
        if(fruit_||!prepared_||!farCanopy_)Fail("MG2 TERRITORY source unavailable");
        constexpr int ParcelCells=250,BlockCells=Mg2TerritoryBlockCells,ChildCells=Mg2TerritoryChildCells;
        constexpr int ChildSide=BlockCells/ChildCells;
        static_assert(TerritorialCatalog::CellsPerSide==4*ParcelCells&&ParcelCells%BlockCells==0);
        const auto& cat=building.Territory();
        const auto domain=cat.Domain();
        const auto& original=trees_.at(2u).parts;
        const auto range=scene.meshes.ranges.at(original[1].mesh);
        XMFLOAT3 lo{1.e20f,1.e20f,1.e20f},hi{-1.e20f,-1.e20f,-1.e20f};
        for(uint32_t i=0;i<range.vertexCount;++i){
            const auto p=scene.meshes.vertices.at(range.firstVertex+i).position;
            lo={std::min(lo.x,p.x),std::min(lo.y,p.y),std::min(lo.z,p.z)};
            hi={std::max(hi.x,p.x),std::max(hi.y,p.y),std::max(hi.z,p.z)};
        }
        if(!range.vertexCount)Fail("MG2 TERRITORY canonical crown empty");
        const TerritoryCrown model{Scale(Add(lo,hi),.5f),Scale(Sub(hi,lo),.5f),0.f,{}};
        auto territory=std::make_shared<Mg2Territory>();
        territory->terminalLevel=7u;
        territory->admissibleLevels=(1u<<Mg2TerritoryLevels)-1u;
        territory->treeLevels=BuildTerritoryTreeLevels(scene,original,model,*farCanopy_);
        if(territory->treeLevels.error[territory->terminalLevel]!=0.f)
            Fail("MG2 TERRITORY terminal reference error");
        // Every authored level is admissible now; retain all existing DAG sources.
        // No per-level world population or filtering of other producers.
        float radius=std::hypot(model.center.x,model.center.z)+std::hypot(model.half.x,model.half.z);
        float low=model.center.y-model.half.y,high=model.center.y+model.half.y;
        for(const auto& level:territory->treeLevels.parts)for(const auto& part:level){
            if(part.mesh==Invalid)continue;
            const auto& r=scene.meshes.ranges.at(part.mesh);
            for(uint32_t i=0;i<r.vertexCount;++i){
                const auto p=scene.meshes.vertices[r.firstVertex+i].position;
                radius=std::max(radius,std::hypot(p.x,p.z));
                low=std::min(low,p.y);high=std::max(high,p.y);
            }
        }
        const auto newNode=[](uint32_t parent){
            Mg2TerritoryNode node{};
            node.parent=parent;
            node.lo={1.e20f,1.e20f,1.e20f,0.f};
            node.hi={-1.e20f,-1.e20f,-1.e20f,0.f};
            return node;
        };
        const auto include=[&](Mg2TerritoryNode& node,const Mg2TerritoryTree& tree){
            const auto p=tree.pose.p;
            const float r=radius*tree.scale;
            node.lo={std::min(node.lo.x,p.x-r),std::min(node.lo.y,p.y+low*tree.scale),
                     std::min(node.lo.z,p.z-r),0.f};
            node.hi={std::max(node.hi.x,p.x+r),std::max(node.hi.y,p.y+high*tree.scale),
                     std::max(node.hi.z,p.z+r),0.f};
        };
        const auto setError=[&](Mg2TerritoryNode& node,float maxScale,bool collective){
            if(!(maxScale>0.f)||!std::isfinite(maxScale))Fail("MG2 TERRITORY invalid specimen scale");
            // Collective cards are authored as uniformly scaled/rotated local
            // cards. Allow for float-space translation/rotation and rebasing
            // into the block mesh; the exact N7 reference remains zero.
            const double magnitude=std::max({std::abs(double(node.lo.x)),std::abs(double(node.lo.y)),
                std::abs(double(node.lo.z)),std::abs(double(node.hi.x)),std::abs(double(node.hi.y)),
                std::abs(double(node.hi.z)),double(maxScale)*radius});
            const double guard=64.*std::numeric_limits<float>::epsilon()*magnitude;
            for(uint32_t level=0;level<Mg2TerritoryLevels;++level){
                if(level==territory->terminalLevel){node.error[level]=0.f;continue;}
                const double e=double(territory->treeLevels.error[level])*maxScale+
                    (collective&&level<Mg2TerritoryBlockLevels?guard:0.);
                node.error[level]=std::nextafter(float(e),std::numeric_limits<float>::infinity());
                if(!std::isfinite(node.error[level]))Fail("MG2 TERRITORY family error overflow");
            }
            for(uint32_t level=Mg2TerritoryLevels-1u;level>0u;--level)
                node.error[level-1u]=std::max(node.error[level-1u],node.error[level]);
            // Outward rounding prevents an underestimated projected AABB.
            const float inf=std::numeric_limits<float>::infinity();
            node.lo.x=std::nextafter(node.lo.x,-inf);node.lo.y=std::nextafter(node.lo.y,-inf);
            node.lo.z=std::nextafter(node.lo.z,-inf);
            node.hi.x=std::nextafter(node.hi.x,inf);node.hi.y=std::nextafter(node.hi.y,inf);
            node.hi.z=std::nextafter(node.hi.z,inf);
        };
        const auto material=farCanopy_->parts[2][0][0].material;
        std::vector<TerritoryCrown> crowns;crowns.reserve(BlockCells*BlockCells);
        std::array<std::vector<Mg2TerritoryTree>,ChildSide*ChildSide> childTrees;
        for(int pz=0;pz<4;++pz)for(int px=0;px<4;++px){
            for(int bz=0;bz<ParcelCells;bz+=BlockCells)for(int bx=0;bx<ParcelCells;bx+=BlockCells){
                const int x0=px*ParcelCells+bx,z0=pz*ParcelCells+bz;
                const auto ground=cat.Position({x0,z0},0u).y;
                const XMFLOAT3 origin{float(domain.left+(x0+BlockCells*.5)*TerritorialTileMeters),ground,
                                      float(domain.front+(z0+BlockCells*.5)*TerritorialTileMeters)};
                crowns.clear();
                for(auto& child:childTrees)child.clear();
                for(int z=z0;z<z0+BlockCells;++z)for(int x=x0;x<x0+BlockCells;++x){
                    const auto tree=TreeAt(building,{x,z},0u);
                    if(!tree)continue;
                    if(tree->species!=2u)Fail("MG2 TERRITORY review requires canonical broadleaf");
                    const float yaw=XM_2PI*BotanicalVariation::Random(tree->seed^0x816u);
                    const auto offset=TransformDirection(Scale(model.center,tree->scale),XMMatrixRotationY(yaw));
                    const XMFLOAT2 pigment{2.f*BotanicalVariation::Random(tree->seed^0x94d049bbu)-1.f,
                                           2.f*BotanicalVariation::Random(tree->seed^0x85ebca6bu)-1.f};
                    crowns.push_back({Add(Sub(tree->pos,origin),offset),Scale(model.half,tree->scale),-yaw,pigment,tree->scale});
                    const auto identity=TerritorialCatalog::Identity(TerritorialProducer::Tree,{x,z},0u);
                    childTrees[(z-z0)/ChildCells*ChildSide+(x-x0)/ChildCells].push_back({
                        Pose{tree->pos,{0.f,std::sin(.5f*yaw),0.f,std::cos(.5f*yaw)}},tree->scale,identity});
                }
                if(!crowns.empty()){
                    const auto root=uint32_t(territory->nodes.size());
                    auto rootNode=newNode(Invalid);
                    Mg2TerritoryFamily family{};
                    family.blockIdentity=TerritorialCatalog::Identity(TerritorialProducer::Tree,{x0,z0},2u);
                    family.key={x0,z0,Mg2TerritoryBlockLayer};
                    rootNode.first=root+1u;
                    rootNode.source=Mg2TerritoryTreeSources+uint32_t(territory->roots.size())*Mg2TerritoryBlockLevels;
                    for(uint32_t level=0;level<Mg2TerritoryBlockLevels;++level){
                        auto part=BuildTerritoryCrownBlock(scene,material,crowns,level+1u);
                        part.current=part.previous=Pose{origin};
                        family.blocks[level]=part;
                        const auto& bounds=scene.meshes.ranges.at(part.mesh);
                        for(uint32_t i=0;i<bounds.vertexCount;++i){
                            const auto p=Add(origin,scene.meshes.vertices[bounds.firstVertex+i].position);
                            rootNode.lo={std::min(rootNode.lo.x,p.x),std::min(rootNode.lo.y,p.y),std::min(rootNode.lo.z,p.z),0.f};
                            rootNode.hi={std::max(rootNode.hi.x,p.x),std::max(rootNode.hi.y,p.y),std::max(rootNode.hi.z,p.z),0.f};
                        }
                    }
                    territory->roots.push_back(root);
                    territory->nodes.push_back(rootNode);
                    territory->families.push_back(family);
                    float rootMaxScale=0.f;
                    for(size_t childIndex=0;childIndex<childTrees.size();++childIndex){
                        auto& trees=childTrees[childIndex];
                        if(trees.empty())continue;
                        auto node=newNode(root);
                        node.first=uint32_t(territory->trees.size());
                        node.count=uint32_t(trees.size());
                        const auto nodeIndex=uint32_t(territory->nodes.size());
                        float maxScale=0.f;
                        for(auto& tree:trees){
                            include(rootNode,tree);include(node,tree);
                            maxScale=std::max(maxScale,tree.scale);
                            tree.family=nodeIndex;
                        }
                        Mg2TerritoryFamily child{};
                        child.key={x0+int(childIndex%ChildSide)*ChildCells,
                            z0+int(childIndex/ChildSide)*ChildCells,Mg2TerritoryTreeLayer};
                        territory->trees.insert(territory->trees.end(),trees.begin(),trees.end());
                        setError(node,maxScale,false);
                        territory->nodes.push_back(node);
                        territory->families.push_back(child);
                        ++rootNode.count;
                        rootMaxScale=std::max(rootMaxScale,maxScale);
                    }
                    setError(rootNode,rootMaxScale,true);
                    territory->nodes[root]=rootNode;
                }
                progress();
            }
        }
        scene.meshes.skin.resize(scene.meshes.vertices.size());
        if(!scene.triangleSolids.empty())scene.triangleSolids.resize(scene.meshes.indices.size()/3u,Invalid);
        if(territory->roots.empty()||territory->trees.empty())Fail("MG2 TERRITORY no continental sources");
        char line[384];std::snprintf(line,sizeof(line),
            "mg2_territory families=%zu child_blocks=%zu trees=%zu model_error_m=%.6g,%.6g,%.6g,%.6g,%.6g,%.6g,%.6g,%.6g\r\n",
            territory->roots.size(),territory->nodes.size()-territory->roots.size(),territory->trees.size(),
            double(territory->treeLevels.error[0]),double(territory->treeLevels.error[1]),
            double(territory->treeLevels.error[2]),double(territory->treeLevels.error[3]),
            double(territory->treeLevels.error[4]),double(territory->treeLevels.error[5]),
            double(territory->treeLevels.error[6]),double(territory->treeLevels.error[7]));
        DiagnosticLine(line);
        scene.mg2Territory=std::move(territory);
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
    void SetWoodPolicy(CanopyWoodPolicy policy){if(!fruit_)woodPolicy_=policy;}
    void SetFoliagePolicy(CanopyFoliagePolicy policy){if(!fruit_)foliagePolicy_=policy;}
    bool RefreshPending()const noexcept{return distributionDirty_||!pendingRefresh_.empty();}
    bool SpatialPending()const noexcept{return !pendingAdmit_.empty()||!pendingEvict_.empty();}
    void Update(WorldRegistry& world,const BuildingCampus& building,XMFLOAT3 viewer,float reach,bool enabled,bool incremental=false){
        // Initial normal ground view retains the legacy synchronous preload.
        incremental=incremental&&(haveBounds_||reach>300.f);
        const auto& cat=building.Territory();
        // Reconcile existing wood before allocating any distant page. Leave
        // distributionDirty_ untouched when a restoration batch has priority.
        if(enabled&&!fruit_){
            const bool woodPriority=ProcessWood(world,cat,viewer);
            ProcessFoliage(world,cat,viewer,woodPriority);
            if(woodPriority)return;
        }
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
                    if(recipe.count&1u)part=FoliageFor(tree->species,tree->seed,tree->pos,tree->scale,viewer);
                    part.current=part.previous=pose;part.scale={tree->scale,tree->scale,tree->scale};
                    if((recipe.count&1u)==0u&&woodPolicy_.on){
                        const auto id=TerritorialCatalog::Identity(TerritorialProducer::Tree,c,2u*ordinal);
                        const auto* previous=world.CanopyWoodRecord(id);
                        const auto* plant=world.FindCanopyPlant(id);
                        const float radius=part.boundRadius*tree->scale+float(TerritorialTileMeters*.7071067811865476);
                        const float d=CanopyWoodPolicy::SupportDistance(tree->pos.x-viewer.x,tree->pos.y-viewer.y,tree->pos.z-viewer.z,radius);
                        part.woodLodHidden=(!plant||!plant->woodLodProtected)&&woodPolicy_.Hidden(d,previous&&previous->woodLodHidden);
                    }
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
        if(!fruit_){
            for(const auto page:evict)woodPageModes_.erase(page);
            if(woodPolicy_.on)for(const auto page:admit)RememberWoodPage(page,WoodPage(cat,page,viewer).first);
            if(!enabled){woodPageModes_.clear();woodWork_.clear();woodPlanValid_=false;foliagePlanValid_=false;foliageUsed_=false;foliageRemaining_=foliageCursor_=0;}
        }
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
    void Prepare(SceneData& scene,bool beta=false,bool mg2Review=false){
        broadleaf_.Prepare(scene,beta);
        if(mg2Review)return;
        fruit_.Prepare(scene,beta);
        if(beta){
            ferns_.Prepare(scene);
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
    // Two cohorts share the resident-flora query, not a light clock.
    // Admit within 7 m, retain until 8.5 m or well behind the observer.
    // Retire outside the visible envelope only; an already visible fly never teleports.
    void UpdateFireflyFlights(FrameInput& input,const WorldRegistry& world,const BuildingCampus& building){
        input.fireflyFlightsPrepared=false;input.fireflyFlights={};
        const auto head=input.head.p;
        const float height=head.y-input.forestGroundY;
        const double now=input.weatherTime;
        const auto sun=OasisSunPosition(std::max(0.,input.skyTime>=0.?input.skyTime:input.solarTime));
        const auto cell=building.Territory().Locate(head.x,head.z);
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
                const TerritorialCatalog::Cell candidate{cell->x+x,cell->z+z};
                if(!TerritorialCatalog::Valid(candidate))continue;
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
    template<class Progress> void InstallMg2Territory(SceneData& scene,
                                    const BuildingCampus& building,Progress&& progress){
        broadleaf_.InstallMg2Territory(scene,building,progress);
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
        const float woodDistance=CanopyWoodPolicy::AltitudeDistance(altitude,atmosphere_->woodDistance,
            atmosphere_->woodAt30,atmosphere_->woodAt60,atmosphere_->woodAt120);
        broadleaf_.SetWoodPolicy(CanopyWoodPolicy::Make(atmosphere_->woodMode,woodDistance,atmosphere_->woodHysteresis));
        broadleaf_.SetFoliagePolicy(CanopyFoliagePolicy::Make(atmosphere_->canopyMode,atmosphere_->canopySize112,atmosphere_->canopySize10k,
            atmosphere_->canopyCount112,atmosphere_->canopyCount10k));
        broadleaf_.Update(world,building,viewer,std::max(10.f,altitudeReach_),true,true);
        fruit_.Update(world,building,viewer,applied_.fruitReach,true);
        ferns_.Update(world,building,viewer,atmosphere_->fernReach,atmosphere_->fernDensity);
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
