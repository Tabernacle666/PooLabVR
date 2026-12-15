#pragma once
#include "SoilSurface.h"
#include <numbers>

namespace OASIS::Matter {
struct MudParcel {
    std::uint64_t id{};
    Tangent2 p{}, velocity{};
    double height{}, vertical{}, volumeM3{};
    SoilHistory history{};
    double Radius()const {return std::cbrt(3.*volumeM3/(4.*std::numbers::pi));}
};

// Local reduced bulk-matter dynamics. No work for stable untouched soil.
class SoilMobility {
    SoilPatch& patch_;
    SoilSurface surface_;
    SoilMaterial material_;
    double density_,gravity_;
    std::uint64_t nextId_{1};
    std::vector<MudParcel> parcels_;
    std::set<SoilCellKey> active_;
    void Activate(SoilCellKey k) {
        active_.insert(k);
        for(const auto d:std::array<SoilCellKey,4>{{{1,0},{-1,0},{0,1},{0,-1}}})
            active_.insert({k.x+d.x,k.y+d.y});
    }
public:
    SoilMobility(SoilPatch& p,SoilMaterial m,double density=1600.,double gravity=9.81)
        :patch_(p),surface_(p,1),material_(m),density_(density),gravity_(gravity){}
    const auto& Parcels()const{return parcels_;}
    double AirVolume()const {
        double v=0.;for(const auto& p:parcels_)v+=p.volumeM3;return v;
    }
    size_t ActiveCells()const{return active_.size();}
    // One parcel aggregates the ejected material of one footprint substep.
    // Split swept material by dynamic pressure versus local shear resistance.
    // Remaining material is pushed along the ground, not duplicated as spray.
    void Move(const std::vector<SoilTransfer>& moves,Tangent2 exit,Tangent2 velocity,
              double slipSpeed,double strengthPa) {
        const double cell=patch_.CellSize(),area=cell*cell;
        const double pressure=.5*density_*slipSpeed*slipSpeed;
        const double airborne=pressure/(pressure+std::max(1.,strengthPa));
        const double launchHeight=surface_.Height(exit);
        double volume=0.,history=0.;
        for(const auto& m:moves){
            const auto lifted=patch_.Extract(m.from,m.depthM*airborne);
            const double v=lifted.thicknessM*area;
            volume+=v;history+=v*lifted.history.plasticTravelM;
            Activate(m.from);Activate(m.to);
        }
        std::vector<SoilTransfer> grounded;
        grounded.reserve(moves.size());
        for(const auto& m:moves)grounded.push_back({m.from,m.to,m.depthM*(1.-airborne)});
        patch_.Transfer(grounded);
        if(volume>0.) {
            MudParcel p{nextId_++,exit,velocity,launchHeight,.65*slipSpeed,volume,{history/volume}};
            p.height+=p.Radius();parcels_.push_back(p);
        }
    }
    void Push(const std::vector<SoilTransfer>& moves) {
        patch_.Transfer(moves);
        for(const auto& m:moves){Activate(m.from);Activate(m.to);}
    }
    void Step(double dt) {
        if(dt<=0.)return;
        const double cell=patch_.CellSize(),area=cell*cell;
        // Integrate ballistic clods, then deposit the exact carried volume
        // into the receiving material column on contact with the surface.
        for(auto it=parcels_.begin();it!=parcels_.end();){
            auto& p=*it;
            p.p.x+=p.velocity.x*dt;p.p.y+=p.velocity.y*dt;
            p.height+=p.vertical*dt-.5*gravity_*dt*dt;p.vertical-=gravity_*dt;
            if(p.height-p.Radius()<=surface_.Height(p.p)&&p.vertical<=0.){
                const auto k=patch_.Key(p.p);
                patch_.Deposit(k,{p.volumeM3/area,p.history});Activate(k);
                it=parcels_.erase(it);
            }else ++it;
        }
        // Four-neighbour gravity relaxation. A cohesive yield head plus
        // friction slope resists flow. A snapshot transaction shares the
        // available depth among competing downhill neighbours.
        auto work=std::exchange(active_,{});
        std::vector<SoilTransfer> transfers;
        for(const auto k:work){
            const auto source=patch_.Read(k);
            if(source.thicknessM<=0.)continue;
            const double a=std::exp(-source.history.plasticTravelM/material_.remouldingLengthM);
            const double c=std::lerp(material_.residualCohesionPa,material_.peakCohesionPa,a);
            const double friction=std::lerp(material_.residualFrictionTan,material_.peakFrictionTan,a);
            const double yieldHead=friction*cell+c/(density_*gravity_);
            for(const auto d:std::array<SoilCellKey,4>{{{1,0},{-1,0},{0,1},{0,-1}}}){
                const SoilCellKey n{k.x+d.x,k.y+d.y};
                const double excess=patch_.SurfaceDelta(k)-patch_.SurfaceDelta(n)-yieldHead;
                if(excess<=0.)continue;
                const double fraction=1.-std::exp(-dt*std::sqrt(gravity_*excess)/cell);
                const double depth=std::min(source.thicknessM,excess*.125*fraction);
                if(depth>0.){transfers.push_back({k,n,depth});Activate(k);Activate(n);}
            }
        }
        patch_.Transfer(transfers);
    }
};
} // namespace OASIS::Matter
