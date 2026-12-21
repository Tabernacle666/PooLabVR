#pragma once
#include "CanadaDrive.h"
#include <optional>

namespace OASIS::Canada {
// Relative planetary coordinates. Only material and access matter, never
// a city name, a scripted trigger or the direction of the trip.
struct Berth { WorldPoint p,heading; };
inline bool Floatable(WorldPoint p){
    return ActiveEarthAtlas->At(p).Water()&&VehicleLab::SeaBed(p).depth>=.65;
}
inline bool Fits(const Berth& b){
    const auto side=Across(b.heading,b.p);
    for(double z:{-1.18,0.,1.18,3.})for(double x:{-.54,.54})
        if(!Floatable(b.p+b.heading*z+side*x))return false;
    return Floatable(b.p);
}
inline bool InReach(WorldPoint observer,const Berth& b){
    const auto sample=VehicleLab::SeaBed(b.p);
    return (observer-UnitVector(b.p)*(Planet::Radius+sample.bed+sample.depth)).Length()<=activation;
}
inline std::optional<Berth> EndBerth(WorldPoint observer,const Site& site){
    // Any road ending in navigable water gets a berth off its tip.
    if(site.end>=-activation&&site.Distance()<activation){
        const auto& path=Spine();
        const auto end=site.station<path.back().station*.5?0u:path.size()-1;
        const auto tip=path[end].p;
        const auto heading=UnitVector(tip-path[end?end-1:1].p);
        const Berth b{UnitVector(tip+heading*1.45)*Planet::Radius,heading};
        if(InReach(observer,b)&&Fits(b))return b;
    }
    return {};
}
inline std::optional<Berth> WaterNear(WorldPoint observer){
    const auto p=UnitVector(observer)*Planet::Radius;
    const auto site=At(p);
    if(auto b=EndBerth(observer,site))return b;
    // Start at the nearest dry edge, including the side of a bridge.
    // A swimmer in deep open water must not summon a second machine.
    const auto east=EarthGeo::LongitudeEast(-site.west);
    const auto north=Across(east,p);
    const bool wet=Floatable(p);
    std::optional<Berth> best;
    double limit=activation;
    for(int i=0;i<24;++i){
        const auto theta=double(i)*std::numbers::pi/12.;
        const auto v=east*std::cos(theta)+north*std::sin(theta);
        for(double r=4.;r<=std::min(104.,limit+6.);r+=4.){
            const auto target=p+v*r;
            if(!wet&&!ActiveEarthAtlas->At(target).Water())continue;
            if(Floatable(target)==wet)continue;
            double lo=r-4.,hi=r;
            for(int k=0;k<9;++k){
                const double mid=(lo+hi)*.5;
                if(Floatable(p+v*mid)==wet)lo=mid;else hi=mid;
            }
            const auto heading=wet?v*(-1.):v;
            const auto edge=p+v*(wet?hi:lo);
            const Berth b{UnitVector(edge+heading*1.45)*Planet::Radius,heading};
            const double distance=(p-b.p).Length();
            if(distance<=limit&&InReach(observer,b)&&Fits(b)){best=b;limit=distance;}
            break;
        }
    }
    return best;
}
struct Roadside {
    const Layby* machine{};
    const Layby* blower{};
    std::optional<Berth> boat;
    std::optional<WorldPoint> lastWater;
    static bool Close(WorldPoint p,WorldPoint q,double radius=activation){
        return (UnitVector(p)-UnitVector(q)).Length()*Planet::Radius<=radius;
    }
    void Update(WorldPoint p,bool keepBoat,bool keepMachine,bool attached){
        const auto s=At(p);
        if(!keepMachine&&machine&&!Close(p,machine->Stand(),155.))machine=nullptr;
        if(!attached&&blower&&!Close(p,blower->Stand(),155.))blower=nullptr;
        if(s.layby&&(p-UnitVector(s.layby->Stand())*(Planet::Radius+s.height)).Length()<=activation){
            if(s.layby->winter){if(!attached)blower=s.layby;}
            else if(!keepMachine)machine=s.layby;
        }
        if(keepBoat)return;
        if(boat&&Close(p,boat->p,115.)){
            // An earlier position along a bridge must not mask its landing.
            if(s.end>=-activation&&(!lastWater||(p-*lastWater).Length()>=4.)){
                lastWater=p;
                if(auto tip=EndBerth(p,s))boat=tip;
            }
            return;
        }
        boat.reset();
        // Probe after travel, never per eye, per render or per wheel.
        if(lastWater&&(p-*lastWater).Length()<4.)return;
        lastWater=p;
        boat=WaterNear(p);
    }
};
}
