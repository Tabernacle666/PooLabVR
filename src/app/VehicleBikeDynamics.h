#pragma once
#include "VehicleLabControls.h"
#include <algorithm>
#include <cmath>

namespace OASIS::VehicleLab {

// Flat-ground lab model. Drivetrain ratios and rolling radius are the
// PATCH-013 values. Torque curve, inertia and grip are lab tuning estimates.
struct BikeDynamics {
    static constexpr double Pi = 3.14159265358979323846;
    static constexpr double Tick = 1. / 120.;
    static constexpr double Wheelbase = 1.405;
    static constexpr double Idle = 1200. * Pi / 30.;
    double x{}, z{}, yaw{}, speed{}, engine{Idle}, combustionLoad{};
    Gear gear{Gear::Neutral};

    bool engineRunning{true};

    void SetEngine(bool enabled) {
        if (engineRunning != enabled) {
            engineRunning = enabled;
            engine = enabled ? Idle : 0.;
            combustionLoad = 0.;
        }
    }

    double Step(const BikeCommand& input, double minX, double maxX, double minZ, double maxZ) {
        constexpr double mass = 238.;
        constexpr double engineInertia = .24;
        constexpr double radius = BikeRearRollingRadiusM;
        gear = input.gear;
        const double reduction = BikeReduction(gear);
        const double synchronized = speed * reduction / radius;
        const double clutchCapacity = 42. * (1. - input.clutch);
        const double clutchTorque = engineRunning && reduction > 0. ?
            std::clamp((engine - synchronized) * .42, -clutchCapacity, clutchCapacity) : 0.;
        if (engineRunning) {
            const double rpm = Rpm();
            const double torqueCurve = std::clamp(39. - 22. * std::pow((rpm - 4750.) / 3900., 2), 0., 39.);
            const double limiter = std::clamp((7600. - rpm) / 350., 0., 1.);
            const double idleTorque = std::clamp((Idle - engine) * .95 + 2.6, 0., 13.);
            const double combustionTorque = input.throttle * torqueCurve * limiter + idleTorque;
            combustionLoad = combustionTorque / 39.;
            const double engineTorque = combustionTorque - (1.8 + .006 * engine);
            engine = std::clamp(engine + (engineTorque - clutchTorque) / engineInertia * Tick, 0., 7900. * Pi / 30.);
        }

        const double force = clutchTorque * reduction * .90 / radius;
        const double brakes = input.frontBrake * 1350. + input.rearBrake * 700.;
        const double drag = speed > 0. ? 34. + .45 * speed * speed : 0.;
        const double before = speed;
        speed = std::max(0., speed + (force - brakes - drag) / mass * Tick);
        const double distance = (before + speed) * .5 * Tick;
        const double rotation = distance * std::tan(input.steering) / Wheelbase;
        const double nextX = x + std::sin(yaw + rotation * .5) * distance;
        const double nextZ = z + std::cos(yaw + rotation * .5) * distance;
        if (nextX < minX || nextX > maxX || nextZ < minZ || nextZ > maxZ) {
            speed = 0.;
            return 0.;
        }
        x = nextX;
        z = nextZ;
        yaw = std::remainder(yaw + rotation, 2. * Pi);
        return distance / radius;
    }

    double Rpm() const { return engine * 30. / Pi; }
};
} // namespace OASIS::VehicleLab
