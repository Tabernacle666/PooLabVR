// g++ -std=c++20 -O2 tools/test_contact_spray.cpp -o spray && ./spray <atlas>
#include "../src/app/CoopBlade.h"
#include "../src/app/VehicleFourTraxDynamics.h"
#include <cassert>
#include <iostream>
using namespace OASIS;
using namespace OASIS::Matter;
using namespace OASIS::VehicleLab;
int main(int argc,char** argv){
    assert(argc==2);
    ActiveEarthAtlas=std::make_unique<EarthAtlas>(argv[1]);
    PlanetSurface surface{{{0,-Planet::Radius,0}}};
    EarthSoilAdmission earth(*ActiveEarthAtlas,surface);
    earth.OpenYard();
    auto home=surface.RadialContact(surface.body.center+Yard::Point(0.,-38.));
    auto r=earth.Acquire(*home);
    assert(r);
    const auto at=[&](Tangent2 p){return r->Position(p,r->soil.Height(p)+r->patch.WaterDepth(r->patch.Key(p)));};
    const auto origin=at({64.,64.});
    constexpr double dt=1./120.;
    auto& quad=r->drive;
    quad.setup=FourTraxSoilSetup();
    auto& trike=r->TrikeDrive();
    const auto roll=[&](AtcSoilDrive& drive,double x,double speed){
        AtcSoilMotion m{x,64.,0.,speed,0.,0.,speed/drive.setup.wheelRadiusM,speed/drive.setup.frontRadiusM};
        drive.Resolve(m,0.,0.,0.,dt);
    };
    roll(quad,62.,16.);roll(trike,66.,-16.);
    earth.Tick(dt);
    int forward=0,reverse=0,waves=0;
    double reach=0.;
    earth.VisitSpray([&](WorldPoint p,WorldPoint v,const SoilHistory& h,double,double duration,unsigned mask,unsigned kind){
        if(kind==Ripple){assert(mask);++waves;}
        if(kind!=Sheet)return;
        assert(h.waterFraction>.99);
        const double vz=EarthGeo::Dot(v,r->north);
        if(r->Local(p).x<64.){assert(vz<0.);++forward;}
        else{assert(vz>0.);++reverse;}
        reach=std::max(reach,std::abs(vz)*duration);
    });
    std::cout<<forward<<" forward, "<<reverse<<" reverse, "<<waves<<" waves, theoretical reach "<<reach<<" m"<<std::endl;
    assert(forward==4&&reverse==3&&waves==7&&reach>=10.);
    // No endless emission from a stationary tyre. No volume in the FX layer.
    for(int i=0;i<400;++i){roll(quad,62.,0.);roll(trike,66.,0.);earth.Tick(dt);}
    earth.VisitSpray([](auto...){assert(false);});
    assert(r->patch.WaterDeltaM3()==0.);
    SoilHistory sand{},gravel{},dry{},moss{},snow{},mud{};
    sand.sandFraction=gravel.gravelFraction=dry.dryEarthFraction=moss.mossFraction=snow.snowFraction=1.;
    const auto spray=[&](SoilHistory h){earth.Scatter(origin,r->up,r->north,h,15.);};
    spray(sand);spray(dry);spray(moss);spray(snow);spray(mud);
    for(int i=0;i<100;++i)spray(gravel);
    int dust=0,chips=0,stones=0,sheets=0;
    earth.VisitSpray([&](auto,auto,const SoilHistory& h,double,double,unsigned,unsigned kind){
        if(kind==Dust){assert(h.sandFraction+h.gravelFraction+h.dryEarthFraction==1.);++dust;}
        if(kind==Chips){assert(h.mossFraction+h.dryEarthFraction==1.);++chips;}
        if(kind==Pebble){assert(h.gravelFraction==1.);++stones;}
        if(kind==Sheet)++sheets;
    });
    std::cout<<"Dust "<<dust<<", fragments "<<chips<<", occasional gravel "<<stones<<", sheets "<<sheets<<std::endl;
    assert(dust==102&&chips==2&&stones>0&&stones<25&&sheets==2);
    SprayContact sample;
    sample.Sample(r->patch,{}, {},{0.,10.},12.,600.,0.,dt);
    assert(!sample.pending); // bare asphalt
    SoilColumn mat{};
    mat.thicknessM=.15;mat.coverM=.05;mat.rooted=true;mat.cover=SoilCover::Moss;
    mat.history.gravelFraction=1.;
    sample.Sample(r->patch,mat, {},{0.,10.},12.,0.,0.,dt);
    assert(!sample.pending); // wheel in the air
    sample.Sample(r->patch,mat, {},{0.,10.},12.,600.,0.,dt);
    assert(sample.pending&&sample.material.mossFraction==1.);
    for(int i=0;i<600;++i)spray(mud);
    int count=0;earth.VisitSpray([&](auto...){++count;});
    assert(count==288);
    for(int i=0;i<420;++i)earth.Tick(dt);
    earth.VisitSpray([](auto...){assert(false);});
    earth.Footstep(origin,r->north,2.);
    int footprints=0;
    earth.VisitSpray([&](auto,auto,const SoilHistory& h,double,double,unsigned,unsigned kind){
        assert(h.waterFraction==1.);if(kind==Ripple)++footprints;
    });
    assert(footprints==1);
    // A returning clod must scatter the material it hits, even if the
    // incoming parcel is snow. Sampling has no effect on volume.
    const double base=r->patch.EditedVolumeDelta();
    const double water=r->patch.WaterDeltaM3();
    assert(earth.Launch(origin+r->up*1.2,r->up*(-3.),.001,snow,true));
    int incoming=0,receiving=0;
    for(int i=0;i<48;++i){
        earth.Tick(dt);
        earth.VisitSpray([&](auto,auto,const SoilHistory& h,double age,double,unsigned,unsigned kind){
            if(kind==Crown&&h.snowFraction==1.&&age==0.)++incoming;
            if(kind==Sheet&&h.waterFraction==1.&&age==0.)++receiving;
        });
    }
    assert(incoming==1&&receiving==1);
    assert(std::abs(r->patch.EditedVolumeDelta()-base-.001)<1.e-8);
    assert(std::abs(r->patch.WaterDeltaM3()-water)<1.e-8);
    std::cout<<"Contacts, budget and receiving water OK\n";
}
