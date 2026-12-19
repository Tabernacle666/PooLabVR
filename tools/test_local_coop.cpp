// g++ -std=c++20 -O2 tools/test_local_coop.cpp -o coop && ./coop <earth directory>
#include "../src/app/LocalCoop.h"
#include "../src/app/ClimbPad.h"
#include "../src/app/Berco48.h"
#include "../src/app/CoopBlade.h"
#include "../src/app/HandlingShovel.h"
#include "../src/app/VehicleFourTraxDynamics.h"
#include "../src/app/VehicleSoundField.h"
#include <cassert>
#include <iostream>
using namespace OASIS;
using namespace VehicleLab;
template<class Vehicle>
void CheckParkedIdle(Vehicle v){
    VehicleInteraction rider;
    rider.SeatLocalDriver();
    v.engine=4500./RpmPerRadSecond;
    v.gear=AtcGear::Third;v.speed=5.;v.rearOmega=20.;
    v.x=3.;v.z=9.;
    rider.ParkLocal();
    assert(!rider.Seated()&&!rider.Occupied()&&rider.Running());
    int64_t previous=1;
    double acc=0.;
    unsigned ticks=0;
    for(int frame=1;frame<=360;++frame){
        ParkLocalEngine(v,1+int64_t(frame)*1000000000/72,previous,acc,ticks,[]{});
        if(frame==1)assert(v.Rpm()>v.Tuning().idleRpm+500.);
        assert(v.engineRunning&&v.Rpm()>0.&&v.gear==AtcGear::Neutral);
        assert(v.x==3.&&v.z==9.&&v.speed==0.&&v.frontOmega==0.&&v.rearOmega==0.);
    }
    assert(ticks>=599&&ticks<=600);
    const auto rpm=v.Rpm();
    assert(std::abs(rpm-v.Tuning().idleRpm)<150.);
    rider.SeatLocalDriver();v.SetEngine(true);
    assert(v.Rpm()==rpm&&rider.Seated()&&rider.Running());
    std::cout<<"Parked "<<rpm<<" RPM. ";
}

int main(int argc,char** argv){
    CheckParkedIdle(FourTraxDynamics{});
    CheckParkedIdle(AtcDynamics{});
    Berco48 berco;
    berco.Attach();
    for(int i=0;i<120;++i)berco.motor.Step(0.,180.,30.);
    berco.Disconnect();
    const auto phase=berco.motor.phase;
    for(int i=0;i<60;++i)berco.motor.Step(0.,180.,30.);
    const auto freePhase=berco.motor.phase;
    assert(!berco.attached&&phase!=freePhase&&berco.motor.Rpm()>0.);
    berco.Attach(true);
    assert(berco.attached&&berco.motor.phase==freePhase);
    assert(argc==2);
    Playfield::enabled=true;
    Coop::Seats solo;solo.port[0]=3;solo.Poll(10,false);
    assert(solo.port[0]==3);
    Coop::Seats seats;
    seats.Poll(10,false);
    assert(seats.port[0]==1&&seats.port[1]==3);
    seats.Poll(8,true);seats.Poll(10,true);
    assert(seats.Side(0)==1&&seats.Side(1)==0&&seats.port[0]==1&&seats.port[1]==3);
    seats.Poll(10,false);seats.Poll(10,true);
    assert(seats.Side(0)==0&&seats.Side(1)==1);
    const auto axis=Coop::Stick(-32768,32767,7800);
    assert(Coop::Stick(500,500,7800)[0]==0.f&&std::abs(std::hypot(axis[0],axis[1])-1.f)<.0001f);
    VehicleSoundField field{};
    field.count=1;
    field.listeners[0]={{0,0,0},{1,0,0},false};
    const auto right=field.At({2,0,0}),left=field.At({-2,0,0});
    assert(right.right>right.left&&left.left==right.right);
    assert(field.At({0,0,20}).left<.1f);
    field.listeners[0].indoors=true;
    assert(field.At({0,0,1}).left<.09f);
    field.count=2;
    field.listeners[1]={{0,0,19},{1,0,0},false};
    const auto shared=field.At({0,0,20});
    assert(shared.left<.007f&&shared.right==1.f);
    std::swap(field.listeners[0],field.listeners[1]);
    assert(field.At({0,0,20}).left==shared.right);
    Coop::Player one,two;
    constexpr double reach=VehicleInteraction::ApproachMeters;
    one.vehicle=0u;two.vehicle=1u;
    // Solo: the absent second player has no claim on the Big Red.
    one.vehicle.reset();
    assert(!one.Board({4.,2.},reach,std::nullopt));
    assert(one.Board({1.6,.4},reach,std::nullopt)&&one.vehicle==1u);
    two.Rejoin(one);
    assert(one.vehicle==1u&&two.vehicle==0u);
    // An occupied seat cannot be seized, even on simultaneous presses.
    two.vehicle.reset();
    assert(!two.Board({3.,.1},reach,one.vehicle));
    assert(two.Board({1.2,.1},reach,one.vehicle)&&two.vehicle==0u);
    one.vehicle.reset();two.vehicle.reset();
    assert(two.Board({3.,.4},reach,one.vehicle)&&two.vehicle==1u);
    assert(!one.Board({3.,.4},reach,two.vehicle));
    assert(one.Board({.3,3.},reach,two.vehicle)&&one.vehicle==0u);
    two.vehicle.reset();two.Rejoin(one);assert(!two.vehicle);
    assert(!one.thirdPerson&&one.DrivingPitch()>0.f);
    one.thirdPerson=true;
    assert(one.DrivingPitch()>two.DrivingPitch()&&!two.thirdPerson);
    one.Cycle(-1);two.Cycle(1);
    assert(one.tool==Coop::Tool::MatterGun&&two.tool==Coop::Tool::Shovel);
    one.Cycle(1);assert(one.tool==Coop::Tool::Hands);
    // A free palm can aim for a hold independently of the support hand.
    Coop::Command arms{};
    const auto rest=Coop::Reach::Palm(0,arms);
    arms.y=-1;arms.lookY=1;arms.lookX=.75f;
    const auto low=Coop::Reach::Palm(0,arms),upperHand=Coop::Reach::Palm(1,arms);
    assert(low.y<rest.y&&upperHand.y>rest.y&&low.x==rest.x&&upperHand.x>0);
    // Centre holds position. The last confirmed grip takes over even
    // against a stronger stick on the old side, independently per player.
    Coop::ClimbPad pad{},otherPad{};
    const float tick=1.f/72.f;
    Coop::ClimbPad::Sticks input{};
    pad.Step(3,input,tick);
    assert(pad.shoulder<0);
    input[0]={0.f,1.f};
    assert(pad.Step(3,input,tick).y>0.f&&pad.shoulder==0);
    pad.Step(1,input,tick);
    input[1]={0.f,-.4f};
    assert(pad.Step(3,input,tick).y<0.f&&pad.shoulder==1);
    input[1]={};
    for(int i=0;i<360;++i){
        const auto still=pad.Step(3,input,tick);
        assert(still.x==0.f&&still.y==0.f);
    }
    input[1]={1.f,0.f};
    assert(pad.Step(3,input,tick).x>0.f);
    input[1]={-1.f,0.f};
    assert(pad.Step(3,input,tick).x<0.f);
    assert(otherPad.Step(1,input,tick).y>0.f&&pad.shoulder==1);
    assert(pad.Step(1,input,tick).y>0.f);
    pad.Step(0,input,tick);assert(pad.shoulder<0);
    pad.Step(2,input,tick);
    assert(pad.Step(3,input,tick).y>0.f&&pad.shoulder==0);
    Coop::Player gun,other;
    gun.tool=other.tool=Coop::Tool::MatterGun;
    Coop::Command rate;
    rate.rateStep=1;
    for(int k=0;k<6;++k)gun.AdjustGun(rate);
    assert(gun.Rate()==5&&other.Rate()==1);
    rate.rateStep=0;rate.materialStep=1;gun.AdjustGun(rate);
    assert(gun.material==1&&gun.Rate()==1);
    rate.materialStep=0;rate.rateStep=-1;gun.AdjustGun(rate);
    assert(gun.Rate()==1);
    rate.materialStep=-1;rate.rateStep=0;gun.AdjustGun(rate);
    assert(gun.Rate()==5);
    rate.materialStep=0;rate.rateStep=-1;rate.gas=1;
    gun.armed=true;gun.AdjustGun(rate);
    assert(gun.Rate()==4&&gun.Shoot(rate,1.,true));
    gun.vehicle=0;gun.AdjustGun(rate);assert(gun.Rate()==4);
    Coop::Command fire;
    assert(!one.Shoot(fire,0.,true)&&!two.Shoot(fire,0.,true));
    fire.gas=1;
    assert(one.Shoot(fire,1.,true)&&!one.Shoot(fire,1.19,true));
    assert(two.Shoot(fire,1.1,true)&&one.Shoot(fire,1.2,true));
    fire.materialStep=1;
    assert(!one.Shoot(fire,1.5,true));
    fire.materialStep=0;
    assert(!one.Shoot(fire,2.,true)&&two.Shoot(fire,2.,true));
    fire.gas=0;one.Shoot(fire,2.1,true);
    fire.gas=1;assert(one.Shoot(fire,2.2,true));
    Coop::Lens wide(16.f/9),narrow(8.f/9);
    assert(wide.y<.68f&&narrow.y<.85f&&wide.x>narrow.x);
    Coop::Swing swing;
    two.vehicle.reset();Coop::Command cmd{};cmd.brake=1;cmd.lookX=1;
    swing.Update(two,cmd,narrow,.025f);assert(two.yaw==0&&swing.yaw>0);
    for(unsigned i=0;i<10;++i)swing.Update(two,cmd,narrow,.025f);
    assert(two.yaw>0&&swing.yaw<std::atan(narrow.x));
    using G=AtcGear;
    assert(LocalAutomatic(G::Neutral,0,0,0,1,false).gear==G::Reverse);
    assert(LocalAutomatic(G::First,3,0,0,1,false).rear==1);
    assert(LocalAutomatic(G::First,7,0,1,0,false).gear==G::Second);
    assert(LocalAutomatic(G::Fourth,8,0,1,0,false).gear==G::Third);
    assert(LocalAutomatic(G::Reverse,-1,0,1,0,false).front==1);
    for(auto gear:{G::First,G::Reverse}){
        const auto stop=LocalAutomatic(gear,3,.2,1,1,true);
        assert(stop.front==1&&stop.rear==1&&stop.throttle==0&&stop.gear==G::Neutral);
    }
    ActiveEarthAtlas=std::make_unique<EarthAtlas>(argv[1]);
    PlanetSurface surface{};
    EarthSoilAdmission earth(*ActiveEarthAtlas,surface);
    earth.OpenYard();
    auto at=[&](double x,double z){return surface.body.center+Yard::Point(x,z);};
    const double sx=Playfield::spawnX,sz=Playfield::spawnZ+5;
    auto a=earth.Acquire(at(sx-1.8,sz)),b=earth.Acquire(at(sx+1.8,sz));
    assert(a&&a==b);
    FourTraxDynamics quad;
    AtcDynamics red;
    quad.ChangeSoil(&a->drive,0.);
    red.soilDrive=&b->TrikeDrive();
    assert(red.soilDrive!=quad.soilDrive&&quad.soilDrive->setup.fourWheel&&!red.soilDrive->setup.fourWheel);
    auto start=[&](auto& car,double x){
        const auto p=a->Local(at(sx+x,sz));
        car.x=p.x;car.z=p.y;car.SetEngine(true);
    };
    start(quad,-1.8);start(red,1.8);
    const double qz=quad.z,rz=red.z;
    for(int i=0;i<240;++i){
        quad.Step({0.,.6,0.,0.,AtcGear::First},0.,128.,0.,128.);
        red.Step({0.,.5,0.,0.,AtcGear::First},0.,128.,0.,128.);
        earth.Tick(AtcDynamics::Tick);
    }
    assert(quad.z>qz&&red.z>rz);
    assert(a->drive.HasBodyPose()&&b->TrikeDrive().HasBodyPose());
    HandlingShovel first,second;
    first.SelectLocal(true);second.SelectLocal(true);
    a=earth.Acquire(at(0,0));b=earth.Acquire(at(0,0));
    const auto key=a->patch.Key(a->Local(at(-36,36)));
    assert(first.Stroke(a->patch,key)&&first.Volume()>0.&&second.Volume()==0.);
    assert(second.Stroke(b->patch,key)&&second.Volume()>0.);
    first.SelectLocal(false);
    const auto load=first.Volume();
    assert(earth.Acquire(at(300,0))!=a);
    assert(earth.Acquire(at(0,0))==a&&first.Volume()==load);
    first.SelectLocal(true);
    assert(first.Stroke(b->patch,key)&&first.Volume()==0.&&second.Volume()>0.);
    Coop::Blade blade;
    const auto swept=[&](double x,double z){
        const auto p=at(x,z);auto r=earth.Acquire(p);assert(r);
        const auto hit=earth.Floor(p);assert(hit);
        const auto start=*hit-r->up*.09;
        blade.valid=false;
        const auto pass=[&](WorldPoint edge){return blade.Sweep(earth,edge,r->east,r->north,r->up,1./72.);};
        assert(pass(start)==0.&&pass(start)==0.);
        const auto moved=pass(start+r->north*.06+r->up*.04);
        assert(moved<.003);
        return moved;
    };
    assert(swept(76,Playfield::road)==0.);
    const auto dug=swept(-25,134);assert(dug>0.);
    // Sweep actual soil toward a detached, running head facing the shovel.
    auto r=earth.Acquire(at(-25,134));
    const auto hit=earth.Floor(at(-25,134)).value();
    auto& intake=earth.auger;
    intake.pose={hit+r->north*.99+r->up*.212,r->east*(-1.),r->north*(-1.),r->up};
    intake.active=true;
    Berco48 parked;
    assert(!parked.attached);
    for(int i=0;i<18;++i)earth.Tick(1./120.);
    const auto caught=intake.volume;
    assert(caught>0.&&caught<=dug+1.e-10);
    const auto inventory=r->mobility.AirVolume();
    const auto history=intake.mix;
    for(int i=0;i<120&&intake.volume>0.;++i)parked.StepParked(&earth);
    assert(intake.volume<1.e-10&&parked.motor.load>0.);
    assert(std::abs(r->mobility.AirVolume()-inventory-caught)<1.e-9);
    const auto jet=parked.Nozzle(intake.pose);
    const auto& thrown=r->mobility.Parcels().back();
    assert(!thrown.fromShovel&&thrown.fromBlower);
    assert((r->Position(thrown.p,thrown.height)-jet.outlet).Length()<.001);
    assert(thrown.vertical>0.&&thrown.history.sandFraction==history.sandFraction);
    std::cout<<"Detached head caught and ejected "<<1000.*caught<<" L. ";
    // A miss beside the cheek and the jet itself cannot enter the auger.
    const auto high=hit+r->up*.249;
    Matter::SoilHistory snow{};snow.snowFraction=1.;
    assert(earth.Launch(high+r->east*.80,r->north*6.,.0003,snow,true));
    assert(earth.Launch(high,r->north*6.,.0003,snow));
    earth.Tick(.08);
    assert(intake.volume==0.);
    // With the head attached the same intake shares the normal load budget.
    assert(earth.Launch(high,r->north*6.,.0003,snow,true));
    earth.Tick(.08);
    assert(std::abs(intake.volume-.0003)<1.e-10);
    const auto loc=r->Local(hit);
    for(int i=0;i<100&&intake.volume>0.;++i)
        berco.Step(&earth,r,{loc.x,loc.y,0.,0.,0.,0.},r->drive);
    assert(intake.volume<1.e-10&&berco.motor.load>0.);
    assert(swept(Playfield::parkX,Playfield::parkZ)>0.);
    // One centered packet. Check the rate, aim, material and packet count.
    const auto muzzle=hit+r->up*2.;
    for(unsigned type=0;type<4;++type){
        Matter::SoilHistory h{};
        if(type==0)h.forgivingMudFraction=1.;
        if(type==1)h.snowFraction=1.;
        if(type==2)h.waterFraction=1.;
        if(type==3)h.mossFraction=1.;
        const auto before=r->mobility.AirVolume();
        const auto count=r->mobility.Parcels().size();
        const unsigned scale=type==3?5:type+1;
        assert(earth.Project(muzzle,r->north,h,scale));
        assert(r->mobility.Parcels().size()==count+1);
        const auto& carrier=r->mobility.Parcels().back();
        assert(carrier.fromGun&&std::abs(carrier.velocity.x)<1.e-6&&std::abs(carrier.vertical)<1.e-6);
        assert(std::abs(r->mobility.AirVolume()-before-.032*scale)<1.e-9);
        const auto& shot=r->mobility.Parcels().back().history;
        assert(h.snowFraction==shot.snowFraction&&h.waterFraction==shot.waterFraction&&
               h.mossFraction==shot.mossFraction&&h.forgivingMudFraction==shot.forgivingMudFraction);
    }
    std::cout<<"SCORIA (4 materials, 32-160 L per shot), independent fire and hand inputs OK. ";
    std::cout<<"Blade impulse "<<1000.*dug<<" L, asphalt rigid, soft terrain deformed. ";
    std::cout<<"COOP shared Montreal yard, two drivers, travel "<<quad.z-qz<<" / "<<red.z-rz
             <<" m, two independent shovels, controller assignment and flip OK\n";
}
