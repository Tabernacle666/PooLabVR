#pragma once
#include <algorithm>
#include <array>
#include <cmath>

namespace OASIS::Coop {
// Sticks are already calibrated and dead-zoned by the XInput reader.
// Only confirmed wood contacts can take control, never a trigger preview.
struct ClimbPad {
    struct Axis {float x{},y{};};
    using Sticks=std::array<Axis,2>;
    unsigned previous{};
    int shoulder=-1;
    Axis Step(unsigned held,const Sticks& sticks,float dt){
        const unsigned acquired=held&~previous;
        previous=held;
        if(!held){shoulder=-1;return {};}
        if(acquired==3u)shoulder=-1;
        else if(acquired||held!=3u)shoulder=(acquired?acquired:held)==1u?0:1;
        if(shoulder<0){
            // Simultaneous first grip: either stick can start the stroke.
            for(int h=0;h<2;++h)if(sticks[h].x!=0.f||sticks[h].y!=0.f){shoulder=h;break;}
            if(shoulder<0)return {};
        }
        const auto axis=sticks[shoulder];
        const float scale=1.55f*dt/std::max(1.f,std::hypot(axis.x,axis.y));
        return {axis.x*scale,axis.y*scale};
    }
};
}
