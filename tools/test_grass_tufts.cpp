#include "../src/forest/GrassTufts.h"
#include <cassert>
#include <cstdio>
using namespace OASIS::Forest::Grass;
int main(){
    constexpr float rightAngle=1.57079632679f;
    const auto wall=OnStand(.25f,-4.f,6.f,{0,0,-rightAngle},2);
    assert(std::abs(wall.x-2.f)<1.e-5f&&std::abs(wall.z-3.f)<1.e-5f);
    const auto tilted=OnStand(3.f,2.f,.25f,{rightAngle,rightAngle,0},1);
    assert(std::abs(tilted.x-2.f)<1.e-5f&&std::abs(tilted.z-3.f)<1.e-5f);
    Roots roots;Crushed state;unsigned count=0;
    auto hit=[&](unsigned i){assert(state.test(i));++count;};
    roots.Sweep({0,-5},{0,5},.055f,state,hit);
    const unsigned front=count;assert(front>0&&front<200);
    roots.Sweep({0,-5},{0,5},.055f,state,hit);assert(count==front);
    roots.Sweep({0,5},{0,-5},.055f,state,hit);assert(count==front);
    roots.Sweep({0,-5},{0,5},.10f,state,hit);assert(count>front);
    const unsigned middle=count;
    roots.Sweep({-.42f,-5},{-.42f,5},.15f,state,hit);const unsigned left=count-middle;assert(left>0);
    roots.Sweep({.42f,-5},{.42f,5},.15f,state,hit);const unsigned right=count-middle-left;assert(right>0);
    assert(count==state.count());
    for(unsigned i=0;i<TuftCount;++i){const auto p=Root(i);const bool expected=std::abs(p.x)<=.10f||std::abs(p.x+.42f)<=.15f||std::abs(p.x-.42f)<=.15f;assert(state.test(i)==expected);}
    const unsigned total=count;roots.Sweep({-9,-9},{-8,-8},.1f,state,hit);assert(count==total);
    Crushed point;unsigned one=0;const auto p=Root(42);roots.Sweep(p,p,0.f,point,[&](unsigned i){assert(i==42);++one;});assert(one==1);
    std::printf("front=%u middle=%u rear_left=%u rear_right=%u unique=%u\n",front,middle,left,right,total);
}
