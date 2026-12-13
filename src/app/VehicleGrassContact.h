#pragma once
#include "ForestPopulation.h"
#include "VehicleGrassWheel.h"
#include "../forest/GrassTufts.h"
#include <array>
#include <memory>
#include <optional>
#include <unordered_map>

namespace OASIS {
// Independent wheel contact producer. State is published to the canonical MG2 population.
class VehicleGrassContact {
    std::shared_ptr<const Forest::Population> population_;
    Forest::Grass::Roots roots_;
    std::unordered_map<uint32_t,Forest::Grass::Crushed> states_;
    std::array<std::optional<VehicleLab::GrassWheel>,5> previous_{};
    template<class Hit,class Touch> void Sweep(const TerritorialCatalog& territory,const VehicleLab::GrassWheel& a,
                                    const VehicleLab::GrassWheel& b,Hit&& hit,Touch&& touch){
        const auto domain=territory.Domain();const float r=b.halfWidth;
        const double x0=std::min(a.center.x,b.center.x)-r,x1=std::max(a.center.x,b.center.x)+r;
        const double z0=std::min(a.center.z,b.center.z)-r,z1=std::max(a.center.z,b.center.z)+r;
        if(x1<domain.left||x0>=domain.right||z1<domain.front||z0>=domain.back)return;
        const auto axis=[](double p,double origin){return int(std::clamp(std::floor((p-origin)/TerritorialTileMeters),0.,double(TerritorialCatalog::CellsPerSide-1)));};
        for(int z=axis(z0,domain.front);z<=axis(z1,domain.front);++z)
            for(int x=axis(x0,domain.left);x<=axis(x1,domain.left);++x){
                const uint32_t id=Forest::ContinentalGrassId({x,z});
                const auto* stand=Forest::FindContinentalInstance(*population_,id);
                if(!stand||stand->species!=14u)continue;
                const float c=std::cos(stand->yaw),s=std::sin(stand->yaw);
                const auto local=[&](XMFLOAT3 p){
                    const float dx=p.x-stand->x,dz=p.z-stand->z;
                    return Forest::Grass::Point{(c*dx-s*dz)/stand->scale,(s*dx+c*dz)/stand->scale};
                };
                if(!population_->crushedGrass.contains(id))states_.erase(id);
                auto& bits=states_[id];
                const auto from=local(a.center),to=local(b.center);
                const Forest::Grass::Point heading{c*b.heading.x-s*b.heading.z,s*b.heading.x+c*b.heading.z};
                bool touched=false;
                roots_.Sweep(from,to,r/stand->scale,bits,[&](unsigned tuft){
                    if(!hit(id,uint16_t(tuft),Forest::Grass::Direction(from,to,heading)))bits.reset(tuft);
                },&touched);
                if(touched)touch(id);
                if(bits.none())states_.erase(id);
            }
    }
public:
    explicit VehicleGrassContact(std::shared_ptr<const Forest::Population> population):population_(std::move(population)){}
    // Call at relocation/teleport; do not connect the old and new sites.
    void ResetSweeps(){for(auto& p:previous_)p.reset();}
    void ClearMarks(){states_.clear();ResetSweeps();}
    void PruneMarks(){
        if(!population_)return;
        for(auto it=states_.begin();it!=states_.end();)
            if(!population_->crushedGrass.contains(it->first))it=states_.erase(it);else ++it;
    }
    // Consumer must accept all newly contacted identities into its mutation
    // queue, independently of GPU publication. Never wait on a fence here.
    template<class Hit,class Touch> void Tick(const TerritorialCatalog& territory,
                   const std::array<VehicleLab::GrassWheel,5>& wheels,Hit&& hit,Touch&& touch){
        if(!population_||!territory.Ready())return;
        for(unsigned i=0;i<wheels.size();++i){
            const auto& b=wheels[i];
            if(!b.touching||!std::isfinite(b.center.x)||!std::isfinite(b.center.z)||
               !std::isfinite(b.halfWidth)||b.halfWidth<=0.f){previous_[i].reset();continue;}
            const bool continuous=previous_[i]&&previous_[i]->relocation==b.relocation;
            const auto a=continuous?*previous_[i]:b;
            if(!continuous||a.center.x!=b.center.x||a.center.z!=b.center.z)Sweep(territory,a,b,hit,touch);
            previous_[i]=b;
        }
    }
};
}
