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

// Driver's selector only. All changes still pass through the original
// centrifugal clutch, shift dog, reduction and locked-axle solution.
struct AtcAutomatic {
    static constexpr double reverseDelay=.325,forwardDelay=.125,stopped=.05;
    int pending{};
    double neutralTime{},shiftWait{},followerGas{};
    // The following rider rolls the lever on over the selector's settling
    // interval. Ease off when tread slip outruns the vehicle. Never filter
    // the player's lever, or delay the following rider's brake request.
    template<class Dynamics> AtcCommand FollowPedals(const Dynamics& q,AtcCommand request,double dt){
        const double wheel=q.rearOmega*q.radius;
        const double slip=std::max(0.,wheel-std::max(0.,q.speed));
        const double launchSpeed=Dynamics::clutchStart*q.radius/(RpmPerRadSecond*q.Reduction(AtcGear::SuperLow));
        const double grip=launchSpeed/(launchSpeed+slip);
        followerGas=std::min(request.throttle*grip,followerGas+dt/shiftSettle);
        request.throttle=followerGas;
        return request;
    }
    static constexpr double shiftSettle=.5;
    template<class Dynamics> AtcCommand Select(const Dynamics& q,AtcCommand pedals,bool allowReverse,double reduction){
        using G=AtcGear;
        constexpr double dt=Dynamics::Tick;
        shiftWait=std::max(0.,shiftWait-dt);
        const double gas=pedals.throttle>.05?pedals.throttle:0.;
        const double brake=pedals.front>.05?pedals.front:0.;
        const bool canBack=allowReverse&&pedals.rear==0.;
        const int intent=gas>0.?1:brake>0.&&canBack?-1:0;
        AtcCommand out{pedals.steering,0.,brake,pedals.rear,q.gear};
        if(intent!=pending){pending=intent;neutralTime=0.;}
        if(!q.engineRunning){*this={};out.gear=G::Neutral;return out;}
        const bool rest=std::abs(q.speed)<=stopped;
        const int direction=q.gear==G::Neutral?0:q.gear==G::Reverse?-1:1;
        // Evaluate the candidate on ground speed, independent of wheel spin.
        const auto available=[&](G gear,double opening,bool launch){
            const double ratio=q.Reduction(gear);
            const double rpm=std::max(0.,gear==G::Reverse?-q.speed:q.speed)*ratio*RpmPerRadSecond/Dynamics::radius;
            // At take-up only enough clutch pressure to carry the road
            // load is needed. Full lock overstates pumping loss at low gas.
            const double required=launch?q.Resistance(gear==G::Reverse?-1:1)*Dynamics::radius/ratio:0.;
            const double takeUp=Dynamics::clutchStart+1200.*Clamp(required/q.Tuning().clutchNm,0.,1.);
            const double crank=launch?std::max(rpm,takeUp):rpm;
            const double capacity=q.Tuning().clutchNm*Clamp((crank-Dynamics::clutchStart)/1200.,0.,1.);
            const double closed=1.-opening;
            const auto free=FreeCrank(crank/RpmPerRadSecond,q.Tuning().idleRpm/RpmPerRadSecond,
                opening,TorqueAt(q.Curve(),crank),q.Tuning().inertia,1.15,.006,.24*closed*closed*closed,
                .34,Dynamics::redlineRpm/RpmPerRadSecond,dt);
            const double net=(free.speed-crank/RpmPerRadSecond)*q.Tuning().inertia/dt;
            // Do not upshift into sustained clutch slip at the requested load.
            if(gear>q.gear&&!launch&&capacity<net)return 0.;
            return std::min(launch?double(q.Tuning().clutchNm):capacity,net)*ratio;
        };
        // Only a slope that can overcome rolling resistance on its own
        // warrants the reduction gear. Ignore suspension load noise.
        const bool climb=intent>0&&q.Resistance(-1)==0.&&q.Resistance(1)>0.;
        if(intent&&intent!=direction){
            // Brake first. A held front brake becomes a proportional reverse
            // pedal only after the neutral dwell. Keep the rear pedal independent.
            // The left lever never commands the rear caliper. Opposing
            // throttle while reversing also slows through the front brake.
            if(intent>0&&q.speed<0.)out.front=std::max(brake,gas);
            // Rolling back during take-up on a grade must not keep
            // resetting the forward selector. A reverse gear still has
            // to come to rest before changing direction.
            const bool uphill=climb&&direction==0;
            if(!rest&&q.speed*intent<0.&&!uphill){neutralTime=0.;return out;}
            out.gear=G::Neutral;
            neutralTime+=dt;
            if(neutralTime<=(intent<0?reverseDelay:forwardDelay)+1.e-9)return out;
            G launch=intent<0?G::Reverse:G::First;
            // Prefer the reduction gear on a climb until first can
            // actually pull with the clutch fully engaged.
            if(uphill&&
               available(G::SuperLow,gas,true)>q.Resistance(1)*Dynamics::radius&&
               q.speed*q.Reduction(G::First)*RpmPerRadSecond/Dynamics::radius<Dynamics::clutchStart)
                launch=G::SuperLow;
            if(available(launch,intent<0?brake:gas,true)<=q.Resistance(intent)*Dynamics::radius)return out;
            out.gear=launch;
            neutralTime=0.;shiftWait=shiftSettle;
        }else if(!intent&&rest){
            out.gear=G::Neutral;
            return out;
        }
        if(intent){
            out.throttle=intent>0?gas:brake;
            out.front=intent>0?brake:0.;
        }
        if(out.gear<G::SuperLow||shiftWait>0.)return out;
        const double demand=q.Resistance(1)*Dynamics::radius;
        const auto higher=AtcShift(q.gear,1,q.speed);
        const auto lower=AtcShift(q.gear,-1,q.speed);
        const double roadRpm=std::max(0.,q.speed)*reduction*RpmPerRadSecond/Dynamics::radius;
        if(q.gear<G::Fourth&&intent>0&&available(higher,gas,false)>demand)
            out.gear=higher;
        else if(q.gear==G::First&&climb&&roadRpm<Dynamics::clutchStart&&
                available(G::SuperLow,gas,true)>demand)out.gear=G::SuperLow;
        else if(q.gear>G::First&&(roadRpm<=Dynamics::clutchStart||
                (gas>0.&&available(q.gear,gas,false)<=demand&&available(lower,gas,false)>demand)))
            out.gear=lower;
        if(out.gear!=q.gear)shiftWait=.45;
        return out;
    }
};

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

    bool unlocked{};
    static constexpr auto Reduction=AtcReduction;
    static constexpr double clutchStart=1250.;
    auto Curve()const{
        const double low=Tuning().lowTorque*.01;
        return std::array{
            TorquePoint{1200.,std::min(22.,15.5*low)}, TorquePoint{2200.,std::min(22.,17.*low)}, TorquePoint{3000.,std::min(22.,18.*low)},
            TorquePoint{4700.,22.}, TorquePoint{6300.,21.}, TorquePoint{7750.,18.}
        };
    }
    double Resistance(int direction)const{
        const auto* d=soilDrive;
        return d?std::max(0.,d->resistanceN+direction*d->gradeN):38.+.58*speed*speed;
    }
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
        const double idle=tune.idleRpm/RpmPerRadSecond;
        constexpr double limit=redlineRpm/RpmPerRadSecond;
        const auto curve=Curve();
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
            soilDrive->openDifferential=unlocked;
            soilDrive->Resolve(motion,input.steering,input.front,input.rear,Tick);
            rearOmega=motion.rearOmega;frontOmega=motion.frontOmega;
            rearWheelDelta=(beforeRear+rearOmega)*.5*Tick;
            frontWheelDelta=(beforeFront+frontOmega)*.5*Tick;
            if(motion.x<minX||motion.x>maxX||motion.z<minZ||motion.z>maxZ){
                speed=lateralSpeed=yawRate=0.;return rearWheelDelta;
            }
            soilDrive->AdvanceTread(motion,input.steering,frontWheelDelta,rearWheelDelta,Tick);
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
        rearOmega=input.rear>=1.?0.:speed/radius;
        frontOmega=input.front>=1.?0.:speed/radius;
        rearWheelDelta=input.rear>=1.?0.:distance/radius;
        frontWheelDelta=input.front>=1.?0.:distance/radius;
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
