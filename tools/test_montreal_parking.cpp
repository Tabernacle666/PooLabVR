#include "../src/app/CanadaDrive.h"
#include "../src/core/MontrealParking.h"
#include <cassert>
#include <iostream>
using namespace OASIS;
using namespace OASIS::VehicleLab;
int main(int argc,char** argv){
    assert(argc==2);
    ActiveEarthAtlas=std::make_unique<EarthAtlas>(argv[1]);
    FirstPlanetReception=true;
    PlanetSurface surface{{{0,-Planet::Radius,0}}};
    const auto& body=surface.body;
    EarthSoilAdmission earth(*ActiveEarthAtlas,surface);
    const auto at=[&](double x,double z){return body.center+MontrealParking::Point(x,z);};
    unsigned tris=0;
    for(int x=-75;x<75;x+=25)for(int z=-75;z<75;z+=25){
        const auto a=at(x,z),b=at(x+25,z),c=at(x+25,z+25),d=at(x,z+25);
        const auto area=[](WorldPoint a,WorldPoint b,WorldPoint c){return ((b.x-a.x)*(c.z-a.z)-(c.x-a.x)*(b.z-a.z))*.5;};
        double sum=0.;
        auto check=[&](auto u,auto v,auto w,Pavement::Bed bed){
            sum+=area(u,v,w);++tris;
            assert(Pavement::At((u+v+w)*(1./3.),body)==bed);
        };
        if(!Pavement::Partition(body,a,b,c,check))check(a,b,c,Pavement::Bed::Native);
        if(!Pavement::Partition(body,a,c,d,check))check(a,c,d,Pavement::Bed::Native);
        assert(std::abs(sum-area(a,b,c)-area(a,c,d))<1.e-6);
    }
    for(double x:{-6.,-3.,0.,6.,10.}){
        const auto p=at(x,x==10.?-37.:-38.);
        assert(!ActiveEarthAtlas->At(p-body.center).Water());
        const auto point=surface.RadialContact(p);assert(point);
        auto r=earth.Acquire(*point);assert(r);
        assert(r->patch.IsAsphalt(r->patch.Key(r->Local(*point))));
    }
    TouringTyre tyre;
    auto p=at(-18.,-38.);
    auto region=earth.Acquire(*surface.RadialContact(p));
    assert(region);
    for(int i=0;i<144;++i){
        const auto offset=i/18.;
        tyre.Step(&earth,p+MontrealParking::North()*offset,MontrealParking::North(),3000.,.175,.288,4.,4.,offset/.288,0,1./72.);
        earth.Tick(1./72.);earth.SnapshotChanges();
    }
    unsigned marks=0;
    for(auto& [_,l]:region->Leaves())if(l->print)for(auto m:*l->print)marks+=bool(m.code);
    std::cout<<"Montreal parking: "<<tris<<" triangles, 5 dry asphalt bays, "<<marks<<" tyre marks"<<std::endl;
    assert(marks>100);
}
