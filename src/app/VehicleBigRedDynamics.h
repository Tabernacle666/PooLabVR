#pragma once
#include "VehicleLabControls.h"
#include "VehicleDrivetrain.h"
#include <algorithm>
#include <cmath>

namespace OASIS::VehicleLab {

enum class AtcGear { Reverse, Neutral, SuperLow, First, Second, Third, Fourth };

struct AtcCommand {
    double steering{}, throttle{}, front{}, rear{};
    AtcGear gear{AtcGear::Neutral};
};

constexpr double AtcReduction(AtcGear gear) {
    // Honda ATC250ES shop manual, General Information. The final drive
    // is the product of the shaft reduction and the rear bevel gears.
    constexpr std::array ratios{(34./12.)*(44./17.),0.,49./12.,43./18.,37./23.,33./28.,29./32.};
    return (65./27.)*(19./13.)*(35./9.)*ratios[static_cast<unsigned>(gear)];
}

constexpr AtcGear AtcShift(AtcGear gear,int step,double speed) {
    const bool stopped=speed>-.5/3.6 && speed<.5/3.6;
    if(step==0)return gear;
    if(gear==AtcGear::Reverse)return stopped&&step>0?AtcGear::Neutral:gear;
    if(gear==AtcGear::Neutral && step<0)return stopped?AtcGear::Reverse:gear;
    return static_cast<AtcGear>(std::clamp(
        static_cast<int>(gear)+(step>0?1:-1),int(AtcGear::Neutral),int(AtcGear::Fourth)));
}

struct AtcDynamics {
    static constexpr double Pi=3.14159265358979323846;
    static constexpr double Tick=1./120.;
    static constexpr double radius=.3175;
    static constexpr double idle=1400.*Pi/30.;
    double x{},z{},yaw{},speed{},engine{idle},combustionLoad{};
    AtcGear gear{AtcGear::Neutral};

    bool engineRunning{true};
    double shiftClutch{1.};

    void SetEngine(bool enabled) {
        if (engineRunning != enabled) {
            engineRunning = enabled;
            engine = enabled ? idle : 0.;
            combustionLoad = 0.;
            shiftClutch = 1.;
        }
    }

    // Dry mass is 184 kg. Loaded mass, clutch engagement and torque curve
    // are lab estimates. Signed axle travel also drives the front wheel.
    double Step(AtcCommand input,double minX,double maxX,double minZ,double maxZ) {
        constexpr double mass=266.;
        constexpr double inertia=.09;
        constexpr double limit=7800./RpmPerRadSecond;
        constexpr std::array curve{
            TorquePoint{1200.,5.4}, TorquePoint{2200.,7.4}, TorquePoint{3000.,15.},
            TorquePoint{4700.,22.}, TorquePoint{6300.,21.}, TorquePoint{7750.,18.}
        };
        if(gear!=input.gear)shiftClutch=0.;
        gear=input.gear;
        // The selector unloads the semi-automatic clutch. As it returns,
        // friction transfers torque according to the actual shaft speed difference.
        shiftClutch+=(1.-shiftClutch)*(1.-std::exp(-Tick/.14));
        const double reduction=AtcReduction(gear)*(gear==AtcGear::Reverse?-1.:1.);
        const double before=speed;
        if(engineRunning){
            const auto free=FreeCrank(engine,idle,input.throttle,TorqueAt(curve,Rpm()),
                inertia,1.15,.006,.24,1.4,limit,Tick);
            engine=free.speed;
            combustionLoad=free.combustion/22.;
            const double backDrivenRpm=speed*reduction/radius*RpmPerRadSecond;
            const double engagement=Clamp((std::max(Rpm(),backDrivenRpm)-1650.)/950.,0.,1.);
            CoupleCrank(engine,speed,reduction,radius,inertia,mass,29.*engagement*shiftClutch,Tick);
        }
        const double resist=38.+.58*speed*speed+1400.*input.front+850.*input.rear;
        const double nextSpeed=ApplyRoadResistance(speed,resist,mass,Tick);
        const double distance=(before+nextSpeed)*.5*Tick;
        const double turn=distance*std::tan(input.steering)/1.237;
        const double nextX=x+std::sin(yaw+turn*.5)*distance;
        const double nextZ=z+std::cos(yaw+turn*.5)*distance;
        if(nextX<minX||nextX>maxX||nextZ<minZ||nextZ>maxZ){speed=0.;return 0.;}
        speed=nextSpeed;
        x=nextX;
        z=nextZ;
        yaw=std::remainder(yaw+turn,2.*Pi);
        return distance/radius;
    }
    double Rpm() const {return engine*30./Pi;}
};

inline constexpr double AtcDemoSeconds=32.;
constexpr AtcCommand AtcDemo(double t) {
    if(t<2.)return {};
    if(t<7.)return {.04,Clamp((t-2.)*.6,0.,.44),0.,0.,AtcGear::SuperLow};
    if(t<13.)return {.08,.53,0.,0.,AtcGear::First};
    if(t<19.)return {-.07,.58,0.,0.,AtcGear::Second};
    if(t<24.)return {0,0,.7,.6,AtcGear::Second};
    if(t<25.)return {0,0,0,.7,AtcGear::Neutral};
    if(t<29.)return {0,.37,0,0,AtcGear::Reverse};
    if(t<31.)return {0,0,.6,.8,AtcGear::Reverse};
    return {0,0,0,.6,AtcGear::Neutral};
}
} // namespace OASIS::VehicleLab
