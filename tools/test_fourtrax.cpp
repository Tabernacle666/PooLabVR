// Portable regression for the CAPACITES FourTrax runtime.
// g++ -std=c++20 -O2 -Isrc/app tools/test_fourtrax.cpp src/app/VehicleEngineDsp.cpp -o test_fourtrax
#include "VehicleFourTraxDynamics.h"
#include "VehicleEngineDsp.h"
#include <cassert>
#include <iostream>
using namespace OASIS::VehicleLab;
using namespace OASIS::Matter;
int main(){
    FourTraxDynamics d;d.SetEngine(false);d.SetEngine(true);
    bool missed=false;double minRpm=1e6,maxRpm=0.;
    for(int i=0;i<120*10;++i){
        d.Step({},-100,100,-100,100);missed|=d.misfiring;
        minRpm=std::min(minRpm,d.Rpm());maxRpm=std::max(maxRpm,d.Rpm());
    }
    assert(missed&&minRpm>700.&&maxRpm<1400.);
    std::cout<<"worn idle "<<minRpm<<".."<<maxRpm<<" rpm\n";
    auto s=FourTraxSoilSetup();AtcSoilMotion axle{};axle.rearOmega=10.;
    FourTraxDynamics::LockAxles(axle,s);
    assert(std::abs(axle.frontOmega/axle.rearOmega-FourTraxDynamics::FrontRatio)<1e-6);
    assert(std::abs(s.wheelRadiusM-.3048)<1e-6&&std::abs(s.frontRadiusM-.2921)<1e-6);
    VehicleEngineDsp dsp(EngineProfile(EngineModel::FourTrax300)),healthy(EngineProfile(EngineModel::FourTrax300));
    std::array<float,480> a,b;double sum=0.,difference=0.;
    for(int i=0;i<100;++i){
        dsp.Render(a,{1150,0,.1,1,i==20});healthy.Render(b,{1150,0,.1,1,false});
        for(size_t j=0;j<a.size();++j){assert(std::isfinite(a[j]));sum+=std::abs(a[j]);difference+=std::abs(a[j]-b[j]);}
    }
    assert(sum>0.&&difference>0.);
    std::cout<<"DSP output "<<sum<<", misfire difference "<<difference<<"\n";
    SoilPatch patch(.1,2000,.25);AtcSoilDrive drive(patch,PowderSnow,0.,0.);
    drive.setup=s;
    AtcSoilMotion m{30,30,0,1,0,0,1/.3048,1/.2921};
    drive.Resolve(m,0.,0.,0.,1./120.);
    for(unsigned i=0;i<4;++i){std::cout<<"wheel "<<i<<" load "<<drive.normalLoadN[i]<<" N\n";assert(drive.normalLoadN[i]>0.);}
    const auto before=patch.EditedVolumeDelta(),raised=drive.PlowSweep(m,1.568,.5,1.2192,.1);
    assert(raised==0.);
    const auto count=patch.Edits().size();
    const double force=drive.PlowSweep(m,1.568,-.08,1.2192,.1);
    assert(force>0.&&patch.Edits().size()>count);
    assert(std::abs(patch.EditedVolumeDelta()-before)<1e-7);
    std::cout<<"plow "<<force<<" N; volume error "<<patch.EditedVolumeDelta()-before<<" m3\n";
    d={};d.soilDrive=&drive;d.x=40;d.z=40;drive.ClearContacts();
    for(int i=0;i<600;++i){d.Step({0,.7,0,0,AtcGear::First},0,200,0,200);assert(std::isfinite(d.speed));}
    assert(d.z>40.2);std::cout<<"4x4 advance "<<d.z-40.<<" m\n";
}
