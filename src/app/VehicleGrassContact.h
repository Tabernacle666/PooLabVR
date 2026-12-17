#pragma once
#include "ForestPopulation.h"
#include "VehicleGrassWheel.h"
#include "../forest/GrassTufts.h"
#include <array>
#include <memory>
#include <optional>
#include <map>

namespace OASIS {
// Independent wheel contact producer. State is published to the canonical MG2 population.
class VehicleGrassContact {
    std::shared_ptr<const Forest::Population> population_;
    Forest::Grass::Roots roots_;
    std::map<Forest::PlantAddress,Forest::Grass::Crushed> states_;
    std::array<std::optional<VehicleLab::GrassWheel>,5> previous_{};
    template<class Hit> void Sweep(const TerritorialCatalog& territory,const VehicleLab::GrassWheel& a,
                                    const VehicleLab::GrassWheel& b,Hit&& hit){
        const auto domain=territory.Domain();const float r=b.halfWidth;
        const auto& body=territory.Body();
        const auto first=a.Position()-body.center,last=b.Position()-body.center;
        // The tyre footprint can straddle two or three recipe orientations.
        // Query every intersecting chart. Only the canonical owner has a stand.
        const double margin=2.*((last-first).Length()+r+TerritorialTileMeters);
        for(int face=0;face<6;++face){
            const auto q=Forest::PlantStock::Local(last,face);
            if(q.y+margin<std::max(std::abs(q.x),std::abs(q.z)))continue;
            const auto start=Forest::PlantStock::Local(first,face)+body.center;
            const auto end=q+body.center;
            const double x0=std::min(start.x,end.x)-r,x1=std::max(start.x,end.x)+r;
            const double z0=std::min(start.z,end.z)-r,z1=std::max(start.z,end.z)+r;
            const auto axis=[](double p,double origin){return int(std::floor((p-origin)/TerritorialTileMeters));};
            for(int z=axis(z0,domain.front);z<=axis(z1,domain.front);++z)
                for(int x=axis(x0,domain.left);x<=axis(x1,domain.left);++x){
                    const uint32_t id=Forest::ContinentalGrassId(*population_,{x,z,face});
                    const auto* stand=Forest::FindContinentalInstance(*population_,id);
                    if(!stand||stand->species!=16u)continue;
                    const auto pose=population_->OrientationOf(*stand);
                    const auto root=population_->Position(*stand);
                    const auto local=[&](WorldPoint p){
                        return Forest::Grass::OnStand(float(p.x-root.x),float(p.y-root.y),float(p.z-root.z),pose,stand->scale);
                    };
                    const auto address=population_->handles.Address(id).value();
                    auto& bits=states_[address];
                    const auto from=local(a.Position()),to=local(b.Position());
                    const auto heading=Forest::Grass::OnStand(b.heading.x,b.heading.y,b.heading.z,pose,1.f);
                    roots_.Sweep(from,to,r/stand->scale,bits,[&](unsigned tuft){
                        if(!hit(id,uint16_t(tuft),Forest::Grass::Direction(from,to,heading)))bits.reset(tuft);
                    });
                    if(bits.none())states_.erase(address);
                }
        }
    }
public:
    explicit VehicleGrassContact(std::shared_ptr<const Forest::Population> population):population_(std::move(population)){}
    // Call at relocation/teleport; do not connect the old and new sites.
    void ResetSweeps(){for(auto& p:previous_)p.reset();}
    // Consumer must accept all newly contacted identities into its mutation
    // queue, independently of GPU publication. Never wait on a fence here.
    template<class Hit> void Tick(const TerritorialCatalog& territory,
                   const std::array<VehicleLab::GrassWheel,5>& wheels,Hit&& hit){
        if(!population_||!territory.Ready())return;
        for(unsigned i=0;i<wheels.size();++i){
            const auto& b=wheels[i];
            if(!b.touching||!std::isfinite(b.Position().Length())||
               !std::isfinite(b.halfWidth)||b.halfWidth<=0.f){previous_[i].reset();continue;}
            const bool continuous=previous_[i]&&previous_[i]->relocation==b.relocation;
            const auto a=continuous?*previous_[i]:b;
            if(!continuous||(a.Position()-b.Position()).Length()>0.)Sweep(territory,a,b,hit);
            previous_[i]=b;
        }
    }
};
}
