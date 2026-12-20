#pragma once
#include "../../src/app/VehicleEngineDsp.h"
#include "Trip.h"

namespace OASIS::GT94 {
// Fairlady 0.10.1 acoustic dimensions in SI. Split the flat crank into two
// four-cylinder pressure trains. One shared RPM clock, 90 degrees apart.
// Runner trims model routing around the front engine bay.
inline constexpr std::array<unsigned,8> firing{1,5,3,7,4,8,2,6};
constexpr VehicleLab::EngineSoundProfile Bank(unsigned bank){
    VehicleLab::EngineSoundProfile p{};
    auto& e=p.engine;
    e.count=4;
    for(unsigned n=0;n<4;++n){
        e.firingOrder[n]=firing[2*n+bank]-4*bank;
        constexpr float trims[]{-.7f,.4f,-.2f,.9f,.55f,-.85f,.25f,-.5f};
        e.ignitionTrimDegrees[n]=90.f*bank+trims[bank*4+n];
    }
    e.exhaustRunnerTrimM=bank?std::array<float,8>{.056f,-.013f,.009f,-.046f}:
                             std::array<float,8>{-.036f,.019f,-.018f,.042f};
    e.displacementL=1.75f;e.boreM=.085f;e.combustionDegrees=72;
    e.exhaustOpenAfterFire=118;e.intakeOpenBeforeFire=360;
    e.blockFrequencyHz=235;e.blockDamping=.19f;e.blockMassKg=178;
    e.harmonicCount=16;
    for(unsigned i=0;i<16;++i)e.harmonicAmplitude[i]=1.f/(i+1);
    p.intake={.42f,.038f,.0048f,.10f,.085f,.22f};
    p.exhaust={.48f,.036f,.0036f,.12f,.052f,.18f};
    p.downpipeM=.92f;p.downpipeDiameterM=.066f;
    p.firstChamber={.40f,.24f,.38f};
    p.interconnectM=.24f;p.interconnectDiameterM=.05f;
    p.secondChamber={.34f,.22f,.46f};
    p.tailpipeM=.62f;p.tailpipeDiameterM=.06f;
    p.exhaustTemperatureK=780;p.idleCharge=.13f;p.redlineRpm=8800;
    p.blockGain=3.5f;p.intakeGain=5.5f;p.exhaustGain=70.f;
    p.bank=bank+1;
    return p;
}
struct V8 {
    static constexpr int rate=VehicleLab::VehicleEngineDsp::SampleRate;
    VehicleLab::VehicleEngineDsp left{Bank(0)},right{Bank(1)};
    void Render(std::span<float> scratch,VehicleLab::EngineTelemetry t,
                std::span<VehicleLab::EngineStems> a,std::span<VehicleLab::EngineStems> b){
        left.Render(scratch,t,a);
        right.Render(scratch,t,b);
    }
};
}
