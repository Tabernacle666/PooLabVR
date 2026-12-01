#pragma once

#include <algorithm>
#include <cmath>

namespace OASIS {

struct BookGesture {
    static constexpr int SpreadCount=4;
    bool held{},reading{},gripReady{true},pageReady{};
    int spread{},direction{};
    float opening{},progress{};

    bool EvaluateGrip(float grip,bool nearBook,bool inReadingZone) {
        const bool canGrab=gripReady;
        if(grip<=.12f)gripReady=true;
        if(grip>=.72f)gripReady=false;
        if(!held){
            if(!nearBook||!canGrab||grip<.72f)return false;
            held=true;
            return true;
        }
        if(!reading&&inReadingZone&&grip<.96f)reading=true;
        opening=reading?1.f-grip:0.f;
        // The closed grip leaves the read latch only outside the wider zone.
        if(reading&&!inReadingZone&&grip>=.96f){
            reading=false;
            opening=0.f;
        }
        if(!reading&&grip<=.12f){
            held=false;
            pageReady=false;
        }
        return false;
    }

    enum class Sound { None, LiftCorner, Settle };
    Sound Turn(float x,float y,float z,bool tracked,float dt) {
        constexpr float edge=.158f;
        const bool within=tracked&&std::abs(y+.077f)<.058f&&std::abs(z)<.055f;
        const bool atEdge=within&&std::abs(std::abs(x)-edge)<.035f;
        Sound sound=Sound::None;
        if(!reading||opening<.76f||!held){
            direction=0;
            progress=0.f;
            landing_=cancel_=pageReady=false;
            return sound;
        }
        if(!direction){
            if(!atEdge){pageReady=true;return sound;}
            if(!pageReady)return sound;
            pageReady=false;
            const int side=x>0.f?1:-1;
            if(spread+side<0||spread+side>=SpreadCount)return sound;
            direction=side;
            startX_=x;
            progress=0.f;
            return Sound::LiftCorner;
        }
        if(!landing_&&!cancel_){
            if(within){
                progress=std::clamp((startX_-x)*float(direction)/.17f,0.f,.55f);
                landing_=progress>.40f;
            }else cancel_=true;
        }
        if(cancel_){
            progress=std::max(0.f,progress-3.2f*dt);
            if(progress==0.f){
                direction=0;
                cancel_=false;
            }
        }
        if(landing_){
            progress=std::min(1.f,progress+2.6f*dt);
            if(progress==1.f){
                spread+=direction;
                direction=0;
                progress=0.f;
                landing_=false;
                sound=Sound::Settle;
            }
        }
        return sound;
    }
private:
    float startX_{};
    bool landing_{},cancel_{};
};

}
