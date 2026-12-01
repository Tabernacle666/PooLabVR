#pragma once
#include <algorithm>
#include <cstdint>

namespace OASIS {
// Shared seat ownership and button semantics. No vehicle physics or rendering.
class VehicleInteraction {
public:
    enum class Event { None, Board, Cancel, Start, Feature, Leave };
    static constexpr int64_t ExitNs=2'300'000'000ll;
    static constexpr float ApproachMeters=1.8f;
    bool Occupied() const noexcept {return occupied_;}
    bool Seated() const noexcept {return seated_;}
    bool Running() const noexcept {return running_;}
    float Travel() const noexcept {return travel_;}
    Event Update(bool active,bool nearSeat,float left,float right,bool b,int64_t now) noexcept {
        if(!active){bSince_=0;buttonArmed_=false;return Event::None;}
        if(left<.05f&&right<.05f)requireGripRelease_=false;
        const float grip=std::max(left,right);
        bool boarded=false;
        if(!occupied_){
            if(!nearSeat||requireGripRelease_||grip<.05f)return Event::None;
            occupied_=true;boarded=true;buttonArmed_=!b;
        }
        if(!seated_){
            if(grip<.035f){Clear();return Event::Cancel;}
            travel_=std::clamp(grip,0.f,1.f);
            if(grip>=.94f){seated_=true;travel_=1.f;}
            if(boarded)return Event::Board;
            if(!seated_)return Event::None;
        }
        if(b){
            if(buttonArmed_){
                if(!bSince_)bSince_=now;
                if(now-bSince_>=ExitNs){Clear();return Event::Leave;}
            }
        }else{
            const bool shortPress=buttonArmed_&&bSince_!=0;
            buttonArmed_=true;bSince_=0;
            if(shortPress)return Event::Feature;
        }
        if(!running_&&left>=.65f&&right>=.65f){running_=true;return Event::Start;}
        return Event::None;
    }
private:
    bool occupied_{},seated_{},running_{},requireGripRelease_{},buttonArmed_{};
    float travel_{};
    int64_t bSince_{};
    void Clear() noexcept {*this={};requireGripRelease_=true;}
};
}
