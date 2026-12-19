#pragma once
#include "../core/WorldCoordinates.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace OASIS::VehicleLab {
struct StereoGain {
    float left{1.f},right{1.f};
    void Approach(StereoGain target){
        // About 10 ms at 48 kHz, including a screen swap or a doorway.
        left+=.002f*(target.left-left);
        right+=.002f*(target.right-right);
    }
};
struct VehicleSoundField {
    struct Listener {WorldPoint ear,right;bool indoors;};
    std::array<Listener,2> listeners{};
    unsigned count{};
    StereoGain At(WorldPoint source)const{
        if(!count)return {};
        const auto gain=[&](const Listener& l){
            const double d=(source-l.ear).Length();
            // Outdoor engines through the walls of the club (-22 dB).
            return float((l.indoors?.08:1.)/std::max(1.,d/1.65));
        };
        const auto& l=listeners[0];
        // Shared speakers: each side hears the distance at its own camera.
        if(count==2)return {gain(l),gain(listeners[1])};
        const auto v=source-l.ear;
        const auto pan=std::clamp(float((v.x*l.right.x+v.y*l.right.y+v.z*l.right.z)/
            std::max(.85,v.Length())),-.94f,.94f);
        const float level=gain(l);
        return {level*std::sqrt(1.f-pan),level*std::sqrt(1.f+pan)};
    }
};
}
