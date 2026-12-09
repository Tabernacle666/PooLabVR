#pragma once
#include <cstdint>

namespace OASIS {
// Independent of the scene's construction metric.
// STEAMVR and DCS are OASIS equivalents, not proprietary runtime implementations.
enum class ImmersionMethod : uint8_t { Native, SteamVR, Unreal, DCS, OpenXR };
struct ImmersionConfig {
    ImmersionMethod method{ImmersionMethod::Native};
    float value{};
    bool operator==(const ImmersionConfig&) const = default;
    constexpr float TrackingScale()const noexcept{
        if(method==ImmersionMethod::SteamVR&&value>0.f)return 100.f/value;
        if(method==ImmersionMethod::Unreal&&value>0.f)return value/100.f;
        return 1.f;
    }
    // Only ORBIT geometry is compensated; do not alter the tracking, stereo or hand model.
    constexpr float OrbitToolScale()const noexcept{
        return method==ImmersionMethod::Unreal?1.f/TrackingScale():1.f;
    }
    // Tracking-scale methods already scale eye separation; never do it twice.
    constexpr float EyeScale(float nativeMm)const noexcept{
        if(method==ImmersionMethod::DCS&&value>0.f&&nativeMm>0.f)return value/nativeMm;
        if(method==ImmersionMethod::OpenXR&&value>0.f)return 100.f/value;
        return 1.f;
    }
    constexpr float RenderedSeparation(float nativeMm)const noexcept{
        return nativeMm*TrackingScale()*EyeScale(nativeMm);
    }
};
struct ImmersionObservation {
    ImmersionConfig applied{};
    float nativeMm{},renderedMm{},submittedMm{};
    bool valid{};
};
static_assert(ImmersionConfig{}.RenderedSeparation(63.f)==63.f);
static_assert(ImmersionConfig{ImmersionMethod::SteamVR,200.f}.RenderedSeparation(64.f)==32.f);
static_assert(ImmersionConfig{ImmersionMethod::Unreal,50.f}.RenderedSeparation(64.f)==32.f);
static_assert(ImmersionConfig{ImmersionMethod::Unreal,100.f}.OrbitToolScale()==1.f);
static_assert(ImmersionConfig{ImmersionMethod::Unreal,136.f}.OrbitToolScale()>.7352f&&
              ImmersionConfig{ImmersionMethod::Unreal,136.f}.OrbitToolScale()<.7354f);
static_assert(ImmersionConfig{ImmersionMethod::DCS,80.f}.OrbitToolScale()==1.f);
static_assert(ImmersionConfig{ImmersionMethod::DCS,48.f}.RenderedSeparation(64.f)==48.f);
static_assert(ImmersionConfig{ImmersionMethod::OpenXR,125.f}.RenderedSeparation(60.f)>47.99f);
static_assert(ImmersionConfig{ImmersionMethod::OpenXR,125.f}.RenderedSeparation(60.f)<48.01f);
}
