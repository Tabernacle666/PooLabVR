#include "../../src/app/BusPowertrain.h"
#include "../../src/app/VehicleEngineDsp.h"
#include <cassert>
#include <array>
#include <cmath>
#include <iostream>
using OASIS::FSeries94::BusPowertrain;
using namespace OASIS::VehicleLab;
int main(){
    BusPowertrain b;
    auto tick=[&](double v,int r,double t,int frames){for(int i=0;i<frames;++i)b.step(.01,v,.5095,r,t,true);};
    tick(0,0,0,500);assert(std::abs(b.rpm-700)<30&&b.fuelGps>0&&b.pumpTorqueNm==0);
    tick(0,1,0,300);assert(std::abs(b.rpm-700)<30&&b.pumpTorqueNm>0&&b.turbineTorqueNm>b.pumpTorqueNm);
    const double idleTurbo=b.turboRpm;
    tick(0,1,1,1);assert(b.turboRpm<idleTurbo+3000);
    tick(0,1,1,400);assert(b.turboRpm>idleTurbo&&b.boostPa>0&&b.rpm>1000);
    assert(b.turbineTorqueNm<=1.721*b.pumpTorqueNm);
    const double spool=b.turboRpm;
    tick(0,0,0,1);assert(b.turboRpm>spool*.9);
    tick(0,0,0,1000);assert(b.turboRpm<spool);
    VehicleEngineDsp dsp(EngineProfile(EngineModel::FordDiesel66));
    EngineTelemetry t{float(b.rpm),0.f,0.f,1.f};
    t.fuelFlowGps=float(b.fuelGps);t.airFlowGps=float(b.airGps);t.turboRpm=float(b.turboRpm);
    t.boostPa=float(b.boostPa);t.exhaustTemperatureK=float(b.exhaustK);
    std::array<float,480> samples{};double energy=0;
    for(int k=0;k<100;++k){dsp.Render(samples,t);for(float x:samples){assert(std::isfinite(x)&&std::abs(x)<=.801f);energy+=x*x;}}
    assert(energy>1.e-6);
    // Road-driven fuel cut remains audible without positive combustion.
    t.rpm=1900.f;t.fuelFlowGps=0.f;t.combustionLoad=-.45f;t.turbineRpm=2200.f;
    t.converterTorqueNm=-100.f;t.transmissionTorqueNm=-100.f;t.gear=3;
    t.airFlowGps=135.f;double overrunEnergy=0.;
    for(int k=0;k<100;++k){dsp.Render(samples,t);if(k>50)for(float x:samples){assert(std::isfinite(x));overrunEnergy+=x*x;}}
    assert(overrunEnergy>1.e-6);
    b.step(.01,0,.5095,0,0,false);assert(b.rpm==0&&b.turboRpm==0);
    std::cout<<"bus mechanical/acoustic checks passed; energy="<<energy<<"\n";
}
