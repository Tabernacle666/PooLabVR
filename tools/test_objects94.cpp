#include "../src/app/ObjectRecipe.h"
#include "../src/app/ObjectShovel.h"
#include <cassert>
#include <iostream>

using namespace OASIS::Objects94;
using namespace OASIS;

static void Network(){
    Circuit<4,5> n{};
    n.edges={Link{0,1,Service::Power,true},Link{1,2,Service::Power,true},
        Link{2,3,Service::Power,true},Link{3,1,Service::Power,true},Link{0,3,Service::RF,true}};
    n.sources[0]=3;n.Rebuild();
    assert(n.live[3]==3&&n.live[2]==1);
    n.Connect(0,false);assert(n.live[3]==2&&n.live[1]==0&&n.live[2]==0);
    n.Connect(0,true);n.Connect(1,false);assert(n.live[2]==1);
    assert(!n.Connect(1,false)&&n.revisions==4);
}
static void Dynamics(){
    Gesture vr{},other{};
    Lab lab;
    auto hit=[&](int i){auto c=targets[i].bounds.c;return lab.Cast(c-V{0,0,.65},{0,0,1},1.);};
    auto fire=[&](int i,Profile p){return lab.Use(vr,p,hit(i),3.1,true,.014).effect;};
    assert(lab.Light()&&lab.Screen()==Picture::Snow);
    for(auto p:{tools[Spade],tools[Stone],tools[Kettle],Profile{.62,.92,.18,0,.34}}){
        Lab fresh;
        assert(!fresh.Use(vr,p,hit(0),.24,false,0.));
        assert(fresh.Use(vr,p,hit(0),3.1,true,0.).effect==Result::Break);
        assert(fresh.Cast({-1.49,1.44,2.3},{0,0,1},1.2).id==-1);
    }
    assert(lab.Cast({1.4,1.71,3.6},{0,0,-1},1.).id==-2);
    assert(lab.Cast({1.53,1.47,2.1},{0,0,1},1.).id==-2);
    assert(fire(1,tools[Kettle])==Result::None&&lab.Light());
    assert(fire(1,tools[Stone])==Result::None&&lab.Light());
    assert(fire(5,tools[Kettle])==Result::Pour);
    assert(fire(5,tools[Kettle])==Result::None);
    assert(fire(6,tools[Kettle])==Result::Fill);
    assert(fire(5,tools[Dinner])==Result::Add);
    assert(fire(5,tools[Hand])==Result::Switch);
    assert(lab.Heat());
    assert(lab.Cast({1.32,1.33,5.2},{0,0,1},2.).id==7);
    lab.Tick(11.);assert(lab.kitchen.degrees==100.&&lab.kitchen.cooked>0.);
    for(int i=0;i<40;++i){
        lab.Tick(1./72.);
        lab.Use(other,tools[Hand],hit(2),0.,false,1./72.);
    }
    assert(lab.Screen()==Picture::Bars&&lab.kitchen.cooked>.21);
    assert(fire(1,tools[Spade])==Result::Sever);
    assert(!lab.Light()&&!lab.Heat()&&lab.Screen()==Picture::Black);
    const double was=lab.kitchen.cooked;
    lab.Tick(50.);assert(lab.kitchen.cooked==was&&lab.kitchen.degrees<60.);
    assert(!lab.Use(vr,tools[Hand],hit(1),0.,true,.24));
    lab.Use(vr,tools[Hand],{},0.,false,.01);
    assert(!lab.Use(vr,tools[Hand],hit(1),0.,true,.24));
    assert(lab.Use(vr,tools[Hand],hit(1),0.,false,.24));
    assert(lab.Light()&&lab.Heat()&&lab.Screen()==Picture::Bars);
    assert(fire(2,tools[Pliers])==Result::Sever&&lab.Screen()==Picture::Snow&&lab.Heat());
    lab.Tick(20.);assert(lab.kitchen.cooked==1.);
    assert(fire(5,tools[Hand])==Result::Drain&&!lab.Heat());
    assert(fire(5,tools[Dinner])==Result::Add&&lab.kitchen.cheese);
    assert(fire(5,tools[Hand])==Result::Serve&&lab.kitchen.served);
    assert(fire(1,tools[Pliers])==Result::Sever&&!lab.Light());
    for(int i=0;i<10;++i)lab.Use(vr,tools[Hand],hit(1),0.,false,.02,.15);
    assert(lab.Light());
    assert(fire(3,tools[Stone])==Result::None);
    assert(fire(3,tools[Knife])==Result::Score);
    for(int i=0;i<=100;++i){
        auto h=lab.Cast({-2.25+i*.002,1.45,0},{0,0,1},1.);
        lab.Use(vr,tools[Knife],h,3.1,false,.01);
    }
    assert(lab.marks.size()>26&&lab.marks.size()<45);
    assert(lab.marks.back().b.z<.49);
    auto h=lab.Cast({2.,1.,0},{0,-1,0},1.5);
    assert(h.id==4&&lab.Use(vr,tools[Stone],h,3.1,true,0.).effect==Result::Score);
    assert(lab.marks.back().b.y>.022);
    // A contact coming from inside the room must meet the wall before the feed.
    assert(lab.Cast({1.53,1.34,3.95},{0,0,-1},2.).id==-2);
    Kitchen a{},b{};a.water=b.water=1.;a.burner=b.burner=a.pasta=b.pasta=true;
    a.Tick(14.,true);for(int i=0;i<72*14;++i)b.Tick(1./72,true);
    assert(std::abs(a.cooked-b.cooked)<1.e-9);
    const auto rev=lab.net.revisions;
    for(int i=0;i<72000;++i)lab.Tick(1./72);
    assert(lab.net.revisions==rev);
    std::cout<<"contacts, typed network, simultaneous gestures, thermal continuity, recipe OK\n";
}
static void Geometry(){
    Recipe r;size_t count=0;
    for(auto& [key,list]:r.pieces){
        assert(key.second<std::size(palette));
        for(auto& t:list){
            assert(cross(t.b-t.a,t.c-t.a).Length()>1.e-10);
            ++count;
        }
    }
    assert(Visible(Pane,Lab{},0)&&Visible(SnowA,Lab{},0)&&!Visible(TestCard,Lab{},0));
    std::cout<<count<<" triangles incl. alternate CRT states, "<<r.pieces.size()<<" mesh groups\n";
}
static void Soil(const char* dir){
    ActiveEarthAtlas=std::make_unique<EarthAtlas>(dir);
    ActiveEarthMatter=std::make_unique<EarthMatter>(*ActiveEarthAtlas);
    PlanetSurface planet{{{0.,-Planet::Radius,0.}}};
    auto& body=planet.body;
    auto spawn=planet.RadialContact(body.center+Site::Spawn());assert(spawn);
    Site site(*spawn);
    EarthSoilAdmission soil(*ActiveEarthAtlas,planet);
    auto region=soil.Acquire(*spawn);assert(region);
    for(int x=-3;x<=3;++x)for(int z=-2;z<=8;++z){
        auto p=site.World({double(x),0.,double(z)});
        auto f=soil.Floor(p);assert(f&&std::abs(site.Local(*f).y)<.02);
    }
    auto walk=[&](double x){
        V p=site.World({x,1.65,2});
        for(int i=0;i<100;++i)p=Walk(p,p+site.z*.04,site,1.65);
        return site.Local(p);
    };
    assert(walk(0).z>5.9&&walk(1.5).z<2.85);
    Shovel s;
    auto& patch=region->patch;
    auto origin=site.World({0,1.32,0});
    auto at=patch.Key(region->Local(origin));
    double before=patch.Read(at).thicknessM;
    assert(s.Use(soil,origin,site.y*(-1.),2.));
    auto volume=s.Volume();assert(volume>0.&&volume<.012001);
    assert(patch.Read(at).thicknessM<before);
    auto dest=origin+site.x*(-1.15);
    auto to=patch.Key(region->Local(dest));
    auto depth=patch.Read(to).thicknessM;
    assert(s.Use(soil,dest,site.y*(-1.),2.)&&s.Volume()==0.);
    assert(patch.Read(to).thicknessM>depth);
    assert(!soil.SnapshotChanges().empty());
    assert(soil.Project(origin,site.y*(-1.),true));
    for(int i=0;i<72;++i)soil.Tick(1./72.);
    assert(!soil.SnapshotChanges().empty());
    std::cout<<"Kénogami site, wall, door, shovel "<<volume*1000.<<" L and MatterGun OK\n";
}
int main(int argc,char** argv){
    Network();Dynamics();Geometry();Soil(argc>1?argv[1]:"assets/earth");
}
