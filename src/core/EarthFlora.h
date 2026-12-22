#pragma once
#include "EarthAtlas.h"

namespace OASIS {
// Only inferred vegetation. Named crops and surveyed clearances are applied
// separately. IDs 1..31 remain reserved for the observed land-use palette.
struct GroundFlora {
    float density{},height{};
    unsigned tint{};
};
inline GroundFlora NativeFlora(const EarthSample& s,unsigned climate,float grove){
    if(!s.Grass()||s.Regional()||s.land!=EarthCover::None||climate==30)return {};
    const bool dry=climate==4||climate==5;
    const bool semi=climate==6||climate==7;
    const float clump=std::clamp(grove,0.f,1.f);
    const auto stand=[&](float density,float lo,float hi,unsigned biome){
        return GroundFlora{std::clamp(density,0.f,1.f),std::lerp(lo,hi,clump),32u+biome};
    };
    // Floodplain grasses have wet roots. Water itself has no terrestrial stand.
    if(s.biome==9)return stand(.45f+.6f*clump,.33f,1.48f,9);
    if(s.biome==11||climate==29)return stand(.19f+.55f*clump,.045f,.18f,11);
    if(dry)return stand(.03f+.19f*clump,.06f,.26f,12);
    switch(s.biome){
    case 7:return stand(.72f+.37f*clump,.29f,1.43f,7);
    case 8:return stand(semi?.65f+.44f*clump:1.f,.19f,semi?.66f:1.02f,semi?7:8);
    case 10:return stand(.25f+.62f*clump,.09f,.42f,10);
    case 12:return stand(.24f+.53f*clump,.14f,.54f,12);
    case 6:return stand(.36f+.54f*clump,.075f,.34f,6);
    default:return stand(.5f+.5f*clump,.16f,.69f,s.biome);
    }
}
}
