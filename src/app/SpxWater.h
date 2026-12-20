#pragma once
#include "SpxDynamics.h"
#include "PlanetSurface.h"
#include "OceanDepth.h"

namespace OASIS::VehicleLab {
// Depth is independent of the wheel film. The hull sits on the very same
// displaced triangles as the beach, even near a steep shore.
inline SpxDynamics::Sample SpxColumn(const PlanetSurface& surface,WorldPoint p){
    const auto geo=ActiveEarthAtlas->At(p-surface.body.center);
    const double depth=geo.Regional()?geo.waterDepth:(geo.Water()?EarthFilmDepth():0.f);
    const auto hit=surface.RadialContact(p);
    const double top=hit?surface.body.Altitude(*hit):geo.height;
    return {top-depth,depth};
}
}
