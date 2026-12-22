#pragma once
#include "F15094Rig.h"
#include "VehicleLabControls.h"
#include "VehicleDrivetrain.h"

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
    double effectiveSteering{};
    static double RoadAngle(double wheel,double velocity){return RoadSteering(wheel*.42/(1.55*2.*Ford::pi),velocity);}

    // Same full-size rolling radius and 39:11 as the exported chassis.
    // Simulated loaded mass, torque curve and friction are lab estimates.
    void Step(const Ford::Controls& input,double minX,double maxX,double minZ,double maxZ){
        constexpr double mass=1720.;
        constexpr double inertia=.84;
        constexpr double limit=4200./RpmPerRadSecond;
        constexpr std::array curve{
            TorquePoint{700.,135.}, TorquePoint{1200.,275.}, TorquePoint{2000.,352.5},
            TorquePoint{3400.,314.2}, TorquePoint{3900.,260.}, TorquePoint{4200.,205.}
        };
        gear=input.gear;
        const double ratio=TruckGearRatio(gear)*TruckFinal;
        const double before=speed;
        const auto free=FreeCrank(engine,Idle,input.throttle,TorqueAt(curve,Rpm()),
            inertia,12.,.062,1.2,4.6,limit,TruckTick);
        engine=free.speed;
        combustionLoad=free.combustion/352.5;
        const double freeSpeed=engine;
        CoupleCrank(engine,speed,ratio,Ford::axleZ,inertia,mass,355.*(1.-input.clutch),TruckTick);
        // A manual clutch transmits road-driven compression immediately; no ATC centrifugal delay.
        const double backTorque=std::max(0.,(engine-freeSpeed)*inertia/TruckTick);
        if(input.throttle<.02&&backTorque>0.)
            combustionLoad=-std::clamp(backTorque/352.5,0.,1.);
        const double resistance=10500.*input.brake+144.+.8*speed*speed;
        const double next=ApplyRoadResistance(speed,resistance,mass,TruckTick);
        const double travel=(before+next)*.5*TruckTick;
        effectiveSteering=RoadAngle(input.steeringWheelRadians,(before+next)*.5);
        const double angle=travel*std::tan(effectiveSteering)/Ford::wheelbaseM;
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
        const double steer=effectiveSteering;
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
