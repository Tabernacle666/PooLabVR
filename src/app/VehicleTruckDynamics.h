#pragma once
#include "F15094Rig.h"
#include "VehicleLabControls.h"

namespace OASIS::VehicleLab {
namespace Ford=OASIS::F15094;

inline constexpr double TruckFinal=39./11.;
inline constexpr double TruckTick=1./120.;
inline constexpr double TruckDemoSeconds=32.;
constexpr double TruckGearRatio(Ford::Gear gear){
    constexpr std::array ratios{-3.39,0.,3.90,2.25,1.49,1.,.80};
    return ratios[static_cast<int>(gear)+1];
}

struct TruckDynamics {
    static constexpr double Idle=750.*Ford::pi/30.;
    double x{},z{},yaw{},speed{},engine{Idle},distance{},combustionLoad{};
    Ford::Gear gear{Ford::Gear::Neutral};

    // Same full-size rolling radius and 39:11 as the exported chassis.
    // Simulated loaded mass, torque curve and friction are lab estimates.
    void Step(const Ford::Controls& input,double minX,double maxX,double minZ,double maxZ){
        constexpr double mass=1720.;
        gear=input.gear;
        const double ratio=TruckGearRatio(gear)*TruckFinal;
        const double synchronized=speed*ratio/Ford::axleZ;
        const double capacity=355.*(1.-input.clutch);
        const double transmitted=ratio==0.?0.:std::clamp((engine-synchronized)*3.8,-capacity,capacity);
        const double rpm=Rpm();
        const double torque=std::max(0.,325.-110.*std::pow((rpm-2000.)/2400.,2));
        const double idleTorque=Clamp((Idle-engine)*3.1+17.,0.,105.);
        const double combustionTorque=input.throttle*torque*Clamp((4500.-rpm)/350.,0.,1.)+idleTorque;
        combustionLoad=combustionTorque/325.;
        engine=std::clamp(engine+TruckTick*(combustionTorque-12.-.065*engine-transmitted)/1.4,0.,4750.*Ford::pi/30.);
        const double drive=transmitted*ratio*.87/Ford::axleZ;
        const double brake=10500.*input.brake+144.+.8*speed*speed;
        const double freeSpeed=speed+drive*TruckTick/mass;
        const double next=std::copysign(std::max(0.,std::abs(freeSpeed)-brake*TruckTick/mass),freeSpeed);
        const double travel=(speed+next)*.5*TruckTick;
        const double angle=travel*std::tan(input.steeringWheelRadians*.42/(1.55*2.*Ford::pi))/Ford::wheelbaseM;
        const double nextX=x+std::sin(yaw+angle*.5)*travel;
        const double nextZ=z+std::cos(yaw+angle*.5)*travel;
        if(nextX<minX||nextX>maxX||nextZ<minZ||nextZ>maxZ){speed=0.;return;}
        speed=next;
        x=nextX;
        z=nextZ;
        yaw=std::remainder(yaw+angle,2.*Ford::pi);
        distance+=travel;
    }
    double Rpm() const {return engine*30./Ford::pi;}
    Ford::Speeds Speeds(const Ford::Controls& input) const {
        const double wheels=speed/Ford::axleZ*30./Ford::pi;
        const double shaft=wheels*TruckFinal;
        const double ratio=TruckGearRatio(gear);
        const double in=ratio!=0.?shaft*ratio:Rpm()*(1.-input.clutch);
        const double steer=input.steeringWheelRadians*.42/(1.55*2.*Ford::pi);
        const double relative=std::tan(steer)*Ford::trackM/(2.*Ford::wheelbaseM);
        const double left=wheels*(1.+relative),right=wheels*(1.-relative);
        return {Rpm(),in,shaft,shaft,{left,right,left,right}};
    }
};

constexpr Ford::Controls TruckDemo(double t){
    using Ford::Gear;
    if(t<2.)return {};
    if(t<5.)return {0.,.28,(5.-t)/3.,0.,Gear::First};
    if(t<11.)return {.5,.32,0.,0.,Gear::First};
    if(t<11.35)return {0.,0.,1.,0.,Gear::Second};
    if(t<20.)return {-.50,.40,0.,0.,Gear::Second};
    if(t<27.)return {0.,0.,1.,.57,Gear::Second};
    return {0.,0.,1.,.50,Gear::Neutral};
}
} // namespace OASIS::VehicleLab
