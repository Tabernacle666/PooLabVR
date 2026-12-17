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
    AtcSoilDrive* soilDrive{};
    double rearOmega{}, frontOmega{}, lateralSpeed{}, yawRate{};
    double frontWheelDelta{}, rearWheelDelta{};
    bool soilDriving{};
    // Measured in the simulation at the clutch, not inferred from throttle.
    double transmittedClutchNm{}, transmittedAxleNm{}, clutchSlipRadS{};

    // Ratio of front to rear angular speed at the locked transfer shaft.
    static constexpr double FrontRatio=(35./9.)/(38./10.);
    bool engineRunning{true},misfiring{};
    float bladeAngle{13.f}; // raised by default, degrees
    // Lowering pays out the winch below wheel-rest height; the free
    // hinge is then stopped by the solid substrate instead of the tires.
    double BladeCommandRadians()const{return (-8.+21.*bladeAngle/13.)*Pi/180.;}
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
    double Step(AtcCommand input,double minX,double maxX,double minZ,double maxZ,double waterDepth=0.,double roadPitch=0.) {
        constexpr double mass=385.; // equipped ATV + rider, lab estimate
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
        const double before=speed;
        frontWheelDelta=rearWheelDelta=0.;
        transmittedClutchNm=transmittedAxleNm=clutchSlipRadS=0.;
        AtcSoilMotion motion{x,z,yaw,speed,lateralSpeed,yawRate,rearOmega,frontOmega};
        // Do not change integrators when a tire crosses a material boundary.
        // Firm and soft fractions are resolved by the same contact solver.
        const bool soft=soilDrive!=nullptr;
        if(soft&&!soilDriving){
            motion.rearOmega=speed/radius;motion.frontOmega=motion.rearOmega*FrontRatio;
            motion.lateralMps=0.;motion.yawRate=speed*std::tan(input.steering)/1.238;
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
            const bool fires=ignition.Fires(rpm,tune);misfiring=!fires;
            // Intake vacuum falls rapidly as the throttle opens.
            const double closed=1.-Clamp(input.throttle,0.,1.);
            const double pumping=.24*closed*closed*closed;
            const auto free=FreeCrank(engine,idle,input.throttle,TorqueAt(curve,rpm),
                inertia,1.15,.006,pumping,.34,limit,Tick,fires,takeUpDrag);
            engine=free.speed;
            combustionLoad=free.combustion/23.;
            double driveSpeed=soft?motion.rearOmega*radius:speed;
            const double backDrivenRpm=driveSpeed*reduction/radius*RpmPerRadSecond;
            const double engagement=Clamp((std::max(Rpm(),backDrivenRpm)-1450.)/1200.,0.,1.);
            // The physical-contact solver uses axle inertia on every surface.
            // Crank coupling uses the reflected inertia of both linked axles.
            const double drivenMass=soft?(soilDrive->setup.rearInertia+soilDrive->setup.frontInertia*FrontRatio*FrontRatio)/(radius*radius):mass;
            const double beforeCouple=engine;
            clutchSlipRadS=engine-driveSpeed*reduction/radius;
            CoupleCrank(engine,driveSpeed,reduction,radius,inertia,drivenMass,tune.clutchNm*engagement*shiftClutch,Tick);
            transmittedClutchNm=(beforeCouple-engine)*inertia/Tick;
            transmittedAxleNm=transmittedClutchNm*reduction;
            if(soft){motion.rearOmega=driveSpeed/radius;motion.frontOmega=motion.rearOmega*FrontRatio;}else speed=driveSpeed;
        }
        if(soft){
            const double a=BladeCommandRadians();
            const double fore=.30+1.268*std::cos(a)+.205*std::sin(a);
            const double height=.205*(1.-std::cos(a))+1.268*std::sin(a);
            soilDrive->Resolve(motion,input.steering,input.front,input.rear,Tick,fore,height,bladeAngle<12.99f?1.2192:0.);
            LockAxles(motion,soilDrive->setup);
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
        const double nextSpeed=ApplyRoadResistance(speed+9.81*std::sin(roadPitch)*Tick,resist,mass,Tick);
        const double distance=(before+nextSpeed)*.5*Tick;
        const double turn=distance*std::tan(input.steering)/1.238;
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

}
