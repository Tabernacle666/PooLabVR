#pragma once
#include "EarthAtlas.h"

namespace OASIS::MontrealParking {
inline bool startHere{};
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
