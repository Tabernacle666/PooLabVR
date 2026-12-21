// Standalone C++20 tests. See README.md for the optional powertrain checks.
#include "../../src/app/G27Controls.h"
#include "../../src/app/VehicleInteraction.h"
#include "../../src/app/FSeries94Rig.h"
#include <cassert>
#include <cstdio>
#include <numbers>
using namespace OASIS::VehicleLab::G27;

void inputChecks(){
    auto r=Decode(42,0,0xffff,.008,.02,.02,.04);
    assert(!r.x&&!r.y&&!r.steer&&!r.gas&&!r.brake&&!r.clutch);
    auto max=Decode(42,0,9000,-1.,1.,1.,1.);
    assert(max.x==1&&!max.y&&max.steer==-1&&max.brake==1&&max.gas==1&&max.clutch==1);
    Controls c;
    auto tick=[&](unsigned keys=0,double speed=0.,bool sos=false){
        r.buttons=keys;c.Update(r,.01,speed,3,6,sos);
    };
    // Hotplug with throttle and reverse already held.
    r.gas=1.;tick(Bit(Reverse)|Bit(Ignition));
    for(int i=0;i<200;++i){tick(Bit(Reverse)|Bit(Ignition));assert(!c.driving&&!c.startStop);}
    r.gas=0.;tick(Bit(Reverse));assert(!c.armed);
    tick();assert(c.armed&&!c.driving);
    tick(Bit(Up));assert(c.driving&&c.gear==4&&c.Override());
    for(int i=0;i<249;++i){tick(Bit(Up));assert(c.gear==4&&c.Override());}
    tick();tick();assert(!c.Override());
    tick(Bit(Down));assert(c.gear==2);
    for(unsigned i=0;i<6;++i){
        tick(Bit(First+i));assert(c.manual&&c.gear==int(i+1));
        tick();assert(c.Neutral());
    }
    tick(Bit(Reverse),3.);assert(c.Neutral());
    tick(Bit(Reverse));assert(c.Neutral());
    tick();tick(Bit(Reverse));assert(c.gear==-1);
    tick();tick(Bit(Auto));assert(!c.Override());
    bool locks[3]{};
    for(unsigned i=0;i<3;++i){
        tick(Bit(i));c.Differentials(locks,-1);
        tick(Bit(i));c.Differentials(locks,-1);
        assert(locks[i]);
    }
    tick(Bit(Unlock));c.Differentials(locks,-1);assert(!locks[0]&&!locks[1]&&!locks[2]);
    tick(Bit(Left));assert(c.Flash(-1)&&!c.Flash(1));
    r.steer=-.7;tick();r.steer=0.;tick();assert(!c.signal);
    r.x=1;tick();assert(c.dx==1&&c.Select(4)==-1&&c.selection==1);
    bool outside=true;c.View(outside,5.,true);assert(outside);
    c.View(outside,0.,true);assert(!outside);
    tick();assert(!c.dx);r.x=0;tick(Bit(OK));assert(c.Select(4)==1);
    tick();int rescues=0,starts=0;
    for(int i=0;i<200;++i){tick(Bit(OK),0.,true);rescues+=c.rescue;}
    assert(rescues==1);tick();
    for(int i=0;i<200;++i){tick(Bit(Ignition),i<5?1.:0.);assert(!c.startStop);}
    tick();for(int i=0;i<200;++i){tick(Bit(Ignition));starts+=c.startStop;}
    assert(starts==1);
    tick();r.buttons=Bit(Ignition);
    c.Update(r,.01,0.,1,6,false,true);
    assert(c.Edge(Ignition)&&!c.startStop);
    for(int i=0;i<150;++i){tick(Bit(Ignition));assert(!c.startStop);}
    c.Update({},.01,1.,1,6);assert(!c.driving&&!c.startStop&&!c.manual&&!c.pressed);
    OASIS::VehicleInteraction v;
    v.ToggleIgnition();assert(!v.Running());
    v.Update(true,true,1,0,false,1);v.ToggleIgnition();assert(v.Running());
    v.ToggleIgnition();assert(!v.Running()&&v.Seated());
    v.Update(true,true,1,1,false,2);assert(!v.Running());
    v.Update(true,true,0,0,false,3);v.Update(true,true,1,1,false,4);assert(v.Running());
}
void dieselChecks(){
    OASIS::FSeries94::BusPowertrain d;
    for(int i=0;i<400;++i)d.step(.01,0,.5095,1,.8,true,3);
    assert(d.gear==3&&d.turbineTorqueNm>0.);
    assert(d.step(.01,0,.5095,1,.8,true,3,0.)==0.);
    for(int i=0;i<250;++i)d.step(.01,0,.5095,1,.3,true);
    assert(d.gear==1);
    assert(d.step(.01,0,.5095,-1,.8,true)<0.);
}
#ifdef G27_TEST_DRIVE
#include "drive.h"
using OASIS::VehicleLab::CanadaDrive;
void touringChecks(){
    CanadaDrive d;d.gt=true;d.rpm=550.;
    Controls c;
    constexpr double dt=1./120.;
    auto read=[&](unsigned keys,double gas=0.,double clutch=.61){
        auto r=Decode(42,keys,0xffff,0.,gas,0.,clutch);
        c.Update(r,dt,d.speed,d.gear,6,false,false,true);
    };
    // A forward gate left at shutdown and a nonzero clutch axis must
    // neither latch first nor decouple the automatic transmission.
    read(Bit(First));c.Automatic();read(Bit(First));
    assert(c.armed&&!c.driving&&!c.Override());
    for(int i=0;i<5400;++i){
        read(Bit(First),1.);
        assert(c.driving&&!c.Override());
        d.Step(dt,0.,c.input.gas,c.input.brake,false,0.,&c);
    }
    std::printf("GT94 G27 D after 45 s %.2f km/h g%d\n",d.speed*3.6,d.gear);
    assert(d.speed*3.6>250.&&d.gear==4);
    read(0);assert(!c.Override());
    d.speed=0.;d.gear=1;
    read(Bit(First+2),0.,1.);assert(c.manual&&c.gear==3&&c.Engage(dt)==0.);
    read(Bit(First+2)|Bit(Auto));assert(!c.Override()&&c.coupling==1.);
    read(Bit(First+2));read(0);assert(!c.Override());
    read(Bit(Up));assert(!c.manual&&c.Override()&&c.gear==2);
    for(int i=0;i<301;++i)read(0);
    assert(!c.Override());
    read(Bit(Reverse));assert(c.manual&&c.gear==-1);
    c.Automatic();read(Bit(Reverse),1.);assert(!c.armed&&!c.driving);
    read(0);assert(c.armed&&!c.Override());
}
void driveChecks(bool truck){
    CanadaDrive car{};
    car.gt=!truck;car.bus=car.shortFrame=truck;car.rpm=truck?700.:550.;
    Controls c;Report r{42};
    const int top=truck?4:6;
    auto step=[&](int count){
        for(int i=0;i<count;++i){
            c.Update(r,.01,car.speed,car.gear,top);
            car.Step(.01,0.,r.gas,r.brake,false,0.,&c);
            assert(std::isfinite(car.speed)&&car.rpm>0.);
        }
    };
    // With no wheel input the original two-trigger reverse is preserved.
    auto legacy=car;
    for(int i=0;i<100;++i)legacy.Step(.01,0.,0.,.85,false,0.);
    assert(legacy.speed<0.);
    step(3);r.brake=1.;step(75);assert(!car.speed);
    r.brake=0.;r.clutch=1.;r.buttons=Bit(First);r.gas=.5;step(100);assert(!car.speed);
    r.clutch=0.;r.gas=0.;step(125);
    std::printf("%s clutch take-up %.3f m/s\n",truck?"F190":"GT94",car.speed);
    assert(car.speed>0.);
    auto dry=car,wet=car;
    auto dryControls=c,wetControls=c;
    dry.speed=wet.speed=0.;
    wet.adhesion=.07;
    for(int i=0;i<100;++i){
        dry.Step(.01,0.,1.,0.,false,0.,&dryControls);
        wet.Step(.01,0.,1.,0.,false,0.,&wetControls);
    }
    assert(dry.speed>wet.speed);
    r.gas=.7;step(100);assert(car.speed>1.);
    r.gas=0.;r.brake=1.;step(300);assert(car.speed==0.);
    r.buttons=0;r.brake=0.;r.gas=1.;step(100);assert(car.speed==0.);
    r.buttons=Bit(Reverse);step(120);assert(car.speed<0.);
    r.brake=1.;r.gas=0.;step(300);assert(!car.speed);
    r.buttons=0;step(5);r.buttons=Bit(Auto);step(5);assert(!c.Override());
    r.buttons=Bit(Up);r.brake=0.;r.gas=.4;step(150);assert(car.gear==2);
    r.buttons=0;step(135);assert(!c.Override());
    if(truck){
        r.buttons=Bit(First+4);step(2);assert(c.Neutral());
    }else{
        car.speed=45.;r.buttons=Bit(First);step(2);assert(!car.load);
    }
}
#endif
int main(){
    inputChecks();dieselChecks();
#ifdef G27_TEST_DRIVE
    touringChecks();driveChecks(false);driveChecks(true);
#endif
    std::puts("G27 checks passed");
}
