// g++ -std=c++20 -O2 tools/gt94/test_map.cpp -o map && ./map <unpacked Earth atlas>
#include "../../src/app/Gt94Map.h"
#include <cassert>
#include <iostream>
using namespace OASIS;
using namespace OASIS::GT94;
int main(int argc,char** argv){
    assert(argc==2);
    ActiveEarthAtlas=std::make_unique<EarthAtlas>(argv[1]);
    const auto& places=Navigator::Places().list;
    const auto& m=places[Navigator::Cities][4];
    assert(std::string_view(m.name)=="MONTREAL");
    RoadView v{m.p,{0,0,1},{1,0,0},m.station,0.,true};
    Navigator nav;
    Console console;
    console.selected=MapTile;
    auto draw=[&]{nav.Draw(v,console,1./72.);};
    auto move=[&](int x,int y){
        assert(!console.Input(0,0,false));assert(!console.Input(x,y,false));draw();
    };
    assert(!console.Input(0,0,true)&&console.mapOpen);
    draw();
    assert(nav.width==42.&&nav.screen[40]==28&&nav.screen[41]>=1);
    assert(v.ClusterRange()==150.);
    const auto index=nav.screen[28];
    assert((index&65535u)==96+64*256);
    v.speed=800./3.6;
    for(int i=0;i<200;++i)draw();
    assert(nav.width>6600.&&std::abs(v.ClusterRange()-800./3.6*12.)<.001);
    move(0,-1);
    assert(nav.group==Navigator::Cities&&nav.index==4);
    move(1,0);
    assert(nav.index==5);
    assert(!console.Input(1,0,false));draw();
    assert(nav.index==5);
    assert(!console.Input(0,0,true)&&console.details);draw();
    assert(nav.screen[42]&256u);
    assert(((nav.screen[28]>>8)&255u)==42u);
    nav.live[5]={"F190",v.car+v.right*15.};
    nav.live[2]={"PEPINE",v.car+v.right*5.};
    move(0,-1);assert(nav.group==Navigator::Vehicles&&nav.index==2&&!console.details);
    move(-1,0);assert(nav.index==5);
    nav.live[5]={};draw();assert(nav.index==2);
    nav.live[2]={};draw();assert(nav.group==Navigator::Follow);
    move(0,-1);move(0,-1);assert(nav.group==Navigator::Depots);
    move(0,-1);assert(nav.group==Navigator::Snow);
    move(0,-1);assert(nav.group==Navigator::Follow);
    for(const auto& place:places[Navigator::Cities]){
        assert(std::abs(Canada::At(place.p).station-place.station)<2.);
    }
    assert(!console.Input(0,0,false,true)&&!console.mapOpen);
    std::cout<<places[Navigator::Cities].size()<<" destinations, "<<places[Navigator::Depots].size()
             <<" depots, "<<places[Navigator::Snow].size()<<" winter stops. Map checks passed.\n";
}
