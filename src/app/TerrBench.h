#pragma once
#include "BuildingCampus.h"
#include "OrganicForest.h"
#include "BotanicalVariation.h"
#include <iterator>
namespace OASIS {
struct TerrBenchPhase {double start;bool campus,flora;const char* name;};
inline constexpr std::array<TerrBenchPhase,7> TerrBenchPhases{{
    {0.,false,false,"ground"}, {10.,true,false,"building"},
    {55.,false,false,"ground_after_building"}, {115.,false,true,"broadleaf"},
    {130.,false,false,"ground_after_flora"}, {140.,true,false,"building_return"},
    {155.,true,true,"combined"}
}};
inline unsigned TerrBenchPhaseAt(double seconds)noexcept{
    unsigned i=0;
    while(i+1<TerrBenchPhases.size()&&seconds>=TerrBenchPhases[i+1].start)++i;
    return i;
}
class TerrBenchFlora {
    std::array<WorldObject,2> parts_{};
    uint32_t assembly_{Invalid};
    float radius_{};
    using Page=TerritorialCatalog::Page;
    std::vector<Page> pages_;
    std::array<int,4> bounds_{};
    bool haveBounds_{};
    uint64_t live_{};
public:
    void Prepare(SceneData& scene){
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
    }
    uint64_t Routes()const noexcept{return live_;}
    void Update(WorldRegistry& world,const BuildingCampus& building,XMFLOAT3 viewer,float reach,bool enabled){
        const auto& cat=building.Territory();
        std::vector<Page> wanted;
        if(enabled){
            if(assembly_==Invalid||!std::isfinite(reach)||reach<=0.f)Fail("TERR-03 invalid demand");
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
        const auto delta=cat.Publish(world,TerritorialProducer::Tree,admit,evict,[&](TerritorialCatalog::Cell c){
            TerritorialCatalog::Recipe recipe{};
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
        if(delta.retired>live_)Fail("TERR-03 retirement accounting");
        live_=live_-delta.retired+delta.admitted;
        pages_=std::move(wanted);
        if(!enabled&&live_)Fail("TERR-03 flora not fully retired");
        char line[384];
        std::snprintf(line,sizeof(line),"terr03_publish enabled=%u demand_m=%.1f pages=%zu admitted=%zu retired=%zu routes=%llu publish_ms=%llu\r\n",
            unsigned(enabled),double(reach),pages_.size(),delta.admitted,delta.retired,
            static_cast<unsigned long long>(live_),static_cast<unsigned long long>(GetTickCount64()-start));
        DiagnosticLine(line);
    }
};
}
