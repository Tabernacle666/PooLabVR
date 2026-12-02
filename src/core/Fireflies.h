#pragma once
#include <array>
#include <algorithm>
#include <cmath>
#include <cstdint>

// Pure CPU microfauna: no scene objects, no light registry and no GPU simulation.
namespace OASIS::Fireflies {
inline constexpr uint32_t Count=12;
inline constexpr uint32_t MemoryCount=3;
inline constexpr float Reach=3.f,GlowReach=.28f;
struct Fly {float x{},y{},z{},flash{};}; // signed flash: positive blue, negative violet
inline uint32_t Hash(uint32_t x) noexcept {
    x^=x>>16;x*=0x7feb352du;x^=x>>15;x*=0x846ca68bu;x^=x>>16;return x;
}
inline float Unit(uint32_t x) noexcept {return float(Hash(x)&0xffffffu)/16777216.f;}
inline float Smooth(float lo,float hi,float x) noexcept {
    const float t=std::clamp((x-lo)/(hi-lo),0.f,1.f);return t*t*(3.f-2.f*t);
}
inline Fly Evaluate(unsigned id,double seconds,float groundRelative,float duty=.15f) noexcept {
    const uint32_t seed=0x4c554349u+id*0x9e3779b9u;
    const double period=1.3+2.6*Unit(seed^31u);
    const double cycle=std::max(0.,seconds)/period+Unit(seed^73u);
    const double whole=std::floor(cycle);
    const float phase=float(cycle-whole);
    // 15% total luminous duty including both fades, 5% plateau.
    const float pulse=Smooth(0.f,duty/3.f,phase)*(1.f-Smooth(2.f*duty/3.f,duty,phase));
    const auto serial=uint32_t(std::fmod(whole,4294967296.));
    const bool violet=Hash(seed^Hash(serial))%100u==0u;
    // Independent, continuous, incommensurate flight harmonics. No head
    // orientation is involved, and the near boundary excludes the player.
    const double t=seconds;
    const double a=6.283185307179586*Unit(seed)+t*(.24+.34*Unit(seed^11u))
        +.54*std::sin(t*1.13+6.28*Unit(seed^9u))+.22*std::sin(t*2.31+id);
    const float distance=std::clamp(2.f+.68f*float(std::sin(t*.83+id*1.67))+
        .32f*float(std::sin(t*1.91+id*.73)),1.f,3.f);
    float y=.20f+.64f*float(std::sin(t*.71+id*2.31))+.24f*float(std::sin(t*1.81+id));
    y=std::clamp(std::max(y,groundRelative+.12f),-.85f,.95f);
    const float horizontal=std::sqrt(std::max(0.f,distance*distance-y*y));
    return {horizontal*float(std::cos(a)),y,horizontal*float(std::sin(a)),violet?-pulse:pulse};
}
}
