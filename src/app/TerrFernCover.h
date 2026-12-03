#pragma once
#include "BuildingCampus.h"
#include "OrganicForest.h"
#include <map>
#include <algorithm>
#include <cmath>
namespace OASIS {
// A fern page is a shared collective MG2 source, not 256 plant instances.
// Only protected-site boundary pages fall back to per-cell patches.
class TerrFernCover {
    using Page=TerritorialCatalog::Page;
    using Cell=TerritorialCatalog::Cell;
    std::optional<FernCoverSources> sources_;
    std::map<Page,unsigned> resident_;
    std::vector<Page> wanted_,pendingAdmit_,pendingEvict_;
    XMFLOAT3 plannedViewer_{};
    float plannedReach_{-1.f};
    unsigned plannedDensity_{};
    uint64_t live_{},lastLog_{};
    static constexpr unsigned MaxLayers=4u;
    static uint64_t Id(Cell c,unsigned layer){return TerritorialCatalog::Identity(TerritorialProducer::Fern,c,layer);}
    static Cell First(Page p){return {p.x*TerritorialCatalog::PageCells,p.z*TerritorialCatalog::PageCells};}
    static XMFLOAT3 Center(const TerritorialCatalog& cat,Cell c){
        const auto b=cat.Bounds(c);auto p=cat.Position(c,0x4645524eu);
        p.x=float((b.left+b.right)*.5);p.z=float((b.front+b.back)*.5);return p;
    }
    void Publish(WorldRegistry& world,const BuildingCampus& building,Page p,unsigned density){
        const auto& cat=building.Territory();
        const auto first=First(p);
        const auto b=cat.Bounds(p);
        auto center=Center(cat,first);
        center.x=float((b.left+b.right)*.5);center.z=float((b.front+b.back)*.5);
        const unsigned v=TerritorialCatalog::Seed(first,0x4645524eu)%4u;
        std::vector<WorldRegistry::Change> changes;
        std::vector<uint64_t> removed,ids;
        std::vector<WorldObject> added;
        const auto write=[&](Cell c,unsigned layer,WorldObject part,XMFLOAT3 pos){
            part.current=part.previous=Pose{pos,{0.f,0.f,0.f,1.f}};
            const auto id=Id(c,layer);
            if(world.RenderId(id)==Invalid){added.push_back(part);ids.push_back(id);}
            else if(!world.Matches(id,part))changes.push_back({id,part});
        };
        // Reuse the four baked density cuts in independent deterministic
        // layers. At 100% layer zero is exactly the previous scene; above
        // 100% additional rosettes, not bigger leaves or a display multiplier.
        for(unsigned layer=0;layer<MaxLayers;++layer){
            const unsigned amount=density>layer*4u?std::min(4u,density-layer*4u):0u;
            const unsigned variant=(v+layer)%4u;
            const bool whole=amount&&building.AllowsTree(center,sources_->page[variant][amount-1u].boundRadius);
            TerritorialCatalog::Visit(p,[&](Cell c){
                if(amount&&whole&&c==first){write(c,layer,sources_->page[variant][amount-1u],center);return;}
                if(amount&&!whole){
                    const unsigned cv=(variant+unsigned(c.x-first.x)+3u*unsigned(c.z-first.z))%4u;
                    const auto& part=sources_->cell[cv][amount-1u];
                    const auto pos=Center(cat,c);
                    if(building.AllowsTree(pos,part.boundRadius)){write(c,layer,part,pos);return;}
                }
                const auto id=Id(c,layer);
                if(world.RenderId(id)!=Invalid)removed.push_back(id);
            });
        }
        if(!changes.empty()||!removed.empty()||!added.empty())
            world.ApplyBatch(changes,removed,added,ids,{},true);
        if(removed.size()>live_)Fail("CANOPY fern route accounting");
        live_=live_-removed.size()+added.size();
        if(density)resident_.insert_or_assign(p,density);else resident_.erase(p);
    }
public:
    void Prepare(SceneData& scene){sources_=BuildFernCoverSources(scene);}
    uint64_t Routes()const noexcept{return live_;}
    void Update(WorldRegistry& world,const BuildingCampus& building,XMFLOAT3 viewer,float reach,float density){
        if(!sources_)return;
        const auto& cat=building.Territory();
        const unsigned level=unsigned(std::clamp(std::lround(density*4.f),0l,long(MaxLayers*4u)));
        reach=level?std::max(0.f,reach):0.f;
        const bool replan=reach!=plannedReach_||level!=plannedDensity_||
            std::hypot(viewer.x-plannedViewer_.x,viewer.z-plannedViewer_.z)>=10.f;
        if(replan){
            plannedReach_=reach;plannedDensity_=level;plannedViewer_=viewer;
            wanted_=reach>0.f?cat.Intersecting({viewer.x-reach,viewer.z-reach,viewer.x+reach,viewer.z+reach}):std::vector<Page>{};
            std::sort(wanted_.begin(),wanted_.end());
            pendingAdmit_.clear();pendingEvict_.clear();
            for(const auto p:wanted_){
                const auto at=resident_.find(p);
                if(at==resident_.end()||at->second!=level)pendingAdmit_.push_back(p);
            }
            for(const auto& [p,old]:resident_)
                if(!std::binary_search(wanted_.begin(),wanted_.end(),p))pendingEvict_.push_back(p);
            const auto dist=[&](Page p){const auto b=cat.Bounds(p);return std::hypot((b.left+b.right)*.5-viewer.x,(b.front+b.back)*.5-viewer.z);};
            std::sort(pendingAdmit_.begin(),pendingAdmit_.end(),[&](Page a,Page b){return dist(a)>dist(b);});
            std::sort(pendingEvict_.begin(),pendingEvict_.end(),[&](Page a,Page b){return dist(a)<dist(b);});
        }
        // Shared collective pages limit both route count and publication
        // pressure. No per-frame geometry generation, no new GPU pipeline.
        unsigned work=0;
        constexpr unsigned Budget=4u;
        if(!pendingAdmit_.empty()){
            const auto p=pendingAdmit_.back();pendingAdmit_.pop_back();Publish(world,building,p,level);++work;
        }
        if(!pendingEvict_.empty()){
            const auto p=pendingEvict_.back();pendingEvict_.pop_back();Publish(world,building,p,0u);++work;
        }
        while(work<Budget&&!pendingAdmit_.empty()){
            const auto p=pendingAdmit_.back();pendingAdmit_.pop_back();Publish(world,building,p,level);++work;
        }
        while(work<Budget&&!pendingEvict_.empty()){
            const auto p=pendingEvict_.back();pendingEvict_.pop_back();Publish(world,building,p,0u);++work;
        }
        const auto now=GetTickCount64();
        if((work||replan)&&now-lastLog_>=1000u){
            lastLog_=now;char line[256];
            std::snprintf(line,sizeof(line),"canopy03 fern reach=%.1f density=%u pages=%zu routes=%llu pending=%zu/%zu\r\n",
                double(reach),level*25u,resident_.size(),static_cast<unsigned long long>(live_),pendingAdmit_.size(),pendingEvict_.size());
            DiagnosticLine(line);
        }
    }
};

}
