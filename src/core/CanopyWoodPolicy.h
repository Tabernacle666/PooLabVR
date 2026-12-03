#pragma once
#include <algorithm>
#include <cmath>
namespace OASIS {
// One player-space policy, independent of optics, species, residence and vehicle.
struct CanopyWoodPolicy {
    static constexpr float NearSafety=24.f;
    bool on{};
    float distance{112.f},hysteresis{10.f};
    bool operator==(const CanopyWoodPolicy&)const=default;
    static CanopyWoodPolicy Make(float on,float d,float h)noexcept{
        d=std::isfinite(d)?std::clamp(d,40.f,20000.f):112.f;
        h=std::isfinite(h)?std::clamp(h,0.f,d-NearSafety):10.f;
        return {on>=.5f,d,h};
    }
    // Independent absolute distance controls at ground, crown and flight.
    // Quantize the interpolated distance during vertical travel so a small
    // head movement does not invalidate the resident wood plan every frame.
    static float AltitudeDistance(float altitude,float ground,float at30,float at60,float at120)noexcept{
        altitude=std::max(0.f,altitude);
        const float d=altitude<=30.f?std::lerp(ground,at30,altitude/30.f):
            altitude<=60.f?std::lerp(at30,at60,(altitude-30.f)/30.f):
            altitude<=120.f?std::lerp(at60,at120,(altitude-60.f)/60.f):at120;
        if(altitude<=.1f)return ground;
        return std::clamp(ground+5.f*std::round((d-ground)/5.f),40.f,20000.f);
    }
    float RestoreDistance()const noexcept{return distance-hysteresis;}
    bool Hidden(float supportDistance,bool wasHidden)const noexcept{
        if(!on||supportDistance<=NearSafety)return false;
        return wasHidden?supportDistance>RestoreDistance():supportDistance>distance;
    }
    static float SupportDistance(float dx,float dy,float dz,float radius)noexcept{
        return std::max(0.f,std::hypot(dx,dy,dz)-radius);
    }
    // Conservative page bounds: a near page must restore all wood; a far
    // page can suppress all wood. Only boundary pages need per-tree tests.
    enum class Mode:unsigned char {Near,Boundary,Far};
    Mode Classify(float lower,float upper)const noexcept{
        if(!on||upper<=RestoreDistance())return Mode::Near;
        if(lower>distance)return Mode::Far;
        return Mode::Boundary;
    }
};
}
