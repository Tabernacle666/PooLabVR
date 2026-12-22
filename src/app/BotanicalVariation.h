#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace OASIS::BotanicalVariation {
inline float Random(uint32_t n){
    n^=n>>16;n*=0x7feb352du;n^=n>>15;n*=0x846ca68bu;n^=n>>16;
    return float(n&0x00ffffffu)/16777215.f;
}
// Diagnostic mix: 1% conifers (split equally), 99% broadleaf.
// Both the original campus and territorial expansion use the same policy.
inline constexpr float ConiferShare=.01f;
inline unsigned TreeSpecies(float roll){
    return roll<ConiferShare*.5f?0u:roll<ConiferShare?1u:2u;
}
// Inverse CDF: a dense ordinary population and a thin, unquotaed upper tail.
inline float Tree(float u){
    constexpr std::array<float,7> p{0.f,.10f,.50f,.90f,.99f,.9975f,1.f};
    constexpr std::array<float,7> s{.35f,.65f,1.f,1.40f,2.f,2.80f,4.f};
    u=std::clamp(u,0.f,1.f);
    for(size_t i=1;i<p.size();++i)
        if(u<=p[i])return std::lerp(s[i-1],s[i],(u-p[i-1])/(p[i]-p[i-1]));
    return s.back();
}
inline float Plant(float u,float lo,float hi){
    // Keep median size, and ordinary cover, close to the authored baseline.
    const float t=Tree(u);
    return t<=1.f?std::lerp(lo,1.f,(t-.35f)/.65f):std::lerp(1.f,hi,(t-1.f)/3.f);
}
inline constexpr std::array<std::array<float,2>,5> Floor{{
    {.35f,2.f},{.35f,2.4f},{.40f,2.2f},{.40f,2.5f},{.50f,3.f}
}};
inline constexpr std::array<std::array<float,2>,5> Understory{{
    {.40f,2.2f},{.35f,2.4f},{.40f,1.9f},{.35f,2.f},{.35f,2.8f}
}};
// Smooth world-coordinate noise; rotated axes and domain warping prevent
// the sampling lattice from becoming a visible pattern. No quantized biomes.
inline float Field(float x,float z,float wavelength,uint32_t salt){
    const float u=(.819152f*x+.573576f*z)/wavelength;
    const float v=(-.573576f*x+.819152f*z)/wavelength;
    const int32_t ix=int32_t(std::floor(u)),iz=int32_t(std::floor(v));
    const float a=u-float(ix),b=v-float(iz);
    const float sx=a*a*(3.f-2.f*a),sz=b*b*(3.f-2.f*b);
    const auto sample=[&](int32_t i,int32_t j){
        return Random(uint32_t(i)*0x9e3779b9u^uint32_t(j)*0x85ebca6bu^salt);
    };
    return std::lerp(std::lerp(sample(ix,iz),sample(ix+1,iz),sx),
        std::lerp(sample(ix,iz+1),sample(ix+1,iz+1),sx),sz);
}
inline float ForestDensity(float x,float z){
    const float a=x+680.f*(Field(x,z,1300.f,0x57415258u)-.5f);
    const float b=z+680.f*(Field(x,z,1300.f,0x5741525au)-.5f);
    const float n=.60f*Field(a,b,1800.f,0x44454e31u)+
        .27f*Field(a,b,430.f,0x44454e32u)+.13f*Field(a,b,95.f,0x44454e33u);
    return std::clamp(.5f+2.6f*(n-.5f),0.f,1.f);
}
inline unsigned TreeForm(uint32_t cell,unsigned variants,float scale){
    uint32_t seed=cell^0x43414e4fu;
    seed^=seed>>16;seed*=0x7feb352du;seed^=seed>>15;
    seed*=0x846ca68bu;seed^=seed>>16;
    if(variants!=4u)return seed%variants;
    if(scale>2.f)return seed%2u?2u:0u; // old-growth morphology, not an enlarged sapling
    const unsigned roll=seed%100u;
    return roll<50u?0u:roll<65u?1u:roll<90u?2u:3u;
}
}
