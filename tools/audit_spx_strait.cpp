// g++ -std=c++20 -O2 -Isrc/app -Isrc/core tools/audit_spx_strait.cpp
// Compare the propulsion and landing assertions of team/vehicules test_canada
// using the playable side berth and the unmodified ocean floor.
#include "SpxBerth.h"
#include <cstdio>
using namespace OASIS;
using namespace OASIS::VehicleLab;
int main(int argc,char** argv){
    if(argc!=2)return 2;
    ActiveEarthAtlas=std::make_unique<const EarthAtlas>(argv[1]);
    const PlanetSurface surface{Planet{},5000.};
    const auto dock=Canada::Dock();
    auto berth=SpxBerth::Dockside(surface,surface.body.center+dock+EarthGeo::LongitudeEast(-123.202)*3.+Canada::UnitVector(dock)*2.);
    if(!berth)return 4;
    const auto east=berth->course*(-1.);
    const auto start=surface.body.center+berth->radial;
    auto read=[&](double x,double){return SpxColumn(surface,start+east*x);};
    SpxDynamics boat;
    const auto water=read(0.,0.);
    if(water.depth<=1.)return 3;
    boat.y=water.bed+water.depth-SpxBerth::immersion;boat.yaw=-.5*std::numbers::pi;
    for(int i=0;i<120*6000&&read(boat.x,0.).depth>0.;++i)
        boat.Step(read,true,{0.,0.,1.});
    const double distance=-boat.x;
    printf("Strait %.3f m, speed %.3f m/s, depth %.3f m, bed %.3f m\n",
        distance,boat.Speed(),read(boat.x,0.).depth,read(boat.x,0.).bed);
    for(int i=0;i<1200;++i)boat.Step(read,true,{0.,0.,1.});
    printf("After 10 s speed %.3f m/s, pump %.3f, thrust %.3f N, elevation %.3f m\n",
           boat.Speed(),boat.pump,boat.thrust,boat.y);
    return distance>40000.&&distance<70000.&&boat.Speed()<.1&&boat.thrust==0.?0:1;
}
