#pragma once
#include "SpxWater.h"
#include <optional>
#include <numbers>

namespace OASIS::VehicleLab {
// Relative coordinates. Keep the team route hull clearances, but always
// ask the planetary water column used by the running engine.
struct SpxBerth {
    WorldPoint radial,course;
    static constexpr double reach=100.,retain=115.,clearance=.65;
    static bool Open(const EarthSample& s){
        return s.Water()&&s.body!=WaterBody::Wetland&&s.body!=WaterBody::River&&
               !s.riverAxis&&s.Depth()>=clearance;
    }
    static WorldPoint Unit(WorldPoint v){return v*(1./v.Length());}
    static WorldPoint Across(WorldPoint a,WorldPoint b){
        return Unit({a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x});
    }
    bool Fits(const PlanetSurface& surface,WorldPoint head)const{
        const auto& body=surface.body;
        if(!Open(ActiveEarthAtlas->At(radial)))return false;
        const auto water=SpxColumn(surface,body.center+radial);
        if(water.depth<clearance||(head-body.center-Unit(radial)*(Planet::Radius+water.bed+water.depth)).Length()>reach)return false;
        const auto side=Across(course,radial);
        for(double z:{-1.18,0.,1.18,3.})for(double x:{-.54,.54}){
            const auto p=radial+course*z+side*x;
            if(!Open(ActiveEarthAtlas->At(p))||SpxColumn(surface,body.center+p).depth<clearance)return false;
        }
        // Require an open departure corridor, not a deep pocket in a ditch.
        for(double z=4.;z<=reach;z+=4.)
            if(!Open(ActiveEarthAtlas->At(radial+course*z)))return false;
        return true;
    }
};
// Spread the route team's 24 directions over successive simulation ticks.
// Stop probing on success and while stationary. No world-sized spawn list.
class SpxSearch {
    WorldPoint start{},p{},east{},north{};
    unsigned ray=24;
public:
    void Reset(){start={};ray=24;}
    std::optional<SpxBerth> Next(const PlanetSurface& surface,WorldPoint head){
        using B=SpxBerth;
        const auto delta=head-surface.body.center;
        if((delta-start).Length()>=4.){
            start=delta;ray=24;
            p=B::Unit(delta)*Planet::Radius;
            const auto ground=ActiveEarthAtlas->At(p);
            if(ground.Water()||std::abs(surface.body.Altitude(head)-ground.height)>B::reach)return {};
            east=EarthGeo::LongitudeEast(EarthGeo::Geographic(p).lon);
            north=B::Across(east,p);ray=0;
        }
        if(ray>=24)return {};
        const double angle=(ray++*7%24)*std::numbers::pi/12.;
        const auto v=east*std::cos(angle)+north*std::sin(angle);
        for(double r=4.;r<=B::reach;r+=4.){
            if(!B::Open(ActiveEarthAtlas->At(p+v*r)))continue;
            double lo=r-4.,hi=r;
            for(int k=0;k<9;++k){
                const double mid=(lo+hi)*.5;
                if(B::Open(ActiveEarthAtlas->At(p+v*mid)))hi=mid;else lo=mid;
            }
            const B berth{B::Unit(p+v*(hi+1.45))*Planet::Radius,v};
            if(berth.Fits(surface,head)){ray=24;return berth;}
            break;
        }
        return {};
    }
};
}
