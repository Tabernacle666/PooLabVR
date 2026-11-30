#pragma once

#include <array>

namespace OASIS::VehicleLab {

enum class Gear { First, Neutral, Second, Third, Fourth, Fifth };

inline constexpr std::array<double, 6> BikeGearRatios{
    32.0/13.0, 0.0, 28.0/17.0, 25.0/20.0, 23.0/23.0, 21.0/25.0
};
inline constexpr double BikePrimary = 69.0/29.0;
inline constexpr double BikeFinal = 43.0/15.0;
inline constexpr double BikeRearRollingRadiusM = 0.323;

constexpr double BikeReduction(Gear gear) {
    return BikeGearRatios[static_cast<unsigned>(gear)] * BikePrimary * BikeFinal;
}

constexpr double Clamp(double value, double low, double high) {
    return value >= low ? (value <= high ? value : high) : low;
}

// Values after grip calibration. The rig supplies signed steering and grip twist.
struct BikeQuestSample {
    bool trackingValid{};
    double steering{};
    double leftTwist{}, rightTwist{};
    double leftTrigger{}, rightTrigger{};
    double rightStickY{}, leftStickY{};
};

// One input to the vehicle simulation, independent of headset or demo timing.
struct BikeCommand {
    double steering{}, throttle{}, clutch{}, frontBrake{}, rearBrake{};
    Gear gear{Gear::Neutral};
};

class BikeQuestControls {
    Gear gear_{Gear::Neutral};
    bool trackingArmed_{}, shiftArmed_{};

public:
    constexpr BikeCommand Update(const BikeQuestSample& sample) {
        BikeCommand command{};
        command.gear = gear_;
        if (!sample.trackingValid) {
            trackingArmed_ = shiftArmed_ = false;
            command.clutch = 1.;
            return command;
        }

        const double left = Clamp(sample.leftTwist, 0., 1.);
        const double right = Clamp(sample.rightTwist, 0., 1.);
        const double throttle = left > right ? left : right;
        const double shift = Clamp(sample.leftStickY, -1., 1.);
        const bool centered = shift >= -.25 && shift <= .25;
        if (centered && throttle <= .05)
            trackingArmed_ = true;
        if (trackingArmed_ && centered)
            shiftArmed_ = true;

        if (shiftArmed_ && (shift >= .65 || shift <= -.65)) {
            const int current = static_cast<int>(gear_);
            const int requested = current + (shift > 0. ? 1 : -1);
            if (requested >= static_cast<int>(Gear::First) &&
                requested <= static_cast<int>(Gear::Fifth))
                gear_ = static_cast<Gear>(requested);
            shiftArmed_ = false;
        }

        command.gear = gear_;
        command.steering = Clamp(sample.steering, -1., 1.);
        command.frontBrake = Clamp(sample.rightTrigger, 0., 1.);
        command.rearBrake = Clamp(-sample.rightStickY, 0., 1.);
        command.clutch = trackingArmed_ ? Clamp(sample.leftTrigger, 0., 1.) : 1.;
        command.throttle = trackingArmed_ ? throttle : 0.;
        return command;
    }
};

// Sample using elapsed simulation seconds. The session owns the fixed timestep,
// terrain, logging and completion at BikeDemoSeconds.
inline constexpr double BikeDemoSeconds = 25.;
constexpr BikeCommand BikeDemo(double seconds) {
    const double t = Clamp(seconds, 0., BikeDemoSeconds);
    if (t < 2.) return {};
    if (t < 5.) return {0., .32, (5.-t)/3., 0., 0., Gear::First};
    if (t < 10.) return {.08, .40, 0., 0., 0., Gear::First};
    if (t < 10.25) return {0., .08, 1., 0., 0., Gear::Second};
    if (t < 18.) return {-.08, .45, 0., 0., 0., Gear::Second};
    const double brake = Clamp((t-18.)/.8, 0., 1.);
    return {0., 0., 1., .55*brake, .35*brake, t < 24. ? Gear::Second : Gear::Neutral};
}

} // namespace OASIS::VehicleLab
