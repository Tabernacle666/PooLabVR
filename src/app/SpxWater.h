#pragma once
#include "SpxDynamics.h"
#include "EarthSoilAdmission.h"
#include "PlanetSurface.h"
#include "OceanDepth.h"

namespace OASIS::VehicleLab {
// Depth is independent of the wheel film. The hull sits on the very same
// displaced triangles as the beach, even near a steep shore.
inline SpxDynamics::Sample SpxColumn(const PlanetSurface& surface,WorldPoint p){
    if(ActivePlanetSoil)if(const auto* region=ActivePlanetSoil->Flowing()){
        const auto& river=*region->river;
        if((p-region->Position(river.center,river.datum)).Length()<EarthSoilAdmission::Side){
            const auto uv=region->Local(p);
            const auto loc=river.Coordinates(uv);
            if(RiverChart::Approach(loc))return {region->Ground(uv),0.};
            if(river.flow.Contains(loc)){
                const auto& c=river.flow.At(loc);
                return {river.datum+c.floor,c.water};
            }
        }
    }
    const auto geo=ActiveEarthAtlas->At(p-surface.body.center);
    const double depth=geo.Regional()?geo.waterDepth:(geo.Water()?EarthFilmDepth():0.f);
    const auto hit=surface.RadialContact(p);
    const double top=hit?surface.body.Altitude(*hit):geo.height;
    // The survey stores displaced bed heights, not a water film on a road.
    if(geo.waterDepth>0&&MarineSurvey::Find(p-surface.body.center))
        return {top,std::max(0.,-top)};
    return {top-depth,depth};
}
}
