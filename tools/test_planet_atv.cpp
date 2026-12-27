#include "../src/app/VehicleFourTraxDynamics.h"
#include "../src/app/VehicleEngineDsp.h"
#include "../src/app/ATC250ES85Rig.h"
#include "VehicleInteraction.h"
#include <cassert>
#include <iostream>
using namespace OASIS::VehicleLab;

template<class T> void automatic(){
    T d;AtcAutomatic box;
    d.speed=10.;d.gear=AtcGear::First;
    const auto select=[&](double gas,double brake){
        return box.Select(d,{0.,gas,brake,0.,d.gear},true,d.Reduction(d.gear));
    };
    if constexpr(requires{d.ToggleTransfer();})d.ToggleTransfer();
    auto c=select(0.,.35);
    assert(c.front==.35&&c.rear==0.);
    c=select(0.,1.);
    d.Step(c,-100.,100.,-100.,100.);
    assert(d.rearOmega!=0.&&d.frontOmega==0.&&d.speed>0.);
    c=select(1.,1.);
    assert(c.throttle==1.&&c.front==1.&&c.rear==0.&&c.gear>=AtcGear::First);
    box={};
    d.speed=0.;
    for(int i=0;i<60&&d.gear!=AtcGear::Reverse;++i)d.gear=select(0.,1.).gear;
    assert(d.gear==AtcGear::Reverse);
    for(int i=0;i<60&&d.gear!=AtcGear::First;++i)d.gear=select(1.,0.).gear;
    assert(d.gear==AtcGear::First);
    d.speed=6.;d.engine=d.speed/d.radius*d.Reduction(d.gear);
    box={};
    assert(d.Rpm()<d.redlineRpm&&select(1.,0.).gear==AtcGear::Second);
    box={};d.speed=0.;d.engine=d.redlineRpm/RpmPerRadSecond;
    assert(select(1.,0.).gear==AtcGear::First);
    AtcSoilDrive incline(AtcSoilSetup{});
    d.soilDrive=&incline;incline.resistanceN=1.e4;
    d.speed=6.;
    assert(select(1.,0.).gear==AtcGear::First);
    d.speed=0.;
    for(int i=0;i<60;++i)d.gear=select(0.,1.).gear;
    assert(d.gear==AtcGear::Neutral);
}
template<class D> void burnout(AtcSoilSetup setup){
    D q;AtcAutomatic box;
    AtcSoilDrive floor(setup);
    q.soilDrive=&floor;
    if constexpr(requires{q.ToggleTransfer();})q.ToggleTransfer();
    double torque=0.,slip=0.;
    for(int t=0;t<240;++t){
        const auto c=box.Select(q,{0.,1.,1.,0.},true,q.Reduction(q.gear));
        assert(c.front==1.&&c.rear==0.);
        q.Step(c,-100,100,-100,100);
        assert(q.frontOmega==0.);
        torque=std::max(torque,q.transmittedAxleNm);
        slip=std::max(slip,q.rearOmega*q.radius-q.speed);
    }
    std::cout<<"front locked, peak axle Nm="<<torque<<" rear slip m/s="<<slip<<std::endl;
    assert(torque>0.&&slip>0.);
}

void deceleration(EngineModel model){
    const auto profile=EngineProfile(model);
    auto baseline=profile;baseline.overrunIdleRpm=0.f;
    VehicleEngineDsp actual(profile),original(baseline);
    std::array<float,480> a{},b{};
    double now=0.,before=0.;
    for(int block=0;block<200;++block){
        const float gas=block<100?1.f:0.f;
        const EngineTelemetry state{4500.f,gas,gas};
        actual.Render(a,state);original.Render(b,state);
        if(block>=150)for(size_t j=0;j<a.size();++j){
            now+=a[j]*a[j];before+=b[j]*b[j];
        }
    }
    std::cout<<"overrun delta dB="<<10.*std::log10(now/before)<<std::endl;
    assert(now>before&&before>0.);
    double downhill=0.;
    for(int block=0;block<200;++block){
        actual.Render(a,{profile.redlineRpm+1000.f,1.f,0.f});
        if(block>=150)for(float sample:a)downhill+=sample*sample;
    }
    std::cout<<"downhill RMS="<<std::sqrt(downhill/(50*a.size()))<<std::endl;
    assert(std::isfinite(downhill)&&downhill>0.);
}
int main(){
    static_assert(OASIS::VehicleInteraction::ExitDefaultMs==700);
    burnout<AtcDynamics>({});
    burnout<FourTraxDynamics>(FourTraxSoilSetup());
    deceleration(EngineModel::BigRed250);
    deceleration(EngineModel::FourTrax300);
    automatic<FourTraxDynamics>();automatic<AtcDynamics>();
    FourTraxDynamics d;
    d.ToggleTransfer();
    for(int i=0;i<10;++i)d.Step({0.,1.,0.,0.,AtcGear::First},-100,100,-100,100);
    assert(d.unlocked&&d.misfiring);
    for(int i=0;i<120;++i)d.Step({0.,1.,0.,0.,AtcGear::First},-100,100,-100,100);
    assert(std::abs(d.frontOmega-d.rearOmega*d.FrontRatio)>1.e-6);
    d.ToggleTransfer();d.Step({},-100,100,-100,100);
    assert(!d.unlocked&&d.frontOmega==d.rearOmega*d.FrontRatio);
    AtcSoilDrive drive(AtcSoilSetup{});drive.openDifferential=true;
    AtcSoilMotion m{};m.forwardMps=4.;m.yawRate=1.;m.frontOmega=m.rearOmega=4./AtcDynamics::radius;
    drive.Resolve(m,.3,0.,0.,AtcDynamics::Tick);
    assert(drive.differentialOmega!=0.);
    drive.openDifferential=false;
    drive.Resolve(m,.3,0.,0.,AtcDynamics::Tick);
    assert(drive.differentialOmega==0.);
    for(float rpm:{1400.f,3000.f,4500.f,6000.f}){
        VehicleEngineDsp red(EngineProfile(EngineModel::BigRed250)),quad(EngineProfile(EngineModel::FourTrax300));
        std::array<float,480> a{},b{};
        double aa=0.,bb=0.,ab=0.;
        for(int i=0;i<200;++i){
            red.Render(a,{rpm,.5f,.5f});quad.Render(b,{rpm,.5f,.5f});
            if(i>=100)for(size_t j=0;j<a.size();++j){
                aa+=a[j]*a[j];bb+=b[j]*b[j];ab+=a[j]*b[j];
            }
        }
        const double correlation=ab/std::sqrt(aa*bb);
        std::cout<<rpm<<" rpm correlation="<<correlation<<" RMS ratio="<<std::sqrt(bb/aa)<<"\n";
        assert(std::isfinite(correlation)&&correlation<1.);
    }
}
