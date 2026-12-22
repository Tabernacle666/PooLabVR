#pragma once
#include "WorldCoordinates.h"
#include <algorithm>
namespace OASIS {
// Coordinates relative to the planet centre. The entire line of sight must
// cross solid Earth even allowing for deep trenches and the vehicle bounds.
// Do not use a viewer-distance cutoff or change the MG2 error budget.
inline bool PlanetOccludes(WorldPoint eye,WorldPoint target){
    constexpr double core=Planet::Radius-20000.;
    const auto dot=[](WorldPoint a,WorldPoint b){return a.x*b.x+a.y*b.y+a.z*b.z;};
    const auto delta=target-eye;
    const double d2=dot(delta,delta);
    if(d2==0.||dot(eye,eye)<core*core)return false;
    const auto nearest=eye+delta*std::clamp(-dot(eye,delta)/d2,0.,1.);
    return dot(nearest,nearest)<core*core;
}
}
