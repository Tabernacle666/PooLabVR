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
}
