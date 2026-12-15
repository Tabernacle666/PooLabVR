#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace OASIS::Paper {
// Two compartments reserved for the title and author. The raised cords,
// double rules, side ornaments and the remaining fleurons survive.
inline bool ReservedStampPanel(float x,float y){
    return std::abs(x)<.0145f&&
        ((y>.0445f&&y<.0775f)||(y>.0035f&&y<.0375f));
}
inline float Smooth(float a,float b,float x){
    const float t=std::clamp((x-a)/(b-a),0.f,1.f);return t*t*(3.f-2.f*t);
}
inline float GrainHash(int x,int y,uint32_t seed){
    uint32_t h=uint32_t(x)*0x9e3779b9u^uint32_t(y)*0x85ebca6bu^seed;
    h^=h>>16;h*=0x7feb352du;h^=h>>15;h*=0x846ca68bu;h^=h>>16;
    return float(h&65535u)/65535.f;
}
inline float GrainNoise(float u,float v,uint32_t seed){
    const int x=int(std::floor(u)),y=int(std::floor(v));
    const float a=Smooth(0,1,u-x),b=Smooth(0,1,v-y);
    return std::lerp(std::lerp(GrainHash(x,y,seed),GrainHash(x+1,y,seed),a),
                     std::lerp(GrainHash(x,y+1,seed),GrainHash(x+1,y+1,seed),a),b);
}
struct StampFinish {
    float rubbed{},gold{},roughness{},metallic{},impression{};
};
inline StampFinish SpineFinish(float u,float v,float ink,float pore,uint32_t seed,bool gilt){
    // Contact polishing follows the raised edges, headcaps and exposed
    // centre of the spine. Smaller scratches interrupt those zones rather
    // than distributing identical speckle uniformly over the leather.
    const float edge=std::max(Smooth(.80f,1.f,std::abs(2.f*u-1.f)),
                              Smooth(.87f,1.f,std::abs(2.f*v-1.f)));
    const float shoulder=std::exp(-std::pow((u-.5f)/.22f,2.f));
    const float patch=GrainNoise(8.f*u,31.f*v,seed);
    const float streak=GrainNoise(48.f*u,5.f*v,seed+17);
    const float polish=std::clamp(.50f*edge+.46f*shoulder*patch*streak,0.f,1.f);
    const float abrasion=Smooth(.42f,.88f,.55f*patch+.30f*streak+.32f*pore);
    const float gold=gilt?std::clamp(ink*(.99f-.68f*polish*abrasion-.16f*abrasion),0.f,1.f):0.f;
    const float leatherRough=std::clamp(.80f-.27f*polish+.13f*(pore-.5f),.36f,.96f);
    const float goldRough=.34f+.28f*abrasion;
    return {polish,gold,std::lerp(leatherRough,goldRough,gold),
            .88f*gold,ink*(.95f-.20f*polish)};
}
}
