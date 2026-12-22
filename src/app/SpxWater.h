#pragma once
#include "SpxDynamics.h"
#include "EarthSoilAdmission.h"
#include "PlanetSurface.h"
#include "OceanDepth.h"

namespace OASIS::VehicleLab {
// Use the same surveyed depth as the soil. The hull sits on the very same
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
    if(geo.Lake()&&ActivePlanetSoil)
        if(auto local=ActivePlanetSoil->LakeColumn(p))return {local->first,local->second};
    const double depth=geo.Depth();
    const auto hit=surface.RadialContact(p);
    const double top=hit?surface.body.Altitude(*hit):geo.height;
    if(geo.NativeWater()){
        // The supporting triangles already include bathymetry. At sea level
        // keep the waterline flat across slopes, including the surf zone.
        const double bed=hit?top:geo.height-depth;
        return {bed,(geo.wetBed||geo.Lake()||geo.height==0.f)?std::max(0.,double(geo.height)-bed):depth};
    }
    return {top-depth,depth};
}
}
