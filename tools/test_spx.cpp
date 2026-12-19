// g++ -std=c++20 -O2 tools/test_spx.cpp src/app/VehicleEngineDsp.cpp -o spx && ./spx <earth directory>
#include "../src/app/SpxDynamics.h"
#include "../src/app/EarthSoilAdmission.h"
#include "../src/app/VehicleEngineDsp.h"
#include <cassert>
#include <iostream>
using namespace OASIS;
using namespace VehicleLab;

static void Audio(){
    const auto& profile=EngineProfile(EngineModel::Rotax657);
    assert(profile.engine.count==2&&profile.waterJet);
    VehicleEngineDsp dsp(profile);
    std::array<float,VehicleEngineDsp::SampleRate> samples;
    const auto render=[&](float wet){
        EngineTelemetry t{6600.f,1.f,1.f};
        t.jetWet=wet;
        dsp.Render(samples,t);
        dsp.Render(samples,t);
        for(auto v:samples)assert(std::isfinite(v)&&std::abs(v)<=.8f);
    };
    const auto amplitude=[&](double hz){
        double a=0.,b=0.;
        for(size_t i=0;i<samples.size();++i){
            const double phase=2.*std::numbers::pi*hz*i/samples.size();
            a+=samples[i]*std::cos(phase);b+=samples[i]*std::sin(phase);
        }
        return 2.*std::hypot(a,b)/samples.size();
    };
    render(1);
    const double fire=amplitude(220.),pump=amplitude(330.);
    assert(fire>.05&&fire>4.*amplitude(110.)&&pump>.02);
    render(0);
    assert(amplitude(330.)<.65*pump);
    std::cout<<"6600 rpm: 220 Hz firing "<<fire<<", 330 Hz wet "<<pump<<" dry "<<amplitude(330.)<<"\n";
}

int main(int argc,char** argv){
    assert(argc==2);
    Coop::Player a,b;
    assert(a.Board({1.4,1.3,.5},1.8,{})&&a.vehicle==Coop::SpxSlot);
    assert(!b.Board({5.,6.,.5},1.8,a.vehicle));
    a.vehicle.reset();
    assert(b.Board({5.,6.,.5},1.8,a.vehicle)&&b.vehicle==Coop::SpxSlot);
    assert(a.Board({5.,6.,.5},1.8,{})); // solo, b absent
    b.Rejoin(a);
    assert(b.vehicle==0u&&a.vehicle==Coop::SpxSlot);
    Playfield::enabled=true;
    ActiveEarthAtlas=std::make_unique<EarthAtlas>(argv[1]);
    EarthSoilAdmission earth(*ActiveEarthAtlas,PlanetSurface{});
    earth.OpenYard();
    const auto& region=earth.YardRegion();
    const auto read=[&](double x,double z){
        const Matter::Tangent2 p{Yard::Mid+x,Yard::Mid+z};
        return SpxDynamics::Sample{region.soil.Height(p),region.patch.WaterDepth(region.patch.Key(p))};
    };
    const auto center=read(0,0);
    SpxDynamics s;
    s.y=center.bed+center.depth-.22;
    const auto run=[&](SpxDynamics& boat,int steps,Coop::Command c,bool rider=true){
        while(steps-->0)boat.Step(read,rider,c);
    };
    run(s,480,{},false);
    assert(s.normal==0.&&s.Speed()==0.&&std::abs(s.displacement-.194)<.001);
    const double parked=s.y;
    run(s,480,{});
    assert(s.y<parked&&s.normal==0.&&std::abs(s.displacement-.279)<.001);
    std::cout<<"Draft, vacant "<<center.bed+center.depth-parked<<" m, ridden "<<center.bed+center.depth-s.y<<" m\n";
    auto slow=s,fast=s,left=s,right=s,reverse=s,early=s;
    run(reverse,360,{.brake=1.f});
    assert(reverse.Speed()==0.);
    run(slow,960,{.gas=.25f});
    assert(slow.z+1.27>5.&&slow.z-1.27<5.&&slow.pitch>0.&&slow.Speed()<.01);
    run(early,120,{.gas=1.f});
    assert(early.Speed()>4.);
    run(early,12,{},false);
    assert(early.Speed()>2.); // dismount retains momentum
    run(fast,720,{.gas=1.f});
    assert(fast.z-1.27>5.&&fast.Speed()==0.&&fast.thrust==0.);
    const auto stranded=fast;
    for(const auto cmd:{Coop::Command{.x=1,.y=1,.gas=1},Coop::Command{.x=-1,.y=-1,.brake=1},Coop::Command{.gas=1,.allBrake=true}}){
        run(fast,240,cmd);
        assert(fast.x==stranded.x&&fast.z==stranded.z&&fast.yaw==stranded.yaw&&fast.thrust==0.);
    }
    std::cout<<"25%: "<<slow.z<<" m, full: "<<fast.z<<" m. Dry thrust "<<fast.thrust<<" N\n";
    run(left,100,{.x=-1,.gas=.7f});run(right,100,{.x=1,.gas=.7f});
    assert(left.yaw<-.15&&right.yaw>.15);
    Audio();
}
