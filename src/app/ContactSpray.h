#pragma once
#include "SoilPatch.h"

namespace OASIS::Matter {
// Keep in sync with SoilSprayVS. Flight carries volume, the extra samples
// simply show the work done at a contact. They never enter SoilMobility.
enum SprayEffect : unsigned { Flight=0, Wisp, Crown, Ripple, Sheet, Dust, Pebble, Chips, Clod };

inline SoilHistory ExposedMatter(const SoilPatch& bed,const SoilColumn& c,double depth){
    SoilHistory h{};
    if(depth>.001)h.waterFraction=1.;
    else if(bed.RootSupports(c)&&c.cover!=SoilCover::Bare){
        h.grassFraction=c.cover==SoilCover::Grass;
        h.mossFraction=c.cover==SoilCover::Moss;
    }else h=SoilPatch::ActiveHistory(c);
    return h;
}

// A single pending sample per contact. Physics may run multiple times
// before the shared world is published. Never replay a stale wheel at rest.
struct SprayContact {
    Tangent2 point{},direction{};
    SoilHistory material{};
    double speed{},depth{},wait{},wakeWait{};
    bool pending{},wake{},immersed{};
    void Sample(const SoilPatch& bed,const SoilColumn& c,Tangent2 p,Tangent2 travel,
                double roadSpeed,double load,double water,double dt){
        wait-=dt;wakeWait-=dt;
        const bool entering=!immersed&&water>.002&&load>1.;
        immersed=water>.001&&load>1.;
        if(wait>0.&&!entering)return;
        const double magnitude=std::hypot(travel.x,travel.y);
        const double speedMps=std::max({magnitude,roadSpeed,
                                        entering?std::min(2.,.6+water*6.):0.});
        if(speedMps<.32||dt<=0.||(water<=.001&&c.thicknessM<=0.)||load<=1.)return;
        const double inv=1./std::max(.001,magnitude);
        point=p;direction={travel.x*inv,travel.y*inv};speed=speedMps;
        material=ExposedMatter(bed,c,water);depth=water;
        pending=true;
        wait=std::clamp(wait,-dt,0.)+1./std::clamp(4.+speedMps*1.5,5.,22.);
        if(water<=.001)wake=false;
        else if(wakeWait<=0.||entering){
            wake=true;wakeWait=std::clamp(.42/speedMps,.095,.32);
        }
    }
};
}
