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
    const auto hit=surface.RadialContact(p);
    double top=hit?surface.body.Altitude(*hit):geo.height;
    if(geo.Lake()||MarineSurvey::seabed(geo)){
        if(ActivePlanetSoil)if(auto floor=ActivePlanetSoil->Floor(p))top=surface.body.Altitude(*floor);
        return {top,std::max(0.,geo.WaterLevel()-top)};
    }
    const double depth=geo.Regional()?geo.waterDepth:(geo.Water()?EarthFilmDepth():0.f);
    return {top-depth,depth};
}
}
