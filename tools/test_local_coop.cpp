// g++ -std=c++20 -O2 tools/test_local_coop.cpp -o coop && ./coop <earth directory>
#include "../src/app/LocalCoop.h"
#include "../src/app/HandlingShovel.h"
#include "../src/app/VehicleFourTraxDynamics.h"
#include <cassert>
#include <iostream>
using namespace OASIS;
using namespace VehicleLab;
int main(int argc,char** argv){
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
    Coop::Player one,two;
    one.Cycle(-1);two.Cycle(1);
    assert(one.tool==Coop::Tool::Moss&&two.tool==Coop::Tool::Shovel);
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
    std::cout<<"COOP shared Montreal yard, two drivers, travel "<<quad.z-qz<<" / "<<red.z-rz
             <<" m, two independent shovels, controller assignment and flip OK\n";
}
