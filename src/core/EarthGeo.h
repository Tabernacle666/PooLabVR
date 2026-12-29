#pragma once
#include "WorldCoordinates.h"
#include <cmath>
#include <numbers>

namespace OASIS {
// World axes are ENU at the centre of Montreal island: +X east, +Z north,
// +Y radial up. Keep the existing planet centre and all spatial page keys.
struct EarthGeo {
    static constexpr double SpawnLatitude=45.51,SpawnLongitude=-73.65;
    static constexpr double Rad=std::numbers::pi/180.;
    struct Coord {double lat,lon;};
    static WorldPoint East(){const auto l=SpawnLongitude*Rad;return {-std::sin(l),std::cos(l),0};}
    static WorldPoint North(){const auto l=SpawnLongitude*Rad,p=SpawnLatitude*Rad;return {-std::sin(p)*std::cos(l),-std::sin(p)*std::sin(l),std::cos(p)};}
    static WorldPoint Up(){const auto l=SpawnLongitude*Rad,p=SpawnLatitude*Rad;return {std::cos(p)*std::cos(l),std::cos(p)*std::sin(l),std::sin(p)};}
    static double Dot(WorldPoint a,WorldPoint b){return a.x*b.x+a.y*b.y+a.z*b.z;}
    static Coord Geographic(WorldPoint relative){
        const auto e=East()*relative.x+Up()*relative.y+North()*relative.z;
        return {std::atan2(e.z,std::hypot(e.x,e.y))/Rad,std::atan2(e.y,e.x)/Rad};
    }
    static WorldPoint LongitudeEast(double lon){
        const auto l=lon*Rad;const WorldPoint e{-std::sin(l),std::cos(l),0.};
        return {Dot(e,East()),Dot(e,Up()),Dot(e,North())};
    }
    static WorldPoint Direction(double lat,double lon){
        const auto p=lat*Rad,l=lon*Rad;const WorldPoint e{std::cos(p)*std::cos(l),std::cos(p)*std::sin(l),std::sin(p)};
        return {Dot(e,East()),Dot(e,Up()),Dot(e,North())};
    }
};
}
