#pragma once
#include <limits>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>

namespace OASIS::VehicleLab {
// Stochastic impact excitation of aggregate snow (Nordahl et al.,
// https://vbn.aau.dk/ws/files/18821070/presence_2009_nordahl.pdf, p.4).
// Adaptation for a tread: pressure drives excitation, throughput drives
// the event rate. These are synthesis proxies, not measured recordings.
struct CrunchTarget {
    float gain{},probability{},body{},grain{},pan{},front{};
};
struct SnowMix {
    std::array<CrunchTarget,4> tyres{};
    bool separate{};
    float pan{},front{};
};
inline CrunchTarget SnowExcitation(double kg,double seconds,double area,double load,double density,
    double tooth,double width,double gravity,double sampleRate){
    if(kg<=0.||load<=0.||seconds<=0.||area<=0.||tooth<=0.||width<=0.)return {};
    const double flow=kg/(density*seconds);
    const double speed=std::sqrt(load/(area*density));
    const double flux=flow/(area*std::sqrt(gravity*tooth));
    const auto pole=[&](double span){
        return float(-std::expm1(-2.*std::numbers::pi*speed/(span*sampleRate)));
    };
    return {float(std::sqrt(flux/(1.+flux))),float(-std::expm1(-flow/(tooth*tooth*tooth*sampleRate))),
        pole(width),pole(tooth)};
}
struct SnowVoice {
    std::uint32_t state{};
    float high{},low{},level{},pan{},front{};
    float Tick(const CrunchTarget& t,float smooth){
        if(t.gain==0.f&&level==0.f)return 0.f;
        level+=smooth*(t.gain-level);
        pan+=smooth*(t.pan-pan);front+=smooth*(t.front-front);
        if(t.gain==0.f&&level<std::numeric_limits<float>::epsilon()){level=high=low=0.f;return 0.f;}
        // Same independent LCG sequence family as the open-seat mix.
        const auto random=[&](){state=state*1664525u+1013904223u;return float(state>>8)/16777216.f;};
        const float pulse=random()<t.probability?2.f*random()-1.f:0.f;
        if(t.gain>0.f){
            high+=t.grain*(pulse-high);
            low+=t.body*(high-low);
        }else{high-=smooth*high;low-=smooth*low;}
        return (high-low)*level;
    }
};
}
