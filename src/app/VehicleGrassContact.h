#pragma once
#include "ForestPopulation.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <optional>

namespace OASIS {
// Approximate contact of the two existing ground vehicles. No wheel or
// vehicle physics change. The smallest currently mutable grass unit is
// a complete 10 m cell; do not rotate a cell (its roots are spread out).
class VehicleGrassContact {
    std::shared_ptr<const Forest::Population> population_;
    std::array<std::optional<XMFLOAT3>,2> previous_{};
    // Slot order matches BetaVehicleManager: Big Red, then bike.
    static constexpr std::array<float,2> Radius{1.15f,.85f};
    static constexpr float CrushedHeight=.10f,SampleDistance=.20f;
    // A jump/reposition is not a driving trace across the intervening world.
    static constexpr float MaxSweep=15.f;

    // Segment versus cell extended by the approximate footprint radius.
    // The square expansion is intentionally conservative at corners.
    static bool Intersects(XMFLOAT3 a,XMFLOAT3 b,const TerritorialCatalog::Rect& cell,float radius){
        double enter=0.,exit=1.;
        const double av[]{a.x,a.z},bv[]{b.x,b.z};
        const double lo[]{cell.left-radius,cell.front-radius},hi[]{cell.right+radius,cell.back+radius};
        for(unsigned axis=0;axis<2u;++axis){
            const double delta=bv[axis]-av[axis];
            if(std::abs(delta)<1.e-8){if(av[axis]<lo[axis]||av[axis]>hi[axis])return false;continue;}
            double t0=(lo[axis]-av[axis])/delta,t1=(hi[axis]-av[axis])/delta;
            if(t0>t1)std::swap(t0,t1);
            enter=std::max(enter,t0);exit=std::min(exit,t1);
            if(enter>exit)return false;
        }
        return true;
    }
    bool Sweep(Graphics& graphics,const TerritorialCatalog& territory,XMFLOAT3 a,XMFLOAT3 b,float radius){
        const auto domain=territory.Domain();
        const double x0=std::min(a.x,b.x)-radius,x1=std::max(a.x,b.x)+radius;
        const double z0=std::min(a.z,b.z)-radius,z1=std::max(a.z,b.z)+radius;
        if(x1<domain.left||x0>=domain.right||z1<domain.front||z0>=domain.back)return true;
        const auto axis=[](double p,double origin){
            return int(std::clamp(std::floor((p-origin)/TerritorialTileMeters),0.,
                double(TerritorialCatalog::CellsPerSide-1)));
        };
        bool complete=true;
        for(int z=axis(z0,domain.front);z<=axis(z1,domain.front);++z)
            for(int x=axis(x0,domain.left);x<=axis(x1,domain.left);++x){
                const TerritorialCatalog::Cell cell{x,z};
                if(!Intersects(a,b,territory.Bounds(cell),radius))continue;
                const uint32_t id=Forest::ContinentalGrassId(cell);
                if(population_->crushedGrass.contains(id))continue;
                // Missing grass (water, building exclusion) stays missing.
                const auto* plant=Forest::FindContinentalInstance(*population_,id);
                if(!plant||plant->species!=14u)continue;
                if(!graphics.CrushContinentalGrass(id,CrushedHeight))complete=false;
            }
        return complete;
    }
public:
    explicit VehicleGrassContact(std::shared_ptr<const Forest::Population> population):population_(std::move(population)){}
    void Tick(Graphics& graphics,const BuildingCampus& campus,const std::array<XMFLOAT3,2>& centers){
        if(!population_||!campus.Territory().Ready())return;
        for(unsigned i=0;i<centers.size();++i){
            const auto b=centers[i];
            if(!std::isfinite(b.x)||!std::isfinite(b.z)){previous_[i].reset();continue;}
            auto a=previous_[i].value_or(b);
            const float travel=std::hypot(b.x-a.x,b.z-a.z);
            if(previous_[i]&&travel<SampleDistance)continue;
            if(travel>MaxSweep)a=b;
            if(Sweep(graphics,campus.Territory(),a,b,Radius[i]))previous_[i]=b;
        }
    }
};
}
