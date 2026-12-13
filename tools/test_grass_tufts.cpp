#include "../src/forest/GrassTufts.h"
#include <cassert>
#include <cstdio>
using namespace OASIS::Forest::Grass;
int main(){
    TrailWindow trail;
    assert(trail.Mode()==TrailMode::Auto);
    for(uint32_t id=1;id<=12;++id)assert(!trail.Touch(id));
    assert(trail.Size()==12);
    assert(!trail.Touch(1)); // a revisit renews its position
    assert(trail.Touch(13)==2u&&trail.Size()==12);
    assert(trail.Touch(2)==3u&&trail.Size()==12);
    assert(trail.SetMode(TrailMode::On).empty());
    for(uint32_t id=14;id<=100;++id)assert(!trail.Touch(id));
    assert(trail.Size()==99);
    const auto retired=trail.SetMode(TrailMode::Auto);
    assert(retired.size()==87&&trail.Size()==12);
    assert(retired.front()==4u&&retired.back()==88u);
    assert(trail.Touch(4)==89u&&trail.Size()==12);
    const auto cleared=trail.SetMode(TrailMode::Off);
    assert(cleared.size()==12&&trail.Size()==0);
    assert(!trail.Touch(101)&&trail.Size()==0);
    assert(trail.SetMode(TrailMode::Auto).empty());
    assert(!trail.Touch(101)&&trail.Size()==1);
    // Repeated distinct tile contacts cannot accumulate canonical states.
    for(uint32_t id=102;id<100000;++id)trail.Touch(id);
    assert(trail.Size()==12);
    Roots roots;Crushed state;unsigned count=0;
    auto hit=[&](unsigned i){assert(state.test(i));++count;};
    roots.Sweep({0,-5},{0,5},.055f,state,hit);
    const unsigned front=count;assert(front>0&&front<200);
    bool touched=false;
    roots.Sweep({0,-5},{0,5},.055f,state,hit,&touched);assert(count==front&&touched);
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
