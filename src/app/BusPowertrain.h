#pragma once
#include <algorithm>
#include <cmath>

namespace OASIS::FSeries94 {
// Ford 1990 medium/heavy data book, 170 hp engine and AT-545 diesel.
// Net 403 lb-ft at 1800 rpm, 167 hp at 2600, stall ratio 1.72.
// Ford 1991 Data Book, Clutch-Driveline-Transmissions pp. 19-20:
// AT545 ratios, diesel converter 1.72, available 4.30 axle (28,500 lb GVW).
// TC-290 stall Kp=80.8 rpm/sqrt(Nm), Allison AT545 specification.
// AT500 service manual SM1241EN, table 3-8 (post-1985 AT545, 2600 rpm G/M).
// Converter absorption band C-6-PB60-08 (1984); TC-19082 detailed curve not available.
// Empty mass, partial throttle schedule, off-stall torque ratio and clutch timing are estimates.
struct BusPowertrain {
    static constexpr double pi=3.14159265358979323846, rad=2*pi/60.;
    static constexpr double idle=700., rated=2600., finalDrive=4.30, mass=8000.;
    static constexpr double ratios[4]={3.45,2.25,1.41,1.};
    double rpm{},turboRpm{},boostPa{},airGps{},fuelGps{},exhaustK{300.};
    double turbineRpm{},outputRpm{},pumpTorqueNm{},turbineTorqueNm{},engineTorqueNm{};
    double slip{},gearHold{},shiftRemaining{},crankIntegral{},rotorEnergy{};
    int gear{1},previousGear{1};
    double effectiveRatio{3.45},converterLossW{};
    static constexpr double shiftTime=.34;
    struct ConverterTorque{double pump{},turbine{};};
    static double capacityCoefficient(double sr){
        // Normalized absorption (Kstall/K)^2. The Allison capacity band
        // provides stall, .80 and .915 speed-ratio reference lines.
        // Rounded band ratios and near-unity extrapolation, not TC-19082 data.
        constexpr double x[]{0.,.80,.915,.97,1.};
        constexpr double y[]{1.,.756,.565,.26,0.};
        for(int i=1;i<5;++i)if(sr<=x[i])return std::lerp(y[i-1],y[i],std::clamp((sr-x[i-1])/(x[i]-x[i-1]),0.,1.));
        return 0.;
    }
    static ConverterTorque converter(double pumpRpm,double turbineSpeed){
        constexpr double Kstall=80.8;
        if(pumpRpm>=turbineSpeed){
            const double sr=turbineSpeed/std::max(1.,pumpRpm);
            const double n=pumpRpm/Kstall,p=n*n*capacityCoefficient(sr);
            // Stator one-way clutch freewheels near coupling. Estimated TR
            // curve anchored to the documented stall ratio; eta <= 1.
            const double tr=1.+.72*std::max(0.,1.-sr/.80);
            return {p,p*tr};
        }
        // Turbine drives pump in overrun; freewheeling stator. Reciprocal
        // capacity law is a dissipative approximation, not a measured map.
        const double sr=pumpRpm/std::max(1.,turbineSpeed);
        const double n=turbineSpeed/Kstall,t=-n*n*capacityCoefficient(sr);
        return {t,t};
    }
    static double upshiftOutputRpm(int from,double pedal){
        constexpr double closed[]{300.,650.,850.}; // estimated closed-throttle upshift
        constexpr double full[]{625.,1022.5,1665.}; // SM1241EN table 3-8 midpoints
        pedal=std::clamp(pedal,0.,1.);
        return std::lerp(closed[from-1],full[from-1],pedal*pedal);
    }
    static double downshiftOutputRpm(int from,double pedal){
        constexpr double closed[]{205.,555.,665.}; // 2-1, 3-2, 4-3 closed-throttle midpoints
        constexpr double full[]{550.,920.,1490.}; // estimated automatic D kickdown (not manual hold)
        pedal=std::clamp(pedal,0.,1.);
        return std::lerp(closed[from-2],full[from-2],pedal*pedal);
    }
    bool coupled{},runningLast{};
    double ratio(int range)const{return range<0?5.02:ratios[gear-1];}
    static double netTorque(double n){
        constexpr double x[]={700,1000,1250,1500,1800,2100,2350,2600,2800};
        constexpr double y[]={275,407,474,520,546,518,486,457,0};
        for(int i=1;i<9;++i)if(n<=x[i])return std::lerp(y[i-1],y[i],std::clamp((n-x[i-1])/(x[i]-x[i-1]),0.,1.));
        return 0.;
    }
    void reset(){*this=BusPowertrain{};}
    // Integrate crank and turbo rotor independently; wheels impose turbine speed,
    // the converter transmits torque rather than imposing engine RPM.
    double step(double dt,double speed,double radius,int range,double pedal,bool running,int requested=0,double engagement=1.){
        if(running&&!runningLast){rpm=idle;crankIntegral=0.;}
        runningLast=running;
        if(!running){reset();return 0.;}
        const int steps=std::max(1,int(std::ceil(dt/.004)));
        const double h=dt/steps;
        double forceSum=0.;
        outputRpm=std::abs(speed)*60./(2*pi*radius)*finalDrive;
        coupled=range!=0;
        if(range<=0){gear=previousGear=1;gearHold=shiftRemaining=0.;}
        // Centrifugal governor senses OUTPUT shaft, not engine or turbine.
        // The modulator shifts each valve's calibrated balance; converter
        // load determines whether and when the output shaft reaches it.
        if(range>0&&requested>=1&&requested<=4){
            if(requested!=gear){
                previousGear=gear;gear=requested;gearHold=.50;shiftRemaining=shiftTime;
            }
        }else if(range>0&&gearHold<=0.&&shiftRemaining<=0.){
            int next=gear;
            if(gear<4&&outputRpm>=upshiftOutputRpm(gear,pedal))++next;
            else if(gear>1&&outputRpm<=downshiftOutputRpm(gear,pedal)&&
                    outputRpm*ratios[gear-2]<rated) --next;
            if(next!=gear){previousGear=gear;gear=next;gearHold=.50;shiftRemaining=shiftTime;}
        }
        for(int i=0;i<steps;++i){
            gearHold=std::max(0.,gearHold-h);
            shiftRemaining=std::max(0.,shiftRemaining-h);
            // Reduced-order clutch pressure/inertia phase: continuous
            // turbine trajectory rather than a one-frame ratio discontinuity.
            const double u=1.-shiftRemaining/shiftTime;
            const double blend=u*u*(3.-2.*u);
            effectiveRatio=range<0?5.02:std::lerp(ratios[previousGear-1],ratios[gear-1],blend);
            turbineRpm=coupled?outputRpm*effectiveRatio:rpm;
            slip=coupled?1.-turbineRpm/std::max(100.,rpm):0.;
            const auto torque=coupled?converter(rpm,turbineRpm):ConverterTorque{};
            pumpTorqueNm=torque.pump*engagement;
            turbineTorqueNm=torque.turbine*engagement;
            converterLossW=std::max(0.,(pumpTorqueNm*rpm-turbineTorqueNm*turbineRpm)*rad);
            const double omega=rpm*rad,friction=45.+.014*rpm;
            // Ford 6.6L service manual: all-speed mechanical governor.
            // Flyweight force is proportional to speed squared. Assume linear
            // pedal-to-spring force, not linear pedal-to-speed (linkage map unknown).
            const double target=std::sqrt(std::lerp(idle*idle,rated*rated,std::clamp(pedal,0.,1.)));
            const double error=target-rpm;
            // Mechanical governor meters fuel against load, with anti-windup.
            const double maxIndicated=netTorque(rpm)*( .58+.42*std::clamp(boostPa/70000.,0.,1.))+friction;
            const double feed=friction+std::max(0.,pumpTorqueNm);
            const double raw=feed+1.7*error+crankIntegral;
            const double demand=std::clamp(raw,0.,maxIndicated);
            if((raw>=0.&&raw<=maxIndicated)||(raw<0.&&error>0.)||(raw>maxIndicated&&error<0.))
                crankIntegral=std::clamp(crankIntegral+2.0*error*h,-180.,220.);
            // Air mass and fuel limit are tied to actual manifold pressure.
            const double pr=1.+boostPa/101325.;
            const double intakeK=298.*(1.+(std::pow(pr,.286)-1.)/.72);
            airGps=101325.*pr/(287.05*intakeK)*.0066*rpm/120.*.87*1000.;
            const double requestedFuel=demand*omega/(.34*43.e6)*1000.;
            fuelGps=std::min(requestedFuel,airGps/16.);
            engineTorqueNm=fuelGps*.001*43.e6*.34/std::max(10.,omega);
            rpm=std::clamp(rpm+(engineTorqueNm-friction-pumpTorqueNm)/1.65/rad*h,350.,2850.);
            const double heatTarget=std::clamp(360.+440.*fuelGps/std::max(.1,airGps/16.),360.,800.);
            exhaustK+= (heatTarget-exhaustK)*(1.-std::exp(-h/.45));
            // Energy balance of the turbo shaft. No timed spool sample:
            // exhaust enthalpy drives the wheel, compression and bearings absorb it.
            constexpr double J=8.e-5;
            const double m=airGps*.001,exhaustMass=(airGps+fuelGps)*.001;
            const double turbinePower=.24*exhaustMass*1100.*std::max(0.,exhaustK-298.);
            const double compressorPower=m*1005.*298.*(std::pow(pr,.286)-1.)/.72;
            const double bearingPower=1800.*std::pow(turboRpm/100000.,2.);
            rotorEnergy=std::clamp(rotorEnergy+h*(turbinePower-compressorPower-bearingPower),0.,
                 .5*J*std::pow(105000.*rad,2.));
            turboRpm=std::sqrt(2.*rotorEnergy/J)/rad;
            const double speedRatio=std::clamp((turboRpm-40000.)/65000.,0.,1.);
            const double boostTarget=70000.*speedRatio*speedRatio;
            boostPa+=(boostTarget-boostPa)*(1.-std::exp(-h/.14));
            forceSum+=range*turbineTorqueNm*effectiveRatio*finalDrive*.87/radius;
        }
        return forceSum/steps/mass;
    }
};
}
