#include "Trip.h"
#include <cassert>
using namespace OASIS::GT94;
struct V {
    double x,y,z;
    V operator+(V a)const{return{x+a.x,y+a.y,z+a.z};}
    V operator-(V a)const{return{x-a.x,y-a.y,z-a.z};}
    V operator*(double k)const{return{x*k,y*k,z*k};}
    double Length()const{return std::sqrt(x*x+y*y+z*z);}
};
struct Knot {V p;double station,height;};
int main(){
    Console c;
    c.Input(.2,.1,false);assert(c.selected==Weather);
    c.Input(.8,0,true);c.Input(.9,0,true);assert(c.TargetKmh(8000,false,false)==100);
    c.Input(0,0,false);c.Input(0,0,true);assert(c.TargetKmh(8000,false,false)==400);
    c.Input(0,0,false);c.Input(0,0,true);assert(c.TargetKmh(8000,false,false)==800);
    assert(c.TargetKmh(10,false,false)==36);
    assert(c.TargetKmh(500,true,false)==0);
    c.Input(-1,0,false);c.Input(0,0,false);assert(c.Input(0,-1,true));
    assert(!c.Input(0,-1,true));
    Console w;
    w.Input(-.9,0,false);
    assert(w.selected==Windows);
    for(int i=1;i<=4;i++){
        w.Input(0,0,true);
        w.Input(0,0,true);
        assert(w.SidesOpen()==bool(i&1));
        assert(w.RoofOpen()==bool(i&2));
        w.Input(0,0,false);
    }
    w.Input(0,-.8,false);assert(w.selected==MapTile);
    w.Input(0,0,true);assert(w.mapOpen&&!w.details);
    w.Input(0,0,true);assert(!w.details);
    w.Input(1,0,false);assert(w.mapX==1);
    w.Input(1,0,false);assert(!w.mapX);
    w.Input(0,0,true);assert(w.details);
    w.Input(0,0,false,true);assert(!w.mapOpen&&!w.details&&w.selected==MapTile);
    w.Input(0,0,false);w.Input(-1,0,false);assert(w.selected==Wheels);
    w.Input(0,0,false);w.Input(1,0,false);assert(w.selected==MapTile);
    w.Input(0,0,false);w.Input(1,0,false);assert(w.selected==Rescue);
    w.state[Drive]=3;
    auto cruise=w.Command(10000,false,false);
    assert(cruise.mechanicalKmh==100 && cruise.travelFactor==8);
    assert(w.Command(10000,false,true).travelFactor==1);
    Trip t;assert(std::isinf(t.Hours(1)));
    for(int i=0;i<500;i++)t.Sample(25,1);
    assert(std::abs(t.Hours(90000)-1.)<1e-9);
    std::array<Knot,3> path{{{{-100,0,6371000},0,4},{{0,0,6371000},100,5},{{100,0,6371000},200,6}}};
    assert(NearestStation(path,V{25,-35,6371000})==125);
    auto pose=RightLane(path,125);
    assert(pose.forward.x==1 && std::abs(pose.position.y-2.75)<.001);
    assert(std::abs(pose.position.Length()-6371005.25)<.001);
    std::array<Knot,2> west{{{{0,6371000,0},0,0},{{-100,6371000,0},100,0}}};
    assert(RightLane(west,50).position.z>2.749);
}
