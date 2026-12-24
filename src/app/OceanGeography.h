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
    static float Depth(float coast){return EarthFreeRoam()?(coast>0.f?EarthFilmDepth():0.f):OceanDepth(coast);}
    // Positive values retain the water sign. Only ocean vertices carry
    // optical depth, biased by 100 so missing coverage keeps the old tint.
    static float EarthCoast(EarthSample geo,WorldPoint relative){
        // Optical channel encodes inferred depth in units of the lake
        // bank slope. The stream bed can be steeper than the lake bed.
        // The atlas stores sea floor material separately from its water column.
        // Preserve the column as seen from dry land, before the eye enters it.
        // A solved edge root is shared by both faces. Encoding +100 here
        // would interpolate deep ocean across the dry half of the bank.
        if(geo.estuary){
            if(std::abs(geo.bank)<.05f)return 0.f;
            if(!MarineSurvey::enabled)return geo.bank;
        }
        if(MarineSurvey::seabed(geo))return 100.f+geo.waterDepth;
        if(geo.Lake())return std::min(40.f,geo.waterDepth/.28f);
        if(geo.Regional())return geo.Water()?geo.waterDepth/.28f:geo.bank;
        if(!geo.Water())return -100.f;
        if(geo.biome!=0)return 100.f;
        return 100.f+ActiveEarthAtlas->OceanDepthAt(EarthGeo::Geographic(relative)).value_or(0.f);
    }
    static float Coast(WorldPoint relative){
        if(EarthFreeRoam()){
            const auto geo=ActiveEarthAtlas->At(relative);
            // Only unresolved films require a second immersion offset. A
            // resolved lake or ocean triangle already describes the floor.
            if(geo.Lake()||MarineSurvey::seabed(geo))return -100.f;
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
