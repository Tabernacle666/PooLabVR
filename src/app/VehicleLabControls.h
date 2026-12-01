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

// The first squeeze moves the viewpoint into the seat. Once seated, two
// grips start the engine and a short release does not change ownership.
class HandlebarRider {
    bool mounted_{}, seated_{}, engine_{};
    double travel_{}, released_{}, gripTime_{};

public:
    void Update(double dt,bool active,bool nearSeat,double left,double right) {
        if(!active){gripTime_=0.;return;}
        const double grip=Clamp(left>right?left:right,0.,1.);
        if(!mounted_){
            if(!nearSeat||grip<.05)return;
            mounted_=true;
        }
        if(!seated_){
            if(grip<.035){*this={};return;}
            travel_=grip;
            if(grip<.94)return;
            seated_=true;
            travel_=1.;
        }
        released_=grip<.10?released_+dt:0.;
        if(released_>=1.4){*this={};return;}
        if(!engine_&&left>=.65&&right>=.65){
            gripTime_+=dt;
            if(gripTime_>=.30)engine_=true;
        }else gripTime_=0.;
    }
    bool Mounted() const {return mounted_;}
    bool Seated() const {return seated_;}
    bool EngineRunning() const {return engine_;}
    float Travel() const {return float(travel_);}
};

class StickShift {
    bool armed_{};
public:
    int Update(double stick, bool active) {
        if (!active) armed_ = false;
        else if (stick >= -.25 && stick <= .25) armed_ = true;
        else if (armed_ && (stick >= .65 || stick <= -.65)) {
            armed_ = false;
            return stick > 0. ? 1 : -1;
        }
        return 0;
    }
};

class ThrottleArm {
    bool armed_{};
public:
    double Update(double throttle, bool active) {
        if (!active) armed_ = false;
        else if (throttle <= .05) armed_ = true;
        return armed_ ? Clamp(throttle, 0., 1.) : 0.;
    }
};

// One command to the simulation, independent of headset or demo timing.
struct BikeCommand {
    double steering{}, throttle{}, clutch{}, frontBrake{}, rearBrake{};
    Gear gear{Gear::Neutral};
};

inline Gear BikeShift(Gear gear, int step) {
    return static_cast<Gear>(static_cast<int>(Clamp(static_cast<int>(gear) + step,
                                                   int(Gear::First), int(Gear::Fifth))));
}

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
