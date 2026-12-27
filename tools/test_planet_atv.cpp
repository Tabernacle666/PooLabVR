#include "../src/app/VehicleFourTraxDynamics.h"
#include "../src/app/VehicleEngineDsp.h"
#include "../src/app/ATC250ES85Rig.h"
#include <cassert>
#include <iostream>
using namespace OASIS::VehicleLab;

template<class T> void automatic(){
    T d;AtcAutomatic box;
    d.speed=10.;d.gear=AtcGear::First;
    const auto select=[&](double gas,double brake){
        return box.Select(d,{0.,gas,brake,0.,d.gear},true,d.Reduction(d.gear));
    };
    auto c=select(0.,.35);
    assert(c.front==.35&&c.rear==.35);
    c=select(0.,1.);
    d.Step(c,-100.,100.,-100.,100.);
    assert(d.rearOmega==0.&&d.frontOmega==0.&&d.speed>0.);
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
int main(){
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
