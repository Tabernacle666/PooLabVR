#pragma once
#include "VehicleLabControls.h"
#include "VehicleDrivetrain.h"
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
        constexpr double engineInertia = .082;
        constexpr double radius = BikeRearRollingRadiusM;
        constexpr double limit = 8000. / RpmPerRadSecond;
        constexpr std::array curve{
            TorquePoint{1000.,7.5}, TorquePoint{1900.,11.5}, TorquePoint{3000.,27.},
            TorquePoint{4800.,39.}, TorquePoint{6400.,35.}, TorquePoint{7950.,25.}
        };
        const auto previousGear=gear;
        gear=input.gear;
        const double reduction=BikeReduction(gear);
        const double before=speed;
        if(engineRunning){
            const auto free=FreeCrank(engine,Idle,input.throttle,TorqueAt(curve,Rpm()),
                engineInertia,1.25,.005,.27,1.6,limit,Tick);
            engine=free.speed;
            combustionLoad=free.combustion/39.;
            const double synchronized=speed*reduction/radius;
            const bool directShift=previousGear!=gear && input.clutch<=.06 &&
                synchronized>Idle && synchronized<limit;
            CoupleCrank(engine,speed,reduction,radius,engineInertia,mass,
                        46.*(1.-input.clutch),Tick,directShift);
        }
        const double resistance=34.+.45*speed*speed+
            input.frontBrake*1350.+input.rearBrake*700.;
        speed=std::max(0.,ApplyRoadResistance(speed,resistance,mass,Tick));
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
