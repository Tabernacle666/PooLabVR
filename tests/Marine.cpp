// g++ -std=c++20 -O2 tests/Marine.cpp -o marine-test
#include "../src/app/marine/Reef.h"
#include <cassert>
#include <cstdio>
using namespace marine;
constexpr float tick=1.f/72;
void travel(Dive& d,int target,bool forward){
    Controls c;c.next=forward;c.back=!forward;
    d.step(c,tick);
    for(int i=0;i<400&&d.moving;i++){
        d.step({},tick);
        assert(d.eye.y>d.floor(d.eye));
    }
    assert(!d.moving&&len(d.eye-Dive::stops[target])<.01f);
}
int main(){
    Mesh land,live;
    Dive d;land.landscape(d);
    assert(!land.verts.empty()&&!d.anchors.empty());
    auto geometry=[&](const Mesh& m){
        assert(m.verts.size()%3==0);
        for(auto v:m.verts)assert(std::isfinite(len(v.p)+len(v.n)+len(v.c)));
    };
    geometry(land);
    auto step=[&](Controls c){d.step(c,tick);};
    Controls c;c.forward=1;
    for(int i=0;i<580;i++){
        V prev=d.eye;step(c);assert(len(prev-d.eye)<.06f);
    }
    assert(!d.diving&&std::abs(d.eye.y)<.18f&&d.eye.z>5);
    c={};c.lift=-1;
    for(int i=0;i<36;i++)step(c);
    assert(d.wet&&d.diving&&d.eye.y<-.78f);
    c.lift=1;
    for(int i=0;i<64;i++)step(c);
    assert(!d.diving&&d.exitWater>0);
    std::puts("walk / floating / deliberate dive / surfacing OK");
    d=Dive{};travel(d,1,true);
    live.frame(d);geometry(live);
    assert(d.items[0].buried);
    c={};c.hand[0]={{-.36f,-.4f,.50f},true,false,true};
    for(int i=0;i<54;i++)step(c);
    assert(!d.items[0].buried&&d.cursor>0);
    float hole=d.floor(d.items[0].p);
    assert(hole<bed(5)-.12f);
    c.hand[0].grip=true;step(c);
    assert(d.hold[0]==0&&d.strength[0]>0);
    c.hand[0].scoop=false;c.hand[0].local.x+=.5f;step(c);c.hand[0].grip=false;step(c);
    assert(d.items[0].owner==-1&&d.items[0].p.x>0);
    std::puts("sand / plume / buried shell / take / release OK");
    travel(d,2,true);live.frame(d);geometry(live);
    travel(d,3,true);live.frame(d);geometry(live);
    c={};c.forward=-1;
    for(int i=0;i<500;i++){
        float y=d.eye.y;step(c);
        assert(d.eye.y-y<.04f);
    }
    assert(d.eye.y<-10897);
    travel(d,2,false);travel(d,1,false);
    assert(std::abs(hole-d.sand.height(-.36f,5))<.001f&&!d.items[0].buried);
    travel(d,0,false);
    c={};c.next=true;step(c);assert(d.moving);step(c);assert(!d.moving);
    std::puts("continuous transit / cancellation / slope / persistent return OK");
    d=Dive{};d.eye={0,-4,17};d.diving=true;
    d.anchors.push_back({{0,-4,.4f+17},{0,-3,17.4f},.05f});
    c={};c.hand[1]={{0,0,.4f},true,true,false};step(c);assert(d.hold[1]==-2);
    for(int i=0;i<12;i++){c.hand[1].local.z-=.015f;step(c);}
    assert(d.eye.z>17.16f&&std::abs(d.palm[1].z-17.4f)<.06f);
    step({});assert(d.hold[1]==-1);
    for(float direction:{1.f,-1.f}){
        d=Dive{};d.eye={0,-5,18};d.diving=true;
        c={};c.hand[0]={{.18f,0,.3f},true,false,false};step(c);
        for(int i=0;i<12;i++){c.hand[0].local.y-=direction*.012f;step(c);}
        assert(d.velocity.y*direction>1&&d.pitch*direction>.04f&&len(d.wake(d.palm[0]))>0);
        c.assist=true;step(c);for(int i=0;i<20;i++)step({});
        assert(!d.assist&&std::abs(d.pitch)<.001f);
    }
    std::puts("grip / pull / tracking loss / one arm swim / view assist / wake OK");
}
