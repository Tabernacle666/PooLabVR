#pragma once
#include "VehicleLabControls.h"
#include "VehicleDrivetrain.h"
#include "BigRedTuning.h"
#include "VehicleBigRedSoil.h"
#include <algorithm>
#include <cmath>
#include <cstdint>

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

// Gamepad pedals. Brake to zero before changing direction, use ground
// speed for shifts so a spinning rear wheel cannot trigger an upshift.
inline AtcCommand LocalAutomatic(AtcGear gear,double speed,double steer,double rt,double lt,bool parked){
    using G=AtcGear;
    const bool reverse=lt>.05&&rt<=.05,forward=rt>.05&&lt<=.05;
    if(parked||(rt>.05&&lt>.05))return {steer,0.,1.,1.,G::Neutral};
    if(!reverse&&!forward)return {steer,0.,0.,0.,std::abs(speed)<.12?G::Neutral:gear};
    const double pedal=reverse?lt:rt;
    if((reverse&&speed>.12)||(forward&&speed<-.12))return {steer,0.,pedal,pedal,G::Neutral};
    if(reverse)return {steer,pedal,0.,0.,G::Reverse};
    if(gear<G::First)gear=G::First;
    if(gear==G::First&&speed>6.1)gear=G::Second;
    else if(gear==G::Second&&speed>9.1)gear=G::Third;
    else if(gear==G::Third&&speed>12.6)gear=G::Fourth;
    else if(gear==G::Fourth&&speed<10.5)gear=G::Third;
    else if(gear==G::Third&&speed<7.5)gear=G::Second;
    else if(gear==G::Second&&speed<4.7)gear=G::First;
    return {steer,pedal,0.,0.,gear};
}

// A parked chassis never advances a tyre, touches a soil chart or
// consumes a walking trigger. Keep the actual crank and ignition alive.
template<class Vehicle,class Auxiliary>
inline void ParkLocalEngine(Vehicle& v,int64_t now,int64_t& previous,double& accumulated,
                            unsigned& ticks,Auxiliary auxiliary){
    v.SetEngine(true);
    v.gear=AtcGear::Neutral;
    v.speed=v.lateralSpeed=v.yawRate=v.frontOmega=v.rearOmega=0.;
    v.frontWheelDelta=v.rearWheelDelta=0.;
    v.transmittedClutchNm=v.transmittedAxleNm=v.clutchSlipRadS=0.;
    v.neutralTakeUp=false;v.shiftClutch=1.;
    if(previous)accumulated+=std::clamp(double(now-previous)*1.e-9,0.,.1);
    previous=now;
    while(accumulated>=Vehicle::Tick){
        accumulated-=Vehicle::Tick;
        v.StepCrank({});
        auxiliary();
        ++ticks;
    }
}

struct AtcDynamics {
    static constexpr double Pi=3.14159265358979323846;
    static constexpr double Tick=1./120.;
    static constexpr double radius=.3175;
    static constexpr double idleRpm=920.;
    static constexpr double redlineRpm=7800.;
    static constexpr double idle=idleRpm/RpmPerRadSecond;
    double x{},z{},yaw{},speed{},engine{idle},combustionLoad{};
    AtcGear gear{AtcGear::Neutral};
    AtcSoilDrive* soilDrive{};
    double rearOmega{}, frontOmega{}, lateralSpeed{}, yawRate{};
    double frontWheelDelta{}, rearWheelDelta{};
    bool soilDriving{};
    // Measured in the simulation at the clutch, not inferred from throttle.
    double transmittedClutchNm{}, transmittedAxleNm{}, clutchSlipRadS{};

    bool engineRunning{true};
    double shiftClutch{1.};
    bool neutralTakeUp{};
    const BigRedTuning* settings{};
    const BigRedTuning& Tuning()const{return settings?*settings:FactoryBigRed;}

    // Timers count only while operating in their respective range.
    struct Ignition {
        std::uint32_t seed{0x9e3779b9u};
        double idleWait{Wait(.7,2.)}, redlineWait{Wait(.25,1.25)};
        double missedCycle{};

        double Wait(double min,double max) {
            seed^=seed<<13;
            seed^=seed>>17;
            seed^=seed<<5;
            return std::lerp(min,max,double(seed)/4294967296.);
        }

        bool Fires(double rpm,const BigRedTuning& tune) {
            if(missedCycle>0.){
                missedCycle-=Tick;
                return false;
            }
            if(rpm<=0.)return true; // No rotating combustion cycle to skip.
            const bool atIdle=rpm<=tune.idleRpm+130.&&tune.misfireLow>0.f;
            const bool atRedline=rpm>=7200.&&tune.misfireHigh>0.f;
            // Bound the skipped interval during near-stall recovery.
            const double cycle=120./std::max(rpm,600.);
            if(atIdle&&(idleWait-=Tick*tune.misfireLow*.01)<=0.){
                idleWait=std::max(0.,Wait(.7,2.)-cycle*tune.misfireLow*.01);
            }else if(atRedline&&(redlineWait-=Tick*tune.misfireHigh*.01)<=0.){
                redlineWait=std::max(0.,Wait(.25,1.25)-cycle*tune.misfireHigh*.01);
            }else return true;
            // One skipped combustion cycle on the four-stroke single.
            missedCycle=cycle-Tick;
            return false;
        }
    } ignition;

    // Same combustion, inertia and governor with or without a rider.
    void StepCrank(const AtcCommand& input){
        const auto& tune=Tuning();
        const double inertia=tune.inertia;
        const double idle=tune.idleRpm/RpmPerRadSecond;
        constexpr double limit=redlineRpm/RpmPerRadSecond;
        const double low=tune.lowTorque*.01;
        const std::array curve{
            TorquePoint{1200.,std::min(22.,15.5*low)}, TorquePoint{2200.,std::min(22.,17.*low)}, TorquePoint{3000.,std::min(22.,18.*low)},
            TorquePoint{4700.,22.}, TorquePoint{6300.,21.}, TorquePoint{7750.,18.}
        };
        const double rpm=Rpm();
        const bool lowRange=gear==AtcGear::Reverse||gear==AtcGear::SuperLow||gear==AtcGear::First;
        // Selector and wet-clutch drag rise during engagement. The centrifugal
        // clutch still opens below take-up speed, so the ATC stays put at idle.
        // At the new inertia, 8.2 Nm gives a ~850 RPM neutral-to-drive
        // dip at closed throttle without changing centrifugal clutch capacity.
        const double dragPeak=neutralTakeUp?8.2*(tune.shiftDip/70.)*std::sqrt(inertia/.065):5.5;
        const double takeUpDrag=lowRange?dragPeak*(1.-shiftClutch)*(1.-Clamp((rpm-tune.idleRpm)/600.,0.,1.)):0.;
        const bool fires=ignition.Fires(rpm,tune);
        // Intake vacuum falls rapidly as the throttle opens.
        const double closed=1.-Clamp(input.throttle,0.,1.);
        const double pumping=.24*closed*closed*closed;
        const auto free=FreeCrank(engine,idle,input.throttle,TorqueAt(curve,rpm),
            inertia,1.15,.006,pumping,.34,limit,Tick,fires,takeUpDrag);
        engine=free.speed;
        combustionLoad=free.combustion/22.;
    }

    void SetEngine(bool enabled) {
        if (engineRunning != enabled) {
            engineRunning = enabled;
            engine = enabled ? Tuning().idleRpm/RpmPerRadSecond : 0.;
            combustionLoad = 0.;
            shiftClutch = 1.;
            neutralTakeUp=false;
            ignition.missedCycle=0.;
        }
    }

    // Dry mass is 184 kg. Loaded mass, clutch engagement and torque curve
    // are lab estimates. Without an installed soil drive the original
    // rolling solution is unchanged; an installed drive owns all support.
    double Step(AtcCommand input,double minX,double maxX,double minZ,double maxZ,double waterDepth=0.) {
        constexpr double mass=266.;
        const auto& tune=Tuning();
        const double inertia=tune.inertia;
        if(gear!=input.gear){
            neutralTakeUp=gear==AtcGear::Neutral&&
                (input.gear==AtcGear::Reverse||input.gear==AtcGear::SuperLow||input.gear==AtcGear::First);
            shiftClutch=0.;
        }
        gear=input.gear;
        // The selector unloads the semi-automatic clutch. As it returns,
        // friction transfers torque according to the actual shaft speed difference.
        shiftClutch+=(1.-shiftClutch)*(1.-std::exp(-Tick/.14));
        const double reduction=AtcReduction(gear)*(gear==AtcGear::Reverse?-1.:1.);
        const double before=speed;
        frontWheelDelta=rearWheelDelta=0.;
        transmittedClutchNm=transmittedAxleNm=clutchSlipRadS=0.;
        AtcSoilMotion motion{x,z,yaw,speed,lateralSpeed,yawRate,rearOmega,frontOmega};
        // Do not change integrators when a tire crosses a material boundary.
        // Firm and soft fractions are resolved by the same contact solver.
        const bool soft=soilDrive!=nullptr;
        if(soft&&!soilDriving){
            motion.rearOmega=motion.frontOmega=speed/radius;
            motion.lateralMps=0.;motion.yawRate=speed*std::tan(input.steering)/1.237;
        }else if(!soft&&soilDriving){
            if(soilDrive)soilDrive->ClearContacts();
            lateralSpeed=yawRate=0.;
        }
        soilDriving=soft;
        const double beforeRear=motion.rearOmega,beforeFront=motion.frontOmega;
        if(engineRunning){
            StepCrank(input);
            double driveSpeed=soft?motion.rearOmega*radius:speed;
            const double backDrivenRpm=driveSpeed*reduction/radius*RpmPerRadSecond;
            const double engagement=Clamp((std::max(Rpm(),backDrivenRpm)-1250.)/1200.,0.,1.);
            // The physical-contact solver uses axle inertia on every surface.
            // Crank coupling, gear ratios and clutch remain shared.
            const double drivenMass=soft?soilDrive->setup.rearInertia/(radius*radius):mass;
            const double beforeCouple=engine;
            clutchSlipRadS=engine-driveSpeed*reduction/radius;
            CoupleCrank(engine,driveSpeed,reduction,radius,inertia,drivenMass,tune.clutchNm*engagement*shiftClutch,Tick);
            transmittedClutchNm=(beforeCouple-engine)*inertia/Tick;
            transmittedAxleNm=transmittedClutchNm*reduction;
            if(soft)motion.rearOmega=driveSpeed/radius;else speed=driveSpeed;
        }
        if(soft){
            soilDrive->Resolve(motion,input.steering,input.front,input.rear,Tick);
            rearOmega=motion.rearOmega;frontOmega=motion.frontOmega;
            rearWheelDelta=(beforeRear+rearOmega)*.5*Tick;
            frontWheelDelta=(beforeFront+frontOmega)*.5*Tick;
            if(motion.x<minX||motion.x>maxX||motion.z<minZ||motion.z>maxZ){
                speed=lateralSpeed=yawRate=0.;return rearWheelDelta;
            }
            soilDrive->AdvanceTread(motion,input.steering,frontWheelDelta,rearWheelDelta);
            x=motion.x;z=motion.z;yaw=motion.yaw;
            speed=motion.forwardMps;lateralSpeed=motion.lateralMps;yawRate=motion.yawRate;
            return rearWheelDelta;
        }
        const double wetArea=.84*std::min(waterDepth,.79);
        const double resist=38.+(.58+500.*wetArea)*speed*speed+1400.*input.front+850.*input.rear;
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
        rearOmega=frontOmega=speed/radius;
        rearWheelDelta=frontWheelDelta=distance/radius;
        return rearWheelDelta;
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
