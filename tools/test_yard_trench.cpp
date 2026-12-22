// g++ -std=c++20 -O2 tools/test_yard_trench.cpp -o trench && ./trench <staged earth directory>
#include "../src/app/HandlingYardMesh.h"
#include "../src/app/MunicipalDynamics.h"
#include "../src/app/VehicleFourTraxDynamics.h"
#include "../src/app/HandlingShovel.h"
#include <cassert>
#include <iostream>
using namespace OASIS;
using namespace OASIS::VehicleLab;
using namespace OASIS::Matter;
using T=YardTrench;

int main(int argc,char** argv){
    assert(argc==2);
    ActiveEarthAtlas=std::make_unique<EarthAtlas>(argv[1]);
    PlanetSurface surface{{{0,.582524271-Planet::Radius,0}},5000.};
    EarthSoilAdmission earth(*ActiveEarthAtlas,surface);
    earth.OpenYard();
    const auto site=surface.body.center+Yard::Point(-20.,0.);
    auto r=earth.Acquire(*surface.RadialContact(site));
    assert(r&&r->key==EarthSoilAdmission::YardKey());
    auto& p=r->patch;
    auto tick=[&](){earth.Tick(1./72.);earth.SnapshotChanges();};
    const auto datum=r->trenchDatum;
    const auto near=[](double x,double y){return std::abs(x-y)<1.e-6;};
    const auto centre=p.Key({44.,64.});
    assert(near(p.WaterDepth(centre),2.)&&p.Read(centre).looseHistory.gravelFraction==1.);
    assert(!p.InTrench({414,640})&&!p.InTrench({465,640}));
    double initial=0.,previous=0.;
    for(int z=490;z<=790;++z){
        const double depth=datum-r->soil.Height({44.,z*.1});
        assert(depth>=-1.e-7&&depth<=2.000001);
        assert(std::abs(depth-previous)<.023);
        assert(near(depth,datum-r->soil.Height({44.,128.-z*.1})));
        if(z>=590&&z<=690)assert(near(depth,2.));
        if(z==490||z==790)assert(near(depth,0.));
        for(int x=415;x<465;++x){
            initial+=p.WaterDepth({x,z})*.01;
            if(z<790){
                const auto& leaf=*r->Leaves().at({x/20,z/20});
                assert(leaf.cover[(z%20)*20+x%20]==6);
                assert(std::abs(leaf.height[(z%20)*21+x%20]-datum+depth)<.0001);
            }
        }
        previous=depth;
    }
    size_t hearths=0;
    Yard::Hearths(surface,[&](auto,auto,auto,auto,float){++hearths;});
    assert(hearths>0);
    assert(near(initial,200.)&&near(p.WaterDepth({640,640}),.295));
    assert(!p.FlowingFilm());
    std::set<SoilCellKey> groups;
    for(const auto& [k,leaf]:r->Leaves())groups.insert({k.x/2,k.y/2});
    assert(groups.size()<=Yard::InitialGroups);
    std::cout<<"groups "<<groups.size()<<" datum "<<datum<<" water "<<initial<<" leaves "<<r->Leaves().size()<<std::endl;
    // Walk the ramps with the same eye and local floor calls as VR.
    SurfaceWalk walker{};
    auto eye=r->Position({44.,49.},datum+1.72);
    for(int i=0;i<=300;++i){
        auto proposed=r->Position({44.,49.+i*.1},surface.body.Altitude(eye));
        eye=walker.Move(surface,proposed,1./72.,1.72,nullptr,nullptr,earth.Floor(proposed));
        if(i==150)assert(near(surface.body.Altitude(eye),datum-.28));
    }
    assert(near(surface.body.Altitude(eye),datum+1.72));
    HandlingShovel hand;
    hand.Input(true,true,true,1);hand.Input(true,false,false,100000);
    const auto grip=r->Position({44.,64.},datum+1.17);
    hand.Stir(earth,grip,r->up*(-1.),100000000);
    assert(hand.Stir(earth,grip+r->east*.06,r->up*(-1.),118000000));
    assert(earth.nextRipple==1&&hand.Volume()==0.);
    assert(hand.Use(earth,grip,r->up*(-1.)));tick();
    assert(near(hand.Volume(),.012)&&near(p.WaterDeltaM3(),-.012));
    assert(hand.Use(earth,grip,r->up*(-1.)));tick();
    assert(near(hand.Volume(),0.)&&near(p.WaterDeltaM3(),0.));
    for(bool back:{false,true}){
        MunicipalDynamics d;
        d.x=44.;d.z=64.;d.height=datum-2.;
        auto& load=back?d.rear:d.front;
        const double capacity=back?.20:.89;
        const auto cut=[&](bool dump){
            d.Cut(*r,{0,0,1.2},back?.61:2.08,0.,.012,1./144.,&load,back,dump,&earth);
            tick();
        };
        for(int i=0;i<180;i++)cut(false);
        std::cout<<"bucket "<<load.volume<<" m3 "<<load.mass<<" kg"<<std::endl;
        assert(near(load.volume,capacity)&&near(load.mass,capacity*1000.)&&near(load.mix.waterFraction,1.));
        assert(near(p.WaterDeltaM3(),-capacity)&&p.Trench().level<0.);
        for(int i=0;i<160;i++)cut(true);
        assert(near(load.volume,0.)&&near(p.WaterDeltaM3(),0.));
    }
    for(bool four:{false,true}){
        auto& drive=r->drive;
        drive.ClearContacts();
        drive.setup=four?FourTraxSoilSetup():AtcSoilSetup{};
        AtcSoilMotion m{44.,64.,0.,0.};
        double high=0.,peak=0.;
        for(int i=0;i<3600;++i){
            drive.Resolve(m,0.,0.,0.,1./240.);
            high=std::max(high,drive.BodyWorldHeight()-(datum-2.));
            peak=std::max(peak,drive.buoyancyN);
            if(i%3==0)tick();
        }
        std::cout<<"ATV "<<drive.setup.massKg<<" kg peak "<<peak<<" N rise "<<high<<" m final "<<drive.BodyWorldHeight()-datum+2.<<std::endl;
        assert(peak>drive.setup.massKg*9.81&&high>.025&&high<2.);
        assert(drive.buoyancyN<drive.setup.massKg*9.81&&drive.Starved());
        assert(std::abs(drive.BodyWorldHeight()-datum+2.)<.2);
    }
    // Different approach speeds must retain different stopping distances.
    double lastStop=0.;
    for(double speed:{3.,8.}){
        r->drive.ClearContacts();
        FourTraxDynamics atv;
        atv.x=44.;atv.z=50.;atv.speed=speed;atv.ChangeSoil(&r->drive,0.);
        double maxBuoyancy=0.;
        for(int i=0;i<720;i++){
            atv.Step({},0.,128.,0.,128.);
            maxBuoyancy=std::max(maxBuoyancy,r->drive.buoyancyN);
            if(i%2==0){earth.Tick(1./60.);earth.SnapshotChanges();}
        }
        std::cout<<"entry "<<speed<<" m/s stop "<<atv.z<<" peak "<<maxBuoyancy<<std::endl;
        assert(atv.z>50.&&atv.z>lastStop&&maxBuoyancy>0.);
        lastStop=atv.z;
    }
    MunicipalDynamics loader;
    loader.x=44.;loader.z=46.;loader.height=r->soil.Height({44.,46.});loader.lift=5.;
    double peak=0.;bool bottom=false;
    for(int i=0;i<3600&&loader.z<81.;++i){
        loader.Step(*r,{.forward=.85},1./144.,&earth);
        if(i%2)tick();
        peak=std::max(peak,loader.buoyancyN);
        bottom|=loader.height<datum-1.95;
        assert(!loader.Starved());
    }
    std::cout<<"loader z "<<loader.z<<" lift "<<peak<<" N"<<std::endl;
    assert(loader.z>=81.&&bottom&&peak>10000.&&peak<7320.*9.81);
    SoilHistory liquid{};liquid.waterFraction=1.;
    const auto nozzle=r->Position({44.,64.},datum+1.25);
    assert(earth.Project(nozzle,r->up*(-1.),liquid));
    const auto prior=p.WaterDeltaM3();
    for(int i=0;i<36;++i)tick();
    assert(near(p.WaterDeltaM3()-prior,.032));
    const auto water=p.WaterDeltaM3();
    const auto solid=p.EditedVolumeDelta()+r->mobility.MobileVolume();
    auto sand=BedHistory(Bed::Sand);
    const auto origin=r->Position({44.,64.},datum+1.25);
    assert(earth.Project(origin,r->up*(-1.),sand));
    for(int i=0;i<18;++i)tick();
    assert(r->mobility.MobileVolume()>.030);
    for(int i=0;i<120;++i)tick();
    assert(r->mobility.MobileVolume()<.001);
    assert(near(p.EditedVolumeDelta()+r->mobility.MobileVolume()-solid,.032));
    assert(near(p.WaterDeltaM3(),water));
    std::cout<<"sand landed "<<p.EditedVolumeDelta()+r->mobility.MobileVolume()-solid<<" m3"<<std::endl;
    // Sweep sand over the two opposite lips using the actual transfer paths.
    for(int z=608;z<620;++z)p.Deposit({465,z},{.25,sand});
    auto& drive=r->drive;drive.ClearContacts();drive.setup=FourTraxSoilSetup();
    AtcSoilMotion m{48.1,61.4,-std::numbers::pi/2.};
    drive.Resolve(m,0.,0.,0.,1./120.);
    const double before=p.EditedVolumeDelta();
    m.forwardMps=1.;
    const double edge=m.x+drive.BodyOffset(m.yaw).x-46.59;
    drive.PlowSweep(m,edge,datum-drive.BodyHeight()-edge*std::tan(-drive.BodyPitch()),1.2192,.09);
    assert(p.SurfaceDelta({464,614})> -1.99&&near(p.EditedVolumeDelta(),before));
    for(int z=660;z<686;++z)p.Deposit({414,z},{.23,sand});
    const double beforeBlade=p.EditedVolumeDelta();
    MunicipalDynamics blade;
    // The shared loader moves loose material on crossing the cell centre.
    blade.blade=true;blade.z=67.3;blade.yaw=std::numbers::pi/2.;blade.speed=2.4;
    blade.x=41.39-blade.Edge().f;blade.height=datum+.01-blade.Edge().h;
    const auto previousEdge=blade.Chart(blade.Edge());
    blade.Cut(*r,blade.Edge(),2.5,0.,.12,.05,nullptr,false,false);
    blade.x+=.12;
    blade.Sweep(*r,previousEdge,blade.yaw);
    double moved=0.;
    for(int x=415;x<465;++x)moved+=std::max(0.,p.SurfaceDelta({x,673})+2.);
    assert(moved>.01&&p.SurfaceDelta({414,673})<.23&&near(p.EditedVolumeDelta(),beforeBlade));
    std::cout<<"both blades transferred sand"<<std::endl;
    MunicipalDynamics dump;
    dump.front.Load({.30,sand},1.);
    dump.x=44.;dump.z=65.;dump.height=datum;
    const auto start=p.EditedVolumeDelta()+r->mobility.MobileVolume();
    for(int i=0;i<180;i++){
        dump.Cut(*r,{0,0,.55},2.08,0.,0.,1./72.,&dump.front,false,true,&earth);
        tick();
    }
    assert(near(dump.front.volume,0.));
    assert(near(p.EditedVolumeDelta()+r->mobility.MobileVolume()-start,.30));
    const auto cut=p.Extract(centre,.1);
    assert(cut.thicknessM>0.);
    p.SettleWater(.01,[&](auto k){return r->Ground({(k.x+.5)*.1,(k.y+.5)*.1})+p.SurfaceDelta(k);});
    assert(near(p.Trench().bed[T::Index(centre.x,centre.y)],p.SurfaceDelta(centre)));
    const auto waterBefore=p.WaterDeltaM3();
    // A full-width causeway with a 2.4 m crown and 1.5:1 toes.
    for(int x=T::Left;x<T::Right;++x)for(int z=590;z<690;++z){
        const double offset=std::max(0.,std::abs((z+.5)*.1-T::Z)-1.2);
        const double thickness=std::max(0.,2.25-offset/1.5);
        p.Deposit({x,z},{thickness,sand});
    }
    p.SettleWater(.01,[&](auto k){return r->Ground({(k.x+.5)*.1,(k.y+.5)*.1})+p.SurfaceDelta(k);});
    assert(p.WaterDepth(centre)==0.&&r->soil.Height({44.,64.})>datum);
    for(int i=0;i<72;++i)tick();
    for(double x=41.7;x<46.4;x+=.1){
        assert(p.WaterDepth(p.Key({x,64.}))==0.);
        assert(r->soil.Height({x,64.})>datum);
    }
    assert(near(p.WaterDeltaM3(),waterBefore));
    std::cout<<"emerged sand, spill queued "<<p.Trench().spill<<" m3"<<std::endl;
}
