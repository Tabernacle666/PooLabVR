// g++ -std=c++20 -O2 tools/test_urban_pool.cpp -o pool && ./pool <unpacked earth>
#include "../src/app/MunicipalDynamics.h"
#include <cassert>
#include <iostream>
using namespace OASIS;
using Tool=EarthSoilAdmission::PoolTool;
using Basin=Matter::PoolBasin;
static bool nearEqual(double a,double b){return std::abs(a-b)<.00001;}
int main(int argc,char** argv){
    assert(argc==2);
    VehicleLab::MunicipalStick stick;
    assert(!stick.Route(1.,.5,0.,0.,true));
    assert(!stick.Route(1.,.5,1.,0.,true));
    stick.Route(0.,0.,1.,0.,true);
    assert(stick.Route(.6,0.,1.,0.,true));
    assert(stick.Route(.6,0.,0.,0.,true));
    stick.Route(0.,0.,0.,0.,true);
    assert(!stick.Route(0.,1.,1.,1.,true));
    stick.Route(0.,0.,0.,0.,true);
    assert(!stick.Route(0.,1.,1.,0.,false));
    ActiveEarthAtlas=std::make_unique<EarthAtlas>(argv[1]);
    FirstPlanetReception=true;
    // Survey origin calculated from the five original office footprints.
    PlanetSurface surface{{{-.156918,.582524271-Planet::Radius,160.481}}};
    EarthSoilAdmission earth(*ActiveEarthAtlas,surface);
    assert(earth.InstallPool());
    assert(UrbanServices::Reserved(-16.,18.,-12.,21.,0.));
    auto r=earth.Acquire(surface.RadialContact({-14.,0.,20.}).value());
    assert(r.get()==earth.PoolSite());
    auto& p=r->patch;auto& b=*p.Basin();
    auto pos=[&](double x,double h,double z){return r->Position({b.x+x,b.z+z},b.base+h);};
    auto key=[&](double x,double z){return p.Key({b.x+x,b.z+z});};
    auto aim=[&](WorldPoint origin,WorldPoint target,Tool t){return earth.UsePoolTool(origin,target-origin,t);};
    auto advance=[&](int frames){
        for(int i=0;i<frames;++i){earth.Tick(1./72.);earth.SnapshotChanges();}
    };
    const auto old=pos(4.4,1.65,0),through=pos(3.95,1.65,0);
    assert((earth.PoolWalk(old,through,1.65)-through).Length()>.19);
    assert(surface.body.Altitude(*earth.Floor(pos(-4.03,1.65,0)))>b.base+1.);
    const auto initial=b.Volume();
    assert(nearEqual(initial,Basin::Area*.72));
    assert(nearEqual(p.WaterDepth(key(0,0)),.72));
    assert(!p.WaterDepth(key(4.1,0)));
    // A cubic metre cut beneath the free surface lowers it without losing water.
    for(int i=-10;i<10;++i)for(int j=-10;j<10;++j){
        auto parcel=p.Excavate(key(.1*i+.05,.1*j+.05),.25,4.e6);
        assert(nearEqual(parcel.thicknessM,.25));
    }
    advance(6);
    assert(nearEqual(p.EditedVolumeDelta(),-1.));
    assert(nearEqual(b.Level(),.72-1./Basin::Area));
    assert(nearEqual(p.WaterDepth(key(0,0)),b.Level()+.25));
    assert(!aim(pos(6,.5,0),pos(0,0,0),Tool::Water));
    assert(aim(pos(6,2.,0),pos(0,0,0),Tool::Water));
    advance(4);
    assert(nearEqual(b.Volume(),initial+.45));
    b.Fill(Basin::Area+1.-b.Volume()-.1);
    advance(4);
    auto high=pos(0.,4.,0.);
    assert(aim(high,pos(0,0,0),Tool::Sand));
    advance(6);
    assert(nearEqual(b.Overflow(),.15)&&nearEqual(b.Level(),1.));
    assert(nearEqual(p.EditedVolumeDelta(),-.75));
    assert(aim(pos(6.,.55,0.),pos(4.,.55,0.),Tool::Wall));
    assert(b.outlets[6].torn);
    assert((earth.PoolWalk(old,through,1.65)-through).Length()<.001);
    advance(72);
    assert(b.Level()<1.&&b.Level()>.1&&b.Leaked()>0.&&p.WaterDepth(key(4.3,0))>0.);
    assert(aim(pos(6.,.55,0.),pos(4.,.55,0.),Tool::Wall));
    const auto saved=b.Volume();
    advance(72);assert(nearEqual(saved,b.Volume()));
    assert(!earth.StrikePool(*r,{b.x+4.3,b.z},b.base+1.4,{b.x+3.9,b.z},b.base+1.2));
    assert(earth.StrikePool(*r,{b.x+4.3,b.z},b.base+.5,{b.x+3.9,b.z},b.base+.5));
    for(int i=0;i<24000&&b.Level()>0.;++i)b.Step(1./24.);
    assert(!earth.SnapshotChanges().empty());
    assert(nearEqual(b.Level(),0.)&&b.Volume()>.74);
    assert(nearEqual(b.Volume()+b.Discharged(),Basin::Area+1.-.1));
    assert(p.WaterDepth(key(0.,0.))>0.);
    assert(aim(pos(6.,.55,0.),pos(4.,.55,0.),Tool::Wall));
    assert(aim(high,pos(0.,0.,0.),Tool::Water));
    advance(6);
    assert(b.Level()>0.);
    // A heap pressed against an intact panel can escape only above the rim.
    auto inside=key(-3.95,0.),outside=key(-4.05,0.);
    p.Deposit(inside,{.8,Matter::BedHistory(Matter::Bed::Sand)});
    advance(4);assert(!p.HasEditedColumn(outside));
    p.Deposit(inside,{1.8,Matter::BedHistory(Matter::Bed::Sand)});
    advance(4);assert(p.HasEditedColumn(outside));
    assert(nearEqual(p.EditedVolumeDelta(),-.75+.026));
    std::cout<<"Urban pool, controls, mass balance, tear, repair, overflow OK\n";
}
