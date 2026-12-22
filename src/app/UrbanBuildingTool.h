#pragma once
#include "BuildingCampus.h"
#include "ServiceDrops.h"
#include "XR.h"
#include "ForestPopulation.h"
#include "OrganicForest.h"
namespace OASIS {
// Use the currently resident tree stock, not an additional forest or a
// speculative geometric cap. The native recipe's roots/crown determine
// whether a lot is already occupied by a tree.
class UrbanTreeContact {
    std::array<float,ContinentalTreeModels> radius_{};
public:
    explicit UrbanTreeContact(const SceneData& scene){
        for(size_t i=0;i<std::min(radius_.size(),scene.canopy.assemblies.size());++i)
            for(const auto& p:scene.canopy.assemblies[i].placements)for(const auto& e:{p.root,p.tip})
                radius_[i]=std::max(radius_[i],std::hypot(e.x,e.z)+std::max(p.radius0,p.radius1));
    }
    // Fail closed until all pages that could reach the span are known.
    bool SurveyDrops(const SceneData& scene,const Drops::Building& b,std::vector<Drops::Crown>& trees,
                     std::vector<GpuTileKey>& missing)const{
        if(!scene.forestPopulation)return true;
        const auto& forest=*scene.forestPopulation;
        const auto center=b.Center();
        const double reach=Drops::Reach+std::hypot(b.width,b.depth)*.5+1.;
        const double margin=*std::max_element(radius_.begin(),radius_.end())*3.;
        for(const auto key:forest.stock.Request(center,reach+margin)){
            const auto page=forest.pages.find(key);
            if(page==forest.pages.end()){missing.push_back(key);return false;}
            for(const auto& plant:page->second.plants){
                if(plant.species>=radius_.size())continue;
                const auto root=page->second.origin+WorldPoint{plant.x,plant.y,plant.z};
                const double radius=radius_[plant.species]*plant.scale;
                if(Drops::Flat(root-center)<=reach+radius)trees.push_back({root,radius});
            }
        }
        return true;
    }
    bool Clear(const SceneData& scene,const UrbanPlacement& p)const{
        if(!scene.forestPopulation)return true;
        const auto& forest=*scene.forestPopulation;
        const auto& r=Buildings::Urban::Get(p.recipe);
        const auto corners=UrbanCorners(p.origin,p.yaw,r.width,r.depth);
        const auto center=Scale(Add(corners[0],corners[2]),.5f);
        const float c=std::cos(p.yaw),s=std::sin(p.yaw);
        const float maxRadius=*std::max_element(radius_.begin(),radius_.end())*3.f;
        for(const auto key:forest.stock.Request({center.x,center.y,center.z},std::hypot(r.width,r.depth)*.5f+maxRadius)){
            const auto page=forest.pages.find(key);
            if(page==forest.pages.end())return false;
            for(const auto& plant:page->second.plants){
                if(plant.species>=radius_.size())continue;
                const auto root=page->second.origin+WorldPoint{plant.x,plant.y,plant.z};
                const float x=float(root.x)-p.origin.x,z=float(root.z)-p.origin.z;
                const float u=c*x-s*z,v=s*x+c*z;
                if(std::hypot(u-std::clamp(u,0.f,r.width),v-std::clamp(v,0.f,r.depth))<radius_[plant.species]*plant.scale)return false;
            }
        }
        return true;
    }
};

// The right controller points at the ground. Shallow aiming remains usable
// seated: use a distance that clears the selected building's full envelope.
inline bool UpdateUrbanBuildingTool(XRFrame& frame,BuildingCampus& campus,WorldRegistry& world,uint32_t recipe,bool live,const SceneData& scene,const UrbanTreeContact& trees){
    if(frame.rightTool!=RightHandTool::Urban)return false;
    auto& shot=frame.shotHands[1];
    const auto& r=Buildings::Urban::Get(recipe);
    if(!shot.aim.tracked)return false;
    const auto aim=shot.aim.pose;
    auto f=Unit(TransformDirection({0,0,1},Matrix(aim)));
    const float horizontal=std::hypot(f.x,f.z);
    if(horizontal<.01f)return false;
    const auto forward=XMFLOAT3{f.x/horizontal,0,f.z/horizontal};
    const float minimum=std::hypot(r.width,r.depth)*.5f+3.f;
    const auto under=campus.GroundHeight(aim.p);
    if(!under)return false;
    float reach=minimum+8.f;
    if(f.y<-.025f)reach=std::clamp((aim.p.y-*under)*horizontal/-f.y,minimum,minimum+80.f);
    const auto center=Add(aim.p,Scale(forward,reach));
    float yaw=std::round(std::atan2(forward.x,forward.z)/XM_PIDIV2)*XM_PIDIV2;
    const float c=std::cos(yaw),s=std::sin(yaw);
    UrbanPlacement placement{recipe,0,{center.x-c*r.width*.5f-s*r.depth*.5f,center.y,
        center.z+s*r.width*.5f-c*r.depth*.5f},yaw};
    auto corners=UrbanCorners(placement.origin,yaw,r.width,r.depth);
    float lo=1.e20f,hi=-1.e20f;
    for(auto& q:corners){
        const auto h=campus.GroundHeight(q);
        if(!h)return false;
        lo=std::min(lo,*h);hi=std::max(hi,*h);
        q.y=*h+.04f;
    }
    placement.origin.y=hi;
    // The building slab sits on the highest corner and its thickness covers
    // ordinary tangent curvature. Decline a genuinely sloped foundation.
    const bool allowed=hi-lo<=.15f&&campus.CanPlaceUrban(placement,frame.input.head.p)&&trees.Clear(scene,placement);
    frame.urbanFootprint=corners;frame.urbanFootprintValid=allowed;
    frame.orbit.urbanMeta.z=allowed?1u:0u;
    const bool placed=shot.fired&&live&&allowed&&campus.CreateUrban(world,placement,frame.input.head.p);
    // A building trigger is consumed at source; it must never launch SCORIA.
    shot.fired=false;
    return placed;
}
}
