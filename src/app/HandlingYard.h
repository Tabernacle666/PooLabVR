#pragma once
#include "SoilPatch.h"
#include "../core/EarthAtlas.h"
#include <string_view>

namespace OASIS::Yard {
using namespace Matter;
// Merge exactly four by four ownership tiles on the +Y face. The surrounding
// 14 m of island soil keep the working area clear of all transport boundaries.
constexpr double Span=128.,Mid=Span/2.,HalfPad=50.;
inline WorldPoint Centre(){
    static const WorldPoint centre=[]{
        const auto d=EarthGeo::Direction(45.51345,-73.5700);
        const auto snap=[&](double v){
            return std::round((Planet::Radius*v/d.y+Planet::Radius)/32.)*32.-Planet::Radius;
        };
        const WorldPoint p{snap(d.x),Planet::Radius,snap(d.z)};
        return p*(Planet::Radius/p.Length());
    }();
    return centre;
}
inline WorldPoint Up(){return Centre()*(1./Planet::Radius);}
inline WorldPoint East(){
    const auto d=Up();const WorldPoint v{d.y,-d.x,0.};
    return v*(1./v.Length());
}
inline WorldPoint North(){
    const auto e=East(),u=Up();
    return {e.y*u.z-e.z*u.y,e.z*u.x-e.x*u.z,e.x*u.y-e.y*u.x};
}
inline WorldPoint Point(double x,double z){
    const auto p=Centre()+East()*x+North()*z;
    return p*(Planet::Radius/p.Length());
}
}
