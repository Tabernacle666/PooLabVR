#pragma once

#include <cmath>

namespace OASIS {

inline constexpr double TerrainDaySeconds = 150.;

struct TerrainSolarSample {
    float x{}, y{}, z{}, direct{}, sky{};
    bool AboveHorizon() const noexcept { return y > 0.f; }
};

inline TerrainSolarSample SampleTerrainSun(double elapsed) noexcept {
    constexpr double turn = 6.283185307179586;
    // The late-afternoon sun starts ahead of the vehicle spawn heading.
    const double angle = turn * (std::fmod(elapsed, TerrainDaySeconds) / TerrainDaySeconds + 1. / 3.);
    const float horizontal = float(-std::cos(angle));
    const float elevation = float(std::sin(angle));
    auto smooth = [](float x) {
        x = std::fmin(1.f, std::fmax(0.f, x));
        return x * x * (3.f - 2.f * x);
    };
    return {.34f * horizontal, elevation, .94042544f * horizontal,
            smooth(elevation / .12f), smooth((elevation + .10f) / .42f)};
}

} // namespace OASIS
