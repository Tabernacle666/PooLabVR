#include "../../src/app/GtRadioControls.h"
#include "../../src/app/FSeries94Rig.h"
#include "../../src/app/RadioWorld.h"
#include "../../src/app/VehicleInteraction.h"
#include "drive.h"
#include <cassert>
#include <iostream>
using namespace OASIS::VehicleLab;
int main(){
    OASIS::VehicleInteraction rider;
    rider.StartDriving();
    assert(rider.Occupied()&&rider.Running()&&rider.Seated());
    GtGesture c;
    using C=GtGesture;
    C::Hand left{-.55,.634,.061,.9,true},right{};
    constexpr double dt=1./72.;
    auto update=[&](int frames,double delta=0.){
        while(frames--)c.Sample(left,right,delta,0.,dt);
    };
    auto drop=[&]{right={};update(2);};
    auto hold=[&](C::Target target){
        right=C::Grip(target,c.box);right.grip=0.;
        update(1);assert(c.hover==target);
        right.grip=.8;update(12);assert(c.held[1]==target);
    };
    CanadaDrive d;d.gt=true;d.rpm=550.;
    c.box.ratios=CanadaDrive::ratios;
    update(2);
    left.y+=.049;update(1);
    assert(c.turn>.1);
    const double turn=c.turn;
    hold(C::Radio);
    update(8,-.012);assert(!c.powered);
    update(9,-.02);assert(c.powered);
    drop();assert(c.powered&&c.turn==turn);
    hold(C::Radio);update(16,.02);assert(!c.powered);
    drop();assert(c.turn==turn);
    hold(C::Main);right.z-=.155;update(22);assert(c.box.gear==2);drop();
    hold(C::Main);right.z+=.076;update(21);assert(c.box.gear==0);drop();
    hold(C::Main);right.x-=.092;update(12);right.z+=.085;update(22);assert(c.box.gear==-1);drop();
    for(int i=0;i<240;i++)d.Step(.005,0,.65,0,false,0,c.box.Pedals(.65));
    assert(d.speed<-.5&&d.gear==0);
    c.box.speed=d.speed;c.box.Select(1);assert(c.box.gear==-1);
    c.box.speed=0;c.box.Select(0);
    hold(C::Main);right.x+=.053;right.z-=.08;update(22);assert(c.box.gear==6);drop();
    c.box.Select(1);c.box.shaftRpm=3100.;c.box.Select(0);c.box.Select(1);assert(!c.box.gear);
    c.box.shaftRpm=0.;c.box.Select(1);
    right=C::Grip(C::Brake,c.box);right.x+=.235;update(12);assert(c.held[1]==C::Brake);
    right.y+=.085;update(18);drop();assert(c.box.park);
    hold(C::Brake);right.y-=.085;update(18);drop();assert(!c.box.park);
    d={};d.gt=true;d.rpm=550.;
    for(int i=0;i<310;i++)d.Step(.005,0,.70,0,false,0,c.box.Pedals(.7));
    assert(d.speed>1.&&d.gear==1);
    assert(c.turn==turn);
    OASIS::RadioWorld world;
    assert(world.Front(200000.,12.,0)==0.);
    double peak=0.;
    for(int i=0;i<100;++i)peak=std::max(peak,world.Front(200000.+i*15.,12.+i,0));
    assert(peak>.95&&!world.Snow(100.));
    world.clocks.Advance(1800.,1.,1.,1.);
    assert(world.Snow(100.));
    world.Front(0.,0.,1);assert(!world.natural);
    std::cout<<"GT94: one-hand steering, radio, H gate, reverse, clutch, handbrake and weather OK\n";
}
