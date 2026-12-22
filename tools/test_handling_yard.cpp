// g++ -std=c++20 -O2 tools/test_handling_yard.cpp -o yard && ./yard <unpacked atlas>
#include "../src/app/HandlingYardMesh.h"
#include "../src/app/HandlingShovel.h"
#include "../src/app/VehicleFourTraxDynamics.h"
#include <iostream>
#include <cassert>
using namespace OASIS;
using namespace OASIS::Matter;
using namespace OASIS::VehicleLab;
int main(int argc,char** argv){
    assert(argc>1);
    ActiveEarthAtlas=std::make_unique<EarthAtlas>(argv[1]);
    PlanetSurface surface{{{0,-Planet::Radius,0}}};
    EarthSoilAdmission earth(*ActiveEarthAtlas,surface);
    earth.OpenYard();
    const auto g=EarthGeo::Geographic(Yard::Centre());
    std::cout.precision(10);
    std::cout<<"Sable des Forges "<<g.lat<<", "<<g.lon<<std::endl;
    const auto target=EarthGeo::Direction(46.396292,-72.692589)*Planet::Radius;
    assert((target-Yard::Centre()).Length()<23.);
    const auto montreal=EarthGeo::Direction(45.51349729,-73.56981404)*Planet::Radius;
    assert(earth.Locate(montreal)!=earth.YardKey()&&!Yard::Overlaps(montreal,Yard::Mid));
    for(int z=-50;z<=50;++z)for(int x=-50;x<=50;++x){
        const auto p=Yard::Point(x,z);
        assert(!ActiveEarthAtlas->At(p).Water()&&earth.Locate(p)==earth.YardKey());
        assert(EarthMatter::Technical(p,*ActiveEarthAtlas));
        assert(Yard::Overlaps(p,Yard::HalfPad+.01));
    }
    assert(!Yard::Overlaps(Yard::Point(51.,0.),Yard::HalfPad));
    const auto centre=surface.body.center+Yard::Centre();
    auto home=surface.RadialContact(surface.body.center+Yard::Point(0.,-38.));
    assert(home);
    auto r=earth.Acquire(*home);assert(r&&r->key==earth.YardKey());
    auto& field=r->patch;
    const auto key=[&](double x,double z){return field.Key({x+64.,z+64.});};
    assert(field.IsAsphalt(key(0,-38))&&field.Read(key(0,-38)).thicknessM==0.);
    for(double z:{-49.95,49.95})for(double x:{-49.95,49.95}){
        assert(field.IsAsphalt(key(x,z))&&field.InMatterDomain(key(x,z)));
        assert(!field.IsAsphalt(key(x*1.01,z)));
    }
    assert(field.WaterDepth(key(0,0))>.29&&field.WaterDepth(key(5,0))==0.);
    const auto start=field.EditedVolumeDelta();
    unsigned count=0;
    for(auto pile:Yard::Stocks){
        const auto k=key(pile.x,pile.z);
        assert(field.SurfaceDelta(k)>.9*pile.height);
        assert(field.SurfaceKind(k)!=9);
        assert(r->Leaves().contains({k.x/20,k.y/20}));
        assert(earth.Floor(surface.body.center+Yard::Point(pile.x,pile.z)));
        ++count;
    }
    size_t triangles=0,wet=0,hearths=0;
    std::set<SoilCellKey> groups;
    for(const auto& [k,l]:r->Leaves()){
        if(field.WaterDepth({20*k.x+10,20*k.y+10})>0.)++wet;
        groups.insert({k.x/2,k.y/2});
        EarthSoilCut(l).Detail([&](auto,auto,auto,unsigned kind){++triangles;});
    }
    Yard::Hearths(surface,[&](auto,auto,auto,auto,float){++hearths;});
    assert(r->Leaves().at({32,32})->cover[0]==12u);
    assert(std::abs(r->Leaves().at({32,32})->height[0]-r->Ground({64.,64.})-field.WashLevel)<1.e-4);
    assert(std::abs(r->soil.Height({64.,64.})+field.WaterDepth(key(0,0))-r->Ground({64.,64.})-field.WashLevel)<1.e-4);
    assert(hearths&&wet&&triangles==800*r->Leaves().size());
    double area=0.;
    surface.LocalTriangles(centre,128,[&](auto a,auto b,auto c){
        Yard::Paint(surface.body.center,a,b,c,[&](auto x,auto y,auto z,bool paved){
            if(!paved)return;
            auto i=r->Local(x),j=r->Local(y),k=r->Local(z);
            area+=.5*std::abs((j.x-i.x)*(k.y-i.y)-(j.y-i.y)*(k.x-i.x));
        });
    });
    std::cout<<count<<" piles, "<<area<<" m2, "<<start<<" m3, "<<triangles<<" triangles, "
             <<groups.size()<<" groups, "<<hearths<<" hearth triangles"<<std::endl;
    assert(std::abs(area-10000.)<.01);
    const auto tick=[&]{earth.Tick(1./72.);return earth.SnapshotChanges().size();};
    for(int i=0;i<72;++i)assert(!tick()&&!r->mobility.LastWork());
    HandlingShovel shovel;
    shovel.Input(true,true,true,1);shovel.Input(true,false,false,VehicleInteraction::ExitHoldNs()+1);
    assert(!shovel.Equipped());
    shovel.Input(true,true,true,2000000000);shovel.Input(true,false,false,2100000000);
    assert(shovel.Equipped());
    assert(!shovel.Pull(1.)&&!shovel.Pull(.02)&&shovel.Pull(.33)&&!shovel.Pull(.9));
    assert(!shovel.Pull(.01)&&shovel.Pull(.67));
    const auto above=[&](double x,double z){
        auto p=earth.Floor(surface.body.center+Yard::Point(x,z));assert(p);return *p+Yard::Up()*1.15;
    };
    assert(shovel.Use(earth,above(-36,36),Yard::Up()*-1.));
    assert(std::abs(shovel.Volume()-.012)<1.e-8);
    assert(std::abs(field.EditedVolumeDelta()+shovel.Volume()-start)<1.e-8);
    assert(shovel.Use(earth,above(0,-28),Yard::Up()*-1.));
    assert(!shovel.Volume()&&std::abs(field.EditedVolumeDelta()-start)<1.e-8);
    assert(tick()>0);
    for(bool snow:{false,true}){
        auto pos=above(snow?6.:-6.,-20.);
        assert(earth.Project(pos,Yard::Up()*-1.,snow));
    }
    const auto sum=[&]{return field.EditedVolumeDelta()+r->mobility.MobileVolume();};
    for(int i=0;i<216;++i)tick();
    assert(std::abs(sum()-start-.064)<1.e-7);
    // An oversteep deposit must redistribute on the asphalt and stop.
    const auto bank=key(-2,15);
    field.Deposit(bank,{1.4,BedHistory(Bed::Sand)});
    const auto volume=sum();
    int publications=0;
    for(int i=0;i<360;++i)publications+=tick()>0;
    assert(field.SurfaceDelta(bank)<1.4&&std::abs(sum()-volume)<1.e-7);
    assert(publications>0&&publications<=121);
    for(int i=0;i<72;++i)assert(!tick()&&!r->mobility.LastWork());
    FourTraxDynamics quad;
    quad.ChangeSoil(&r->drive,0.);
    quad.x=28.;quad.z=94.;
    quad.SetBlade(true);quad.bladeUp=false;
    for(int j=0;j<150;++j)quad.Step({},0,128,0,128);
    assert(quad.bladeAngle==0.);
    const auto before=field.SurfaceDelta(key(-36,33.5));
    for(int j=0;j<240;++j){
        quad.Step({0.,.8,0.,0.,AtcGear::First},0,128,0,128);
        earth.Tick(1./120.);earth.SnapshotChanges();
    }
    std::cout<<"MT2 publications "<<publications<<", plow travel "<<quad.z-94.
             <<" m, sand "<<before<<" -> "<<field.SurfaceDelta(key(-36,33.5))<<std::endl;
    assert(quad.z>94.&&field.SurfaceDelta(key(-36,33.5))!=before);
    assert(std::abs(sum()-volume)<1.e-6);
    quad.SetBlade(false);
    r->mobility.ReleaseTreads();
    for(int i=0;i<720;++i)tick();
    for(int i=0;i<72;++i)assert(!tick()&&!r->mobility.LastWork());
    // A blade held still cannot strip turf. A real pass charges and
    // breaks the mat where its cutting edge crosses the sod.
    AtcSoilDrive sod(field,ReceptionMud,0.,0.);
    sod.setup=FourTraxSoilSetup();
    const auto turf=key(36.,9.5);
    assert(field.RootSupports(field.Read(turf)));
    AtcSoilMotion sweep{100.,64.+9.5-1.568,0.,0.,0.,0.};
    sod.PlowSweep(sweep,1.568,-.12,1.2192,.1);
    assert(field.RootSupports(field.Read(turf)));
    sweep.forwardMps=1.;
    sod.PlowSweep(sweep,1.568,-.12,1.2192,.1);
    assert(!field.RootSupports(field.Read(turf)));
    assert(std::abs(sum()-volume)<1.e-6);
    auto v=sum();
    r.reset();
    earth.Admit(surface.body.center+EarthGeo::Direction(-85.,40.)*Planet::Radius);
    earth.OpenYard();
    r=earth.Acquire(*home);
    assert(r&&(&field==&r->patch)&&std::abs(sum()-v)<1.e-8);
    std::cout<<"rest, return and volume OK"<<std::endl;
}
