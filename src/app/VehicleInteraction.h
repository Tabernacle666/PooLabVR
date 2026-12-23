#pragma once
#include <algorithm>
#include <cstdint>

namespace OASIS {
// Shared seat ownership and button semantics. No vehicle physics or rendering.
class VehicleInteraction {
public:
    enum class Event { None, Board, Cancel, Start, Feature, Leave };
    static constexpr int ExitDefaultMs=1400,ExitMinMs=50,ExitMaxMs=2000;
    static void SetExitMilliseconds(int ms) noexcept {exitMilliseconds_=std::clamp(ms,ExitMinMs,ExitMaxMs);}
    static int ExitMilliseconds() noexcept {return exitMilliseconds_;}
    static int64_t ExitHoldNs() noexcept {return int64_t(exitMilliseconds_)*1'000'000ll;}
    // Compatibility with callers using the original factory constant.
    static constexpr int64_t ExitNs=int64_t(ExitDefaultMs)*1'000'000ll;
    static constexpr float ApproachMeters=1.8f;
    void ResetSeat() noexcept {Clear();}
    bool Occupied() const noexcept {return occupied_;}
    bool Seated() const noexcept {return seated_;}
    // Idling beside a pedestrian does not grant control of the seat.
    void StartSeated() noexcept {StartParked();occupied_=seated_=true;travel_=1.f;}
    void StartParked() noexcept {Clear();running_=true;}
    bool Running() const noexcept {return running_;}
    void ToggleIgnition() noexcept {
        if(seated_){running_=!running_;releaseIgnition_=!running_;}
    }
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
            if(grip<.035f){if(running_)StartParked();else Clear();return Event::Cancel;}
            travel_=std::clamp(grip,0.f,1.f);
            if(grip>=.94f){seated_=true;travel_=1.f;}
            if(boarded)return Event::Board;
            if(!seated_)return Event::None;
        }
        if(b){
            if(buttonArmed_){
                if(!bSince_)bSince_=now;
                if(now-bSince_>=ExitHoldNs()){Clear();return Event::Leave;}
            }
        }else{
            const bool shortPress=buttonArmed_&&bSince_!=0;
            buttonArmed_=true;bSince_=0;
            if(shortPress)return Event::Feature;
        }
        if(left<.5f||right<.5f)releaseIgnition_=false;
        if(!releaseIgnition_&&!running_&&left>=.65f&&right>=.65f){running_=true;return Event::Start;}
        return Event::None;
    }
private:
    inline static int exitMilliseconds_=ExitDefaultMs;
    bool occupied_{},seated_{},running_{},releaseIgnition_{},requireGripRelease_{},buttonArmed_{};
    float travel_{};
    int64_t bSince_{};
    void Clear() noexcept {*this={};requireGripRelease_=true;}
};
}
