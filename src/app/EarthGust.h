#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
namespace OASIS::EarthGust {
struct Envelope {float gain{}, phase{},angle{};};
inline uint32_t Mix(uint32_t x){
    x^=x>>16;x*=0x7feb352du;x^=x>>15;x*=0x846ca68bu;return x^(x>>16);
}
inline float Random(uint32_t x){return float(Mix(x)&0xffffffu)/16777216.f;}
inline Envelope At(double time,uint32_t kind){
    if(time<0.||kind==0)return {};
    constexpr double period=43.;
    const auto slot=uint32_t(std::floor(time/period));
    const uint32_t seed=Mix(slot^kind*0x9e3779b9u);
    if(slot&&Random(seed^31u)<.28f)return {};
    const double start=6.+Random(seed)*20.;
    const double duration=3.+Random(seed^7u)*4.;
    const double phase=time-double(slot)*period-start;
    if(phase<=0.||phase>=duration)return {};
    const float t=float(phase/duration);
    const float smooth=std::sin(t*3.14159265f);
    return {smooth*smooth*(.65f+.35f*Random(seed^13u)),float(phase),
            6.2831853f*Random(seed^19u)};
}
}
