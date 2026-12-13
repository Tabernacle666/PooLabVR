#pragma once

#include <algorithm>
#include <array>
#include <cmath>

namespace OASIS::VehicleLab {

inline constexpr double RpmPerRadSecond = 30. / 3.14159265358979323846;

// Preserve full parking-lock steering. At road speed reduce curvature
// continuously rather than filtering hand motion or delaying the response.
inline double RoadSteering(double angle,double speed) {
    const double excess=std::max(0.,std::abs(speed)*3.6-10.)/25.;
    return std::atan(std::tan(angle)/(1.+excess*excess));
}

struct TorquePoint {
    double rpm, torque;
};

template<std::size_t N>
double TorqueAt(const std::array<TorquePoint,N>& curve,double rpm) {
    const auto upper=std::upper_bound(curve.begin(),curve.end(),rpm,
        [](double speed,const TorquePoint& point){return speed<point.rpm;});
    if(upper==curve.begin())return upper->torque;
    if(upper==curve.end())return curve.back().torque;
    const auto lower=upper-1;
    return std::lerp(lower->torque,upper->torque,(rpm-lower->rpm)/(upper->rpm-lower->rpm));
}

struct CrankStep {
    double speed, combustion;
};

inline CrankStep FreeCrank(double speed,double idle,double throttle,double fullTorque,
                            double inertia,double friction,double viscous,double pumping,
                            double idleGain,double limit,double tick,
                            bool fires=true,double auxiliaryDrag=0.) {
    const double opening=std::clamp(throttle,0.,1.);
    const double frictionTorque=friction+viscous*speed;
    const double pumpingTorque=(1.-opening)*pumping*std::max(0.,speed-idle);
    const double idleTorque=std::clamp(friction+viscous*idle+idleGain*(idle-speed),
                                       0.,friction+viscous*idle+fullTorque*.45);
    const double governor=std::clamp((limit-speed)*RpmPerRadSecond/220.,0.,1.);
    const double combustion=fires?(opening*fullTorque*governor+idleTorque*(1.-opening)):0.;
    const double next=speed+(combustion-frictionTorque-pumpingTorque-auxiliaryDrag)*tick/inertia;
    return {std::max(0.,next),combustion};
}

inline double ApplyRoadResistance(double speed,double force,double mass,double tick) {
    return std::copysign(std::max(0.,std::abs(speed)-force*tick/mass),speed);
}

// Angular impulse at the clutch. The reflected vehicle inertia limits the
// exchange so an open clutch cannot back-drive the engine and a locked clutch
// cannot change the wheel or crank speed independently.
inline void CoupleCrank(double& crank,double& roadSpeed,double ratio,double radius,
                        double inertia,double mass,double torqueCapacity,double tick,bool lock=false) {
    if(ratio==0.||torqueCapacity<=0.)return;
    const double ratioOverRadius=ratio/radius;
    const double slip=crank-roadSpeed*ratioOverRadius;
    const double match=slip/(1./inertia+ratioOverRadius*ratioOverRadius/mass);
    const double maxImpulse=torqueCapacity*tick;
    const double impulse=lock?match:std::clamp(match,-maxImpulse,maxImpulse);
    crank-=impulse/inertia;
    roadSpeed+=impulse*ratioOverRadius/mass;
}

} // namespace OASIS::VehicleLab
