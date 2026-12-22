// g++ -std=c++20 -O2 tools/test_tree_combustion.cpp -o fire && ./fire
#include "../src/app/TreeCombustion.h"
#include "../src/app/EarthSoilAdmission.h"
#include <cassert>
#include <iostream>
using namespace OASIS;
using namespace OASIS::Combustion;
int main(){
    Skeleton s;
    s.wood={{{0,0,0},{0,4,0},.2f,.1f},
            {{0,2,0},{2,2,0},.08f,.04f,0},
            {{0,3,0},{-2,3,0},.07f,.04f,0},
            {{2,2,0},{2,3,0},.04f,.02f,1}};
    auto hit=s.hit({1,2,-1},{0,0,1},3,.01f);
    assert(hit.index==1&&hit.t==.5f);
    s.ignite(hit);
    assert(s.wood[1].distance(.5f)==0.f);
    assert(s.wood[0].distance(.5f)==1.f);
    assert(s.wood[0].distance(.75f)==s.wood[2].distance(0));
    assert(s.wood[2].distance(1)==4.f&&s.wood[3].distance(1)==2.f);
    TreeMap map;
    s.pack(map);
    const size_t base=map.size();
    s.pack(map);
    assert(map[0][3]==float(base)&&map[base][3]==float(map.size()));
    for(size_t i=0;i<map.size();){
        const auto leafCount=size_t(map[i+1][3]);
        assert(map[i][3]<=map.size()&&map[i][3]>i);
        if(leafCount)assert(i+2+leafCount*3==size_t(map[i][3]));
        i+=2+3*leafCount;
    }
    Burn b;
    b.light(s.extent);
    b.tick(.9f*b.duration);
    assert(b.scale()==1.f&&b.front()>s.extent);
    b.tick(.05f*b.duration);
    assert(b.scale()>.49f&&b.scale()<.51f);
    b.tick(5.f);
    assert(b.spent()&&!b.burning&&b.scale()==0.f);
    Burn wet;
    wet.light(s.extent);wet.tick(1.f);
    const float front=wet.front();
    wet.water(16.f);wet.tick(2.f);wet.light(s.extent);
    assert(!wet.burning&&wet.heat==0&&wet.front()==front);
    wet.tick(35.f);wet.light(s.extent);wet.tick(.2f);
    assert(wet.burning&&wet.front()>front);
    auto ash=Matter::MixSoilHistory({.ashFraction=1.},3.,{.sandFraction=1.},1.);
    assert(ash.ashFraction==.75&&ash.sandFraction==.25);
    Matter::SoilPatch patch(.1,10,0.);
    const Matter::SoilCellKey k{4,4};
    patch.Deposit(k,{.08,ash});
    assert(patch.SurfaceKind(k)==11u);
    patch.ExchangeWater(k,.00017);
    assert(patch.SurfaceKind(k)==11u&&std::abs(patch.FilmDepth(k)-.017)<1.e-9);
    assert(std::abs(patch.TakeWater(k,.017)-.017)<1.e-9&&patch.SurfaceKind(k)==11u);
    Smoke::Field smoke;
    smoke.vents[0]={{0,3,0},288.f};
    smoke.advance(0);smoke.advance(.02);
    assert(!smoke.live.empty());
    std::cout<<"Branch ignition, reverse front, fork, map, quench, ash and emissions OK\n";
}
