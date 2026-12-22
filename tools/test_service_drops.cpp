// c++ -std=c++20 -O2 tools/test_service_drops.cpp src/core/building/{BuildingPlan,BuildingGeometry}.cpp -o /tmp/drops
#include "../src/core/ServiceDrops.h"
#include "../src/core/PlanetSurface.h"
#include "../src/core/building/UrbanRecipes.h"
#include <cassert>
#include <cstdio>
#include <fstream>
using namespace OASIS;
using namespace OASIS::Drops;
using namespace OASIS::Buildings;

int main(int argc,char** argv){
    FirstPlanetReception=true;
    PlanetSurface surface{};
    const auto contact=[&](double x,double z){return P{x,surface.ContactHeight({x,0,z}).value(),z};};
    const auto net=Streets(contact);
    const auto d=ReadDefinition("assets/buildings/oasis/urban-office.json");
    auto model=Build(d,Generate(d));
    auto office=Survey(d,model.at(1),contact(18,105)+Up*.025,1.57079632679);
    std::vector<Building> lots{office};
    const auto drop=Connect(office,net,lots,{});
    auto log=[](const Service& s){
        std::printf("mounted=%d connected=%d pole=(%.3f, %.3f) wall=(%.3f, %.3f) H=%.3f span=%.3f sag=%.3f %.3f %.3f\n",
            s.mounted,s.connected,s.pole.x,s.pole.z,s.wall.foot.x,s.wall.foot.z,s.height,
            Flat(s.lines[0].a-s.lines[0].b),s.lines[0].sag,s.lines[1].sag,s.lines[2].sag);
    };
    log(drop);
    assert(drop.connected&&drop.mounted);
    auto check=[](const Service& s){
        assert(s.connected);
        assert(s.height>6.&&s.height<8.);
        for(auto& line:s.lines){
            assert((line.At(0.)-line.a).Length()<.0001&&(line.At(1.)-line.b).Length()<.0001);
            assert(std::abs(line.At(.5).y-(line.a.y+line.b.y)*.5+line.sag)<1.e-7);
            for(int j=0;j<=1000;++j){
                const double t=j/1000.;
                assert(line.At(t).y-(s.pole.y*(1.-t)+s.wall.foot.y*t)>5.04);
            }
        }
        Geometry(s,[](P a,P b,double r,bool){assert((a-b).Length()>.001&&r>0);});
    };
    check(drop);
    const Crown obstruction{drop.lines[1].At(.74),.85};
    const auto reroute=Connect(office,net,lots,{&obstruction,1});
    log(reroute);
    check(reroute);
    for(auto& line:reroute.lines)assert(!Hits(line.a,line.b,obstruction,.05));
    const Crown full{office.Center(),75.};
    assert(!Connect(office,net,lots,{&full,1}).connected);
    assert(!Connect(office,net,lots,{},false).connected);
    const auto capped=Connect(office,{},lots,{});
    assert(capped.mounted&&!capped.connected);
    Geometry(capped,[&](P a,P b,double,bool){
        assert((a-capped.wall.foot).Length()<2.&&(b-capped.wall.foot).Length()<2.);
    });
    const auto restored=Connect(Survey(d,model.at(1),office.origin,1.57079632679),net,lots,{});
    assert(Flat(restored.pole-drop.pole)<.00001&&Flat(restored.wall.foot-drop.wall.foot)<.00001);
    assert(Variant(65536)!=Variant(65537));
    const auto middle=drop.lines[0].At(.82);
    lots.push_back({86,middle-P{1.,0.,1.},{1,0,0},{0,0,1},2,2,9,{}});
    auto moved=Connect(office,net,lots,{});
    check(moved);
    for(auto& line:moved.lines)assert(!Hits(line.a,line.b,lots.back(),.01));
    for(uint32_t i=1;i<=Urban::Count;++i){
        auto def=Urban::Define(i,65535+i);
        const auto sector=Urban::BuildRecipeSector(def,0);
        for(int j=0;j<4;++j){
            double yaw=j*1.57079632679;
            auto b=Survey(def,sector,{},yaw);
            assert(!b.mounts.empty());
            auto origin=contact(18+std::abs(b.u.x)*b.width*.5+std::abs(b.v.x)*b.depth*.5,105)-b.Center();
            b=Survey(def,sector,origin,yaw);
            auto s=Connect(b,net,{&b,1},{});
            check(s);
            if(i==1&&j==0){
                log(s);
                const Crown atPole{s.pole,1.};
                auto alt=Survey(def,sector,origin+P{0.,0.,10.},yaw);
                assert(Flat(Connect(alt,net,{},{}).pole-s.pole)<.01);
                auto next=Connect(alt,net,{&alt,1},{&atPole,1});
                check(next);
                assert(Flat(next.pole-s.pole)>40.);
                def.floors=100;def.height=310.;
                auto tall=Survey(def,Urban::BuildRecipeSector(def,0),origin,yaw);
                auto tower=Connect(tall,net,{&tall,1},{});
                check(tower);log(tower);
                assert(tower.height>s.height);
            }
        }
    }
    std::printf("catalogue=%zu orientations=4 OK\n",Urban::Count);
    if(argc>1){
        std::ofstream file(argv[1]);
        auto pt=[&](P a){file<<' '<<a.x<<' '<<a.z<<' '<<a.y;};
        file<<"pole";pt(drop.pole);
        file<<"\nwall";pt(drop.wall.foot);pt(drop.wall.out);file<<' '<<Variant(d.id);
        file<<"\nhead";pt(drop.wall.Point(-.166,drop.height,.073));
        Geometry(drop,[&](P a,P b,double r,bool metal){
            file<<"\nrod "<<r<<' '<<metal;pt(a);pt(b);
        });
        for(const auto& sector:model)for(const auto& part:sector.parts)if(part.facade){
            file<<"\nbox "<<(part.material==Material::Glass);
            for(auto p:{part.bounds.lo,part.bounds.hi})pt(office.origin+office.u*p.x+office.v*p.z+Up*p.y);
        }
    }
}
