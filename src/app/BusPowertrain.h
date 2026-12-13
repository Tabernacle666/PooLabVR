#pragma once
#include <algorithm>
#include <cmath>

namespace OASIS::FSeries94 {
// Ford 1990 medium/heavy data book, 170 hp engine and AT-545 diesel.
// Net 403 lb-ft at 1800 rpm, 167 hp at 2600, stall ratio 1.72.
// Ford 1991 Data Book, Clutch-Driveline-Transmissions pp. 19-20:
// AT545 ratios, diesel converter 1.72, available 4.30 axle (28,500 lb GVW).
// TC-290 stall Kp=80.8 rpm/sqrt(Nm), Allison AT545 specification.
// Empty mass, off-stall converter curve, rotor and shift calibration are estimates.
struct BusPowertrain {
    static constexpr double pi=3.14159265358979323846, rad=2*pi/60.;
    static constexpr double idle=700., rated=2600., finalDrive=4.30, mass=8500.;
    static constexpr double ratios[4]={3.45,2.25,1.41,1.};
    double rpm{},turboRpm{},boostPa{},airGps{},fuelGps{},exhaustK{300.};
    double turbineRpm{},outputRpm{},pumpTorqueNm{},turbineTorqueNm{},engineTorqueNm{};
    double slip{},gearHold{},shiftRemaining{},crankIntegral{},rotorEnergy{};
    int gear{1};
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
    double step(double dt,double speed,double radius,int range,double pedal,bool running){
        if(running&&!runningLast){rpm=idle;crankIntegral=0.;}
        runningLast=running;
        if(!running){reset();return 0.;}
        const int steps=std::max(1,int(std::ceil(dt/.004)));
        const double h=dt/steps;
        double forceSum=0.;
        outputRpm=std::abs(speed)*60./(2*pi*radius)*finalDrive;
        coupled=range!=0;
        if(range<=0)gear=1;
        // Hydraulic output governor + throttle modulator. Turbine upshift
        // threshold must leave room for converter slip and road load.
        const double up=1250.+900.*pedal,down=800.+400.*pedal;
        if(range>0&&gearHold<=0.&&shiftRemaining<=0.){
            const double n=outputRpm*ratio(range);
            if(gear<4&&n>up){++gear;gearHold=.85;shiftRemaining=.28;}
            else if(gear>1&&n<down&&outputRpm*ratios[gear-2]<up-150.){
                --gear;gearHold=.85;shiftRemaining=.28;
            }
        }
        turbineRpm=coupled?outputRpm*ratio(range):rpm;
        for(int i=0;i<steps;++i){
            gearHold=std::max(0.,gearHold-h);
            shiftRemaining=std::max(0.,shiftRemaining-h);
            const double clutch=shiftRemaining>0.?1.-.85*std::sin(pi*shiftRemaining/.28):1.;
            const double sr=turbineRpm/std::max(100.,rpm);
            slip=coupled?std::clamp(1.-sr,-1.,1.):0.;
            // TC-290 open converter, no lock-up. Published stall K-factor;
            // off-stall shape remains an engineering estimate.
            constexpr double K=80.8;
            const double stall=(rpm/K)*(rpm/K);
            pumpTorqueNm=coupled?clutch*(sr<=1.?stall*std::max(0.,1.-sr*sr):
                -std::min(280.,.35*(turbineRpm-rpm))):0.;
            const double multiplication=1.+.72*std::pow(std::clamp(1.-sr,0.,1.),1.35);
            turbineTorqueNm=pumpTorqueNm*(pumpTorqueNm>0.?multiplication:1.);
            const double omega=rpm*rad,friction=45.+.014*rpm;
            const double target=idle+(rated-idle)*pedal;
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
            forceSum+=range*turbineTorqueNm*ratio(range)*finalDrive*.87/radius;
        }
        return forceSum/steps/mass;
    }
};
}
