#pragma once
#include "../core/WorldCoordinates.h"
#include "../core/EarthAtlas.h"
#include "../core/PlanetReception.h"
#include "BotanicalVariation.h"
#include "../core/OceanDepth.h"

namespace OASIS {
// MOTEUR's geographic test profile. The same signed coastal field feeds the
// native soil vertices and botanical roots, independently of the current eye,
// chart, residency or LOD. Positive values are on the water side.
struct OceanGeography {
    static float Depth(float coast){return EarthFreeRoam()?(coast>100.f?coast-100.f:coast>0.f?EarthFilmDepth():0.f):OceanDepth(coast);}
    // Positive values retain the water sign. Only ocean vertices carry
    // optical depth, biased by 100 so missing coverage keeps the old tint.
    static float EarthCoast(EarthSample geo,WorldPoint relative){
        if(geo.wetBed)return -100.f; // The pool supplies its own surface.
        // Optical channel encodes inferred depth in units of the lake
        // bank slope. The stream bed can be steeper than the lake bed.
        if(geo.Lake())return 100.f+geo.Depth();
        if(geo.Regional())return geo.Water()?geo.waterDepth/.28f:geo.bank;
        if(!geo.Water())return -100.f;
        if(geo.inferredLake||geo.waterDepth>0.f)return 100.f+geo.waterDepth;
        if(geo.biome!=0)return 100.f;
        return 100.f+ActiveEarthAtlas->OceanDepthAt(EarthGeo::Geographic(relative)).value_or(0.f);
    }
    static float Coast(WorldPoint relative){
        if(EarthFreeRoam()){
            const auto geo=ActiveEarthAtlas->At(relative);
            if(geo.wetBed)return -100.f;
            if(geo.inferredLake)return 100.f+geo.Depth();
            return geo.Regional()?geo.bank:geo.Water()?100.f:-100.f;
        }
        if(FirstPlanetReception)return -1.f;
        using BotanicalVariation::Field;
        constexpr unsigned seed=666;
        const auto layer=[&](float period){
            const float x=float(relative.x),y=float(relative.y),z=float(relative.z);
            const float n=(Field(x,y,period,seed)+Field(y,z,period,seed+1)+Field(z,x,period,seed+2))/3.f;
            // Each smoothstep derivative is <= 1.5. Dividing by three
            // bounds the spatial gradient of a layer at less than one.
            return (n-.5f)*(period/3.f);
        };
        constexpr float base=float(Planet::Radius*.5);
        return (layer(base)+layer(base*.25f)+layer(base*.0625f))/3.f;
    }
};
}
