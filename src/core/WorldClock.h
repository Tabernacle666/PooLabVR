#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace OASIS {
struct CycleSettings {
    std::array<int,3> share{60,25,15};
    int seconds{1200};
    bool paused{};
    bool operator==(const CycleSettings&)const=default;

    void AdjustShare(std::size_t phase,int delta){
        const std::size_t first=(phase+1)%share.size(),second=(phase+2)%share.size();
        const int value=std::clamp(share[phase]+delta,0,100);
        const int oldRemainder=100-share[phase],remainder=100-value;
        share[first]=oldRemainder?(share[first]*remainder+oldRemainder/2)/oldRemainder:remainder;
        share[second]=remainder-share[first];
        share[phase]=value;
    }
};

struct CycleLight {
    float daylight{},moonlight{};
    unsigned phase{};
};

class WorldClock {
    double phase_{.30};
public:
    void SetPhase(double value){phase_=value-std::floor(value);}
    double Phase()const{return phase_;}
    void Advance(double seconds,const CycleSettings& cycle){
        if(!cycle.paused)SetPhase(phase_+seconds/cycle.seconds);
    }
    CycleLight Light(const CycleSettings& cycle)const{
        constexpr float daylight[]{1.f,0.f,0.f},moonlight[]{0.f,1.f,0.f};
        const double now=phase_*100.;
        int end=0;
        for(unsigned i=0;i<cycle.share.size();++i){
            const int length=cycle.share[i];
            end+=length;
            if(now>=end)continue;
            unsigned next=(i+1)%cycle.share.size();
            while(!cycle.share[next])next=(next+1)%cycle.share.size();
            const double blend=std::clamp((now-end+length*.20)/(length*.20),0.,1.);
            const float t=float(blend*blend*(3.-2.*blend));
            return {std::lerp(daylight[i],daylight[next],t),std::lerp(moonlight[i],moonlight[next],t),i};
        }
        return {};
    }
};
}
