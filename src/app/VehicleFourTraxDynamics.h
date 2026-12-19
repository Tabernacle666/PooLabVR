#pragma once
#include "VehicleBigRedDynamics.h"
namespace OASIS::VehicleLab {
inline constexpr BigRedTuning FactoryFourTrax=[](){
    BigRedTuning t{};t.idleRpm=1150.f;t.inertia=.080f;t.clutchNm=32.f;
    t.volumeX1=1150.f;t.volumeX3=7200.f;return t;
}();
constexpr double FourTraxReduction(AtcGear gear){
    constexpr std::array ratios{(34./12.)*(40./21.),0.,49./12.,43./18.,37./23.,33./28.,28./33.};
    return (65./27.)*(19./13.)*(35./9.)*ratios[static_cast<unsigned>(gear)];
}
inline AtcSoilSetup FourTraxSoilSetup(){
    AtcSoilSetup s{};s.fourWheel=true;s.massKg=385.;s.wheelRadiusM=.3048;s.frontRadiusM=.2921;
    s.frontOffsetM=.619;s.rearOffsetM=-.619;s.frontTrackM=s.rearTrackM=.84;
    s.frontWidthM=.2032;s.rearWidthM=.2286;s.frontLoadFraction=.48;
    s.frontInertia=2.0;s.rearInertia=2.4;s.pitchInertia=145.;s.rollInertia=100.;s.yawInertia=145.;
    s.undersideClearanceM=.16;return s;
}
struct FourTraxDynamics {
    static constexpr double Pi=3.14159265358979323846;
    static constexpr double Tick=1./120.;
    static constexpr double radius=.3048;
    static constexpr double idleRpm=1150.;
    static constexpr double redlineRpm=7200.;
    static constexpr double idle=idleRpm/RpmPerRadSecond;
    double x{},z{},yaw{},speed{},engine{idle},combustionLoad{};
    AtcGear gear{AtcGear::Neutral};
    AtcSoilDrive firmDrive{FourTraxSoilSetup()};
    AtcSoilDrive* soilDrive{};
    AtcSoilDrive& Drive(){return soilDrive?*soilDrive:firmDrive;}
    const AtcSoilDrive& Drive()const{return soilDrive?*soilDrive:firmDrive;}
    void ChangeSoil(AtcSoilDrive* next,double yawChange){
        if(next==soilDrive)return;
        auto& previous=Drive();
        if(next)next->setup=FourTraxSoilSetup();
        auto& destination=next?*next:firmDrive;
        destination.ContinueFrom(previous,yawChange);
        previous.ClearContacts();
        soilDrive=next;
    }
    double rearOmega{}, frontOmega{}, lateralSpeed{}, yawRate{};
    double frontWheelDelta{}, rearWheelDelta{};
    bool axlesInitialized{};
    FrontImplementLoad implementLoad{};
    bool bladeAttached{},bladeUp{true};
    double bladeAngle{13.};
    double BladeCommandRadians()const{return (-8.+21.*bladeAngle/13.)*Pi/180.;}
    void SetBlade(bool on){
        bladeAttached=on;
        bladeUp=on;
        // Detached edge rests on the ground at zero mechanical angle.
        bladeAngle=on?13.:8.*13./21.;
    }
    // Measured in the simulation at the clutch, not inferred from throttle.
    double transmittedClutchNm{}, transmittedAxleNm{}, clutchSlipRadS{};

    // Ratio of front to rear angular speed at the locked transfer shaft.
    static constexpr double FrontRatio=(35./9.)/(38./10.);
    bool engineRunning{true},misfiring{};
    static void LockAxles(AtcSoilMotion& m,const AtcSoilSetup& s){
        const double w=(s.rearInertia*m.rearOmega+s.frontInertia*FrontRatio*m.frontOmega)/
            (s.rearInertia+s.frontInertia*FrontRatio*FrontRatio);
        m.rearOmega=w;m.frontOmega=w*FrontRatio;
    }
    double shiftClutch{1.};
    bool neutralTakeUp{};
    const BigRedTuning* settings{};
    const BigRedTuning& Tuning()const{return settings?*settings:FactoryFourTrax;}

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
            const bool atRedline=rpm>=7000.&&tune.misfireHigh>0.f;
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
            TorquePoint{1000.,13.5*low},TorquePoint{1400.,16.*low},TorquePoint{2200.,19.*low},
            TorquePoint{3000.,21.*low},TorquePoint{4300.,23.},TorquePoint{5200.,22.},
            TorquePoint{6200.,20.5},TorquePoint{7000.,17.},TorquePoint{7200.,15.5}
        };
        const double rpm=Rpm();
        const bool lowRange=gear==AtcGear::Reverse||gear==AtcGear::SuperLow||gear==AtcGear::First;
        // Selector and wet-clutch drag rise during engagement. The centrifugal
        // clutch still opens below take-up speed, so the ATC stays put at idle.
        // At the new inertia, 8.2 Nm gives a ~850 RPM neutral-to-drive
        // dip at closed throttle without changing centrifugal clutch capacity.
        const double dragPeak=neutralTakeUp?8.2*(tune.shiftDip/70.)*std::sqrt(inertia/.065):5.5;
        const double takeUpDrag=lowRange?dragPeak*(1.-shiftClutch)*(1.-Clamp((rpm-tune.idleRpm)/600.,0.,1.)):0.;
        const bool fires=ignition.Fires(rpm,tune);misfiring=!fires;
        // Intake vacuum falls rapidly as the throttle opens.
        const double closed=1.-Clamp(input.throttle,0.,1.);
        const double pumping=.24*closed*closed*closed;
        const auto free=FreeCrank(engine,idle,input.throttle,TorqueAt(curve,rpm),
            inertia,1.15,.006,pumping,.34,limit,Tick,fires,takeUpDrag);
        engine=free.speed;
        combustionLoad=free.combustion/23.;
    }

    void SetEngine(bool enabled) {
        if (engineRunning != enabled) {
            engineRunning = enabled;
            engine = enabled ? Tuning().idleRpm/RpmPerRadSecond : 0.;
            combustionLoad = 0.;
            shiftClutch = 1.;
            neutralTakeUp=false;
            ignition.missedCycle=0.;misfiring=false;
        }
    }

    // TRX300FW: 239 kg dry; equipped mass and clutch calibration are estimates.
    double Step(AtcCommand input,double minX,double maxX,double minZ,double maxZ,double waterDepth,double roadPitch=0.) {
        firmDrive.SetRoadPlane(0.,roadPitch,0.,yaw,waterDepth);
        return Step(input,minX,maxX,minZ,maxZ);
    }
    double Step(AtcCommand input,double minX,double maxX,double minZ,double maxZ) {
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
        const double reduction=FourTraxReduction(gear)*(gear==AtcGear::Reverse?-1.:1.);
        frontWheelDelta=rearWheelDelta=0.;
        transmittedClutchNm=transmittedAxleNm=clutchSlipRadS=0.;
        AtcSoilMotion motion{x,z,yaw,speed,lateralSpeed,yawRate,rearOmega,frontOmega};
        auto& drive=Drive();
        if(!axlesInitialized){
            if(rearOmega==0.&&frontOmega==0.){
                motion.rearOmega=speed/radius;
                motion.frontOmega=motion.rearOmega*FrontRatio;
            }
            axlesInitialized=true;
        }
        const double beforeRear=motion.rearOmega,beforeFront=motion.frontOmega;
        if(engineRunning){
            StepCrank(input);
            double driveSpeed=motion.rearOmega*radius;
            const double backDrivenRpm=driveSpeed*reduction/radius*RpmPerRadSecond;
            const double engagement=Clamp((std::max(Rpm(),backDrivenRpm)-1450.)/1200.,0.,1.);
            // The physical-contact solver uses axle inertia on every surface.
            // Crank coupling uses the reflected inertia of both linked axles.
            const double drivenMass=(drive.setup.rearInertia+drive.setup.frontInertia*FrontRatio*FrontRatio)/(radius*radius);
            const double beforeCouple=engine;
            clutchSlipRadS=engine-driveSpeed*reduction/radius;
            CoupleCrank(engine,driveSpeed,reduction,radius,inertia,drivenMass,tune.clutchNm*engagement*shiftClutch,Tick);
            transmittedClutchNm=(beforeCouple-engine)*inertia/Tick;
            transmittedAxleNm=transmittedClutchNm*reduction;
            motion.rearOmega=driveSpeed/radius;motion.frontOmega=motion.rearOmega*FrontRatio;
        }
        // Bristle displacement uses the shaft speed after clutch take-up
        // and before contact reaction. Use the same phase for the tread when
        // the head is packed. The post-contact impulse belongs to next tick.
        const double treadOmega=motion.rearOmega;
        if(bladeAttached){
            constexpr double step=Tick*13./1.12668;
            bladeAngle+=std::clamp((bladeUp?13.:0.)-bladeAngle,-step,step);
        }
        if(bladeAttached&&bladeAngle<12.99&&soilDrive){
            const double a=BladeCommandRadians();
            const double fore=.30+1.268*std::cos(a)+.205*std::sin(a);
            const double height=.205*(1.-std::cos(a))+1.268*std::sin(a);
            drive.Resolve(motion,input.steering,input.front,input.rear,Tick,fore,height,1.2192);
        }else drive.Resolve(motion,input.steering,input.front,input.rear,Tick,0.,0.,0.,implementLoad);
        LockAxles(motion,drive.setup);
        rearOmega=motion.rearOmega;frontOmega=motion.frontOmega;
        rearWheelDelta=(beforeRear+rearOmega)*.5*Tick;
        frontWheelDelta=(beforeFront+frontOmega)*.5*Tick;
        if(std::isfinite(implementLoad.advanceLimit)){
            rearWheelDelta=treadOmega*Tick;
            frontWheelDelta=rearWheelDelta*FrontRatio;
        }
        if(motion.x<minX||motion.x>maxX||motion.z<minZ||motion.z>maxZ){
            speed=lateralSpeed=yawRate=0.;return rearWheelDelta;
        }
        drive.AdvanceTread(motion,input.steering,frontWheelDelta,rearWheelDelta);
        x=motion.x;z=motion.z;yaw=motion.yaw;
        speed=motion.forwardMps;lateralSpeed=motion.lateralMps;yawRate=motion.yawRate;
        return rearWheelDelta;
    }
    double Rpm() const {return engine*30./Pi;}
};

// Driver's selector only. All changes still pass through the original
// centrifugal clutch, shift dog, reduction and locked-axle solution.
struct FourTraxAutomatic {
    static constexpr double reverseDelay=.325,forwardDelay=.125,stopped=.05;
    int pending{};
    double neutralTime{},shiftWait{};
    AtcCommand Select(const FourTraxDynamics& q,AtcCommand pedals,bool allowReverse=true){
        using G=AtcGear;
        constexpr double dt=FourTraxDynamics::Tick;
        shiftWait=std::max(0.,shiftWait-dt);
        const double gas=pedals.throttle>.05?pedals.throttle:0.;
        const double brake=pedals.front>.05?pedals.front:0.;
        const bool canBack=allowReverse&&pedals.rear==0.;
        const int intent=brake>0.?(canBack&&gas==0.?-1:0):gas>0.?1:0;
        AtcCommand out{pedals.steering,0.,brake,pedals.rear,q.gear};
        if(intent!=pending){pending=intent;neutralTime=0.;}
        if(!q.engineRunning){*this={};out.gear=G::Neutral;return out;}
        const bool rest=std::abs(q.speed)<=stopped;
        const int direction=q.gear==G::Neutral?0:q.gear==G::Reverse?-1:1;
        if(intent&&intent!=direction){
            // Brake first. A held front brake becomes a proportional reverse
            // pedal only after the neutral dwell. Keep the rear pedal independent.
            out.front=out.rear=intent>0?gas:brake;
            if(!rest&&q.speed*intent<0.){neutralTime=0.;return out;}
            out.gear=G::Neutral;
            neutralTime+=dt;
            if(neutralTime<=(intent<0?reverseDelay:forwardDelay)+1.e-9)return out;
            out.gear=intent<0?G::Reverse:G::First;
            neutralTime=0.;shiftWait=.5;
        }else if(!intent&&rest){
            out.gear=G::Neutral;
            return out;
        }
        if(intent){
            out.throttle=intent>0?gas:brake;
            out.front=0.;out.rear=pedals.rear;
        }
        if(out.gear<G::SuperLow||shiftWait>0.)return out;
        // Ground speed keeps spinning wheels from climbing the gearbox.
        const double roadRpm=std::max(0.,q.speed)*FourTraxReduction(q.gear)*
                             RpmPerRadSecond/FourTraxDynamics::radius;
        if(q.gear<G::Fourth&&q.Rpm()>4000.+1850.*gas&&roadRpm>3500.+1600.*gas&&gas>0.){
            out.gear=AtcShift(q.gear,1,q.speed);
        }else if(q.gear>G::First&&roadRpm<2200.+850.*gas){
            out.gear=AtcShift(q.gear,-1,q.speed);
        }else if(q.gear==G::First&&q.implementLoad.drag>300.&&gas>.25&&roadRpm<1650.){
            out.gear=G::SuperLow;
        }
        if(out.gear!=q.gear)shiftWait=.45;
        return out;
    }
};

}

