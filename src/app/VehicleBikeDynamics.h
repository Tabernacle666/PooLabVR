#pragma once
#include "VehicleLabControls.h"
#include "VehicleDrivetrain.h"
#include "BigRedTuning.h"
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace OASIS::VehicleLab {
// Two rotating inertias and a bounded longitudinal tire contact. A fully
// released manual clutch is a locked shaft, never a centrifugal clutch.
// Wheel spin is separate from road speed. Pitch is integrated from the
// contact force and gravity about the rear contact, with a unilateral
// front support. No gear-specific pitch multiplier or wheelie trigger.
struct BikeDynamics {
    static constexpr double Pi=3.14159265358979323846,Tick=1./120.,Wheelbase=1.405;
    static constexpr double Mass=238.,WheelInertia=.85,Radius=BikeRearRollingRadiusM;
    const BigRedTuning* settings{};
    const BigRedTuning& Tuning()const{return settings?*settings:FactoryBike;}
    double x{},z{},yaw{},speed{},engine{},combustionLoad{},wheel{},pitch{},pitchRate{},acceleration{};
    double shiftUnload{},missed{},lowWait{4.},highWait{2.};
    uint32_t random{0x584c3530u};
    Gear gear{Gear::Neutral};
    bool engineRunning{};
    double Wait(double a,double b){random^=random<<13;random^=random>>17;random^=random<<5;
        return std::lerp(a,b,double(random)/4294967296.);}
    bool Fires(double rpm){
        if(missed>0.){missed-=Tick;return false;}
        const auto& t=Tuning();
        if(rpm<=0.)return true;
        if(rpm<t.idleRpm+130.&&t.misfireLow>0.f&&(lowWait-=Tick*t.misfireLow*.01)<=0.)
            lowWait=Wait(3.,8.);
        else if(rpm>=7600.&&t.misfireHigh>0.f&&(highWait-=Tick*t.misfireHigh*.01)<=0.)
            highWait=Wait(1.,7.);
        else return true;
        missed=std::max(0.,120./std::max(600.,rpm)-Tick);return false;
    }
    void SetEngine(bool enabled){
        if(engineRunning==enabled)return;
        engineRunning=enabled;engine=enabled?Tuning().idleRpm/RpmPerRadSecond:0.;
        combustionLoad=0.;shiftUnload=missed=0.;
    }
    void Park(){speed=wheel=pitch=pitchRate=acceleration=0.;}
    double Rpm()const{return engine*RpmPerRadSecond;}
    double Step(const BikeCommand& input,double minX,double maxX,double minZ,double maxZ){
        const auto& t=Tuning();
        const double inertia=std::max(.03,double(t.inertia)),idle=t.idleRpm/RpmPerRadSecond;
        constexpr double limit=8000./RpmPerRadSecond,g=9.81,cgX=.58;
        const double h=std::clamp(double(t.wheelieCgHeight),.45,1.15);
        const double low=t.lowTorque*.01;
        const std::array curve{TorquePoint{1000.,7.5*low},TorquePoint{1900.,11.5*low},
            TorquePoint{3000.,27.*low},TorquePoint{4800.,39.},TorquePoint{6400.,35.},TorquePoint{7950.,25.}};
        if(gear!=input.gear)shiftUnload=.06;
        gear=input.gear;
        const double ratio=BikeReduction(gear),opening=std::clamp(input.clutch,0.,1.);
        const double before=speed;
        if(engineRunning){
            const double drag=shiftUnload>0.?inertia*(t.shiftDip/RpmPerRadSecond)/.06:0.;
            shiftUnload=std::max(0.,shiftUnload-Tick);
            const auto free=FreeCrank(engine,idle,input.throttle,TorqueAt(curve,Rpm()),
                inertia,1.25,.005,.27,1.6,limit,Tick,Fires(Rpm()),drag);
            engine=free.speed;combustionLoad=free.combustion/39.;
        }
        // Synchronize the two shaft inertias. At full engagement this is
        // an exact angular-momentum exchange, not a continuous slip cap.
        const bool locked=ratio>0.&&opening<=.02;
        if(ratio>0.&&opening<.999){
            const double match=(engine-wheel*ratio)/(1./inertia+ratio*ratio/WheelInertia);
            const double capacity=std::max(0.,double(t.clutchNm))*(1.-opening)*Tick;
            const double impulse=locked?match:std::clamp(match,-capacity,capacity);
            engine=std::max(0.,engine-impulse/inertia);
            wheel=std::max(0.,wheel+impulse*ratio/WheelInertia);
        }
        const double effective=WheelInertia+(locked?inertia*ratio*ratio:0.);
        wheel=std::max(0.,wheel-input.rearBrake*230.*Tick/effective);
        const double slip=wheel*Radius-speed;
        const double cx=cgX*std::cos(pitch)-h*std::sin(pitch);
        const double cy=cgX*std::sin(pitch)+h*std::cos(pitch);
        const double rearLoad=Mass*g*std::clamp(1.-cx/Wheelbase+
            acceleration*cy/(g*Wheelbase),.08,1.);
        // Finite grip peaks at low slip and declines into wheel spin.
        // These are tunable-model estimates, not a calibrated soil model.
        const double mu=(.70+.65*std::exp(-std::max(0.,std::abs(slip)-.8)/3.5))*
            std::min(1.,std::abs(slip)/.8);
        const double match=slip/(Radius*Radius/effective+1./Mass);
        const double impulse=std::copysign(std::min(std::abs(match),rearLoad*mu*Tick),slip);
        wheel=std::max(0.,wheel-impulse*Radius/effective);
        speed=std::max(0.,speed+impulse/Mass);
        if(locked)engine=wheel*ratio;
        // A locked engine at zero shaft speed stalls rather than sliding.
        if(engineRunning&&locked&&Rpm()<400.){engineRunning=false;combustionLoad=0.;}
        const double frontContact=1.-std::clamp(pitch/.035,0.,1.);
        speed=std::max(0.,ApplyRoadResistance(speed,34.+.45*speed*speed+input.frontBrake*1350.*frontContact,Mass,Tick));
        acceleration=(speed-before)/Tick;
        const double moment=Mass*(acceleration*cy-g*cx);
        const double pitchInertia=Mass*(cgX*cgX+h*h)+30.;
        pitchRate+=(moment/pitchInertia-2.8*pitchRate)*Tick;
        pitch+=pitchRate*Tick;
        if(pitch<=0.){pitch=0.;pitchRate=0.;}
        // Until full rigid-body falls exist, keep the rider inside a bounded
        // upright envelope rather than rotating the VR view through a crash.
        const double balanceLimit=std::max(.08,std::atan2(cgX,h)-.035);
        if(pitch>balanceLimit){pitch=balanceLimit;pitchRate=std::min(0.,pitchRate);}
        const double distance=(before+speed)*.5*Tick;
        const double rotation=distance*std::tan(input.steering)*frontContact/Wheelbase;
        const double nx=x+std::sin(yaw+rotation*.5)*distance,nz=z+std::cos(yaw+rotation*.5)*distance;
        if(nx<minX||nx>maxX||nz<minZ||nz>maxZ){Park();return 0.;}
        x=nx;z=nz;yaw=std::remainder(yaw+rotation,2.*Pi);
        return wheel*Tick;
    }
};
} // namespace OASIS::VehicleLab
