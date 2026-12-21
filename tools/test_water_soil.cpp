// g++ -std=c++20 -O2 tools/test_water_soil.cpp -o water && ./water
#include "../src/app/EarthSoilAdmission.h"
#include <cassert>
#include <chrono>
#include <iostream>
using namespace OASIS;
using namespace OASIS::Matter;
constexpr double dt=1./24.;
static SoilHistory Water(){SoilHistory h{};h.waterFraction=1.;return h;}

static void Pool(){
    SoilPatch patch(.1,300,0.);
    patch.ConfigureProceduralField([](auto,auto){return FieldMaterial::GrassSand;});
    patch.LimitTransportToHalo(0);
    // 4 x 5 x 0.60 m, with a one-cell retaining wall on dry lawn.
    for(int x=129;x<=170;++x)for(int y=49;y<=100;++y){
        const bool wall=x==129||x==170||y==49||y==100;
        if(wall)patch.Deposit({x,y},{.72,BedHistory(Bed::Forgiving)});
        else patch.Deposit({x,y},{.6,Water()});
    }
    patch.SettleWater(dt);
    assert(!patch.WaterMoving());
    patch.TakeSurfaceChanges();
    for(int i=0;i<240;++i)patch.SettleWater(dt);
    assert(!patch.PendingSurface()&&!patch.LastWaterWork());
    const SoilCellKey lawn{150,104};
    const auto dry=patch.Read(lawn);
    assert(dry.history.sandFraction==1.&&patch.RootSupports(dry));
    for(int x=146;x<154;++x)patch.Extract({x,100},.72);
    assert(patch.WaterMoving()); // A dry breach must wake the adjoining water.
    using Clock=std::chrono::steady_clock;
    size_t changed=0;
    double elapsed=0.;
    for(int i=0;i<1440;++i){
        const auto start=Clock::now();
        patch.SettleWater(dt);
        elapsed+=std::chrono::duration<double,std::milli>(Clock::now()-start).count();
        changed+=patch.TakeSurfaceChanges().size();
    }
    double out=0.;
    for(int x=0;x<300;++x)for(int y=101;y<300;++y)out+=10.*patch.WaterDepth({x,y});
    const auto wet=patch.Read(lawn);
    assert(wet.cover==SoilCover::Grass&&wet.rooted&&wet.coverM==dry.coverM);
    assert(wet.history.forgivingMudFraction==1.&&wet.history.sandFraction==0.);
    const auto bearing=[&](const SoilColumn& c){return patch.BearingMaterial(c,ReceptionMud).intactBearingPa;};
    assert(bearing(wet)<bearing(dry)&&patch.ContactRoot(wet).fractureJm2<patch.ContactRoot(dry).fractureJm2);
    assert(patch.Read({20,20}).history.sandFraction==1.);
    assert(out>500.&&std::abs(patch.WaterDeltaM3()-12.)<.00001);
    std::cout<<"12,000 L, escaped "<<out<<" L after 60 s, wet/dry bearing "<<bearing(wet)/bearing(dry)
             <<", changed cells "<<changed<<", water only "<<elapsed/1440.<<" ms/step\n";
}

static double Runoff(double slope,bool rut){
    SoilPatch p(.1,100,.2);
    p.LimitTransportToHalo(0);
    p.SetWaterGround([slope](Tangent2 q){return 41.-slope*q.y;});
    if(rut)for(int y=40;y<75;++y)for(int x=49;x<=51;++x)p.Extract({x,y},.055);
    for(int y=37;y<=40;++y)for(int x=46;x<=53;++x)p.Deposit({x,y},{.1,Water()});
    for(int i=0;i<288;++i)p.SettleWater(dt);
    double reach=0.;
    for(int y=41;y<100;++y)if(p.WaterDepth({50,y})>.0005)reach=.1*(y-40);
    assert(std::abs(p.WaterDeltaM3()-.032)<1.e-7);
    return reach;
}

int main(){
    Pool();
    const auto flat=Runoff(0.,false),rut=Runoff(0.,true),hill=Runoff(.035,true);
    std::cout<<"32 L reach, flat "<<flat<<" m, rut "<<rut<<" m, downhill "<<hill<<" m\n";
    assert(flat<rut&&rut<hill);
    using Leaf=EarthSoilAdmission::Leaf;
    for(unsigned bed=0;bed<=9;++bed){
        assert(Leaf::EncodeCover(bed,0.)==bed);
        float previous=0.f;
        for(double depth:{.005,.025,.20,1.,4.}){
            const auto c=Leaf::EncodeCover(bed,depth);
            assert(c>=10&&Leaf::BedKind(c)==bed&&Leaf::FilmM(c)>=previous);
            previous=Leaf::FilmM(c);
        }
    }
}
