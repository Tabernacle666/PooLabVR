#include "Workshop.h"
#include "ContactMesh.h"
#include "SoilShovel.h"
#include <cassert>
#include <cstdio>
#include <chrono>
using namespace OASIS;
using namespace OASIS::Interaction;
using Clock=std::chrono::steady_clock;
static double us(Clock::time_point t){return std::chrono::duration<double,std::micro>(Clock::now()-t).count();}
int main(int argc,char** argv){
    Workshop w;
    auto& b=w.bodies;
    auto& hand=w.hands[0];
    auto& cold=b[Cold];
    Input input{cold.pose,0,0,true};
    hand.Step(b,0,input,.014);assert(hand.focus==Cold);
    input.grip=.8;hand.Step(b,0,input,.014);assert(hand.travel>0.&&hand.travel<.2);
    for(int i=0;i<15;++i)hand.Step(b,0,input,.014);
    input.roll=.55;hand.Step(b,0,input,.014);
    input.grip=0.;hand.Step(b,0,input,.014);assert(hand.held<0&&cold.setting>.7);
    const auto setting=cold.setting;
    w.Water(1.,[](V,double){assert(false);});assert(w.sink.litres==setting*.23);
    hand.Step(b,0,{b[Pot].pose,0,0,false},.014);
    input={{b[Pot].pose.At(b[Pot].handles[1])},0.,0.,true};
    hand.Step(b,0,input,.014);assert(hand.focus==Pot&&hand.slot==1);
    input.grip=.87;
    for(int i=0;i<22;++i)hand.Step(b,0,input,.014);
    const auto before=hand.glove;
    input.palm.p.x+=.009;hand.Step(b,0,input,.014);
    assert((hand.glove-before).Length()<.003);
    assert((hand.glove-b[Pot].pose.At(b[Pot].handles[1])).Length()<1.e-7);
    hand.Release(b);
    for(int tool:{Spade,Kettle})assert(Contact(b[tool].edge,{2.},3.,true)==Result::Break);
    for(int tool:{Spade,Pliers,Knife})assert(Contact(b[tool].edge,{0,3.},3.1,true)==Result::Sever);
    assert(Contact(b[Kettle].edge,{0,3.},3.,true)==Result::None);
    for(int tool:{Spade,Shard,Knife})for(auto m:{Resistance{0,0,1.6,.46},Resistance{0,0,4.8,.35},Resistance{0,0,3.,.26}})
        assert(Contact(b[tool].edge,m,.2,false)==Result::Score);
    assert(Contact(b[Rock].edge,{0,0,3.,.26},.2,false)==Result::Score);
    w.BreakPane(0,{});assert(b[Shard].enabled);
    w.cables[0].Sever(w.cables[0].Split());b[Burner].setting=1.;assert(!w.Powered()&&!w.Heat());
    assert(w.cables[0].Twist(1.05));assert(w.Powered()&&!w.cables[1].joined);
    b[Pot].pose.p={-.48,.709,0};
    w.Water(10.,[](V,double){assert(false);});assert(w.vessels[Pot].litres>1.);
    b[Pot].pose.p=w.stove;b[Box].pose={w.stove+V{0,.35,0},{1,0,0},{0,-1,0},{0,0,-1}};
    cold.setting=0;
    for(int i=0;i<7200;++i){
        w.Water(1./72.,[](V,double){assert(false);});
        if(i<80)w.cables[1].Twist(.02);
    }
    assert(w.vessels[Pot].cooked>=1.&&w.cables[1].joined);
    Strokes strokes;int segments=0;
    auto save=[&](Trace){++segments;};
    ContactMesh mesh;
    for(int j=0;j<200;++j)for(int i=0;i<200;++i){
        V a{i*.01,j*.01,0},u{.01,0,0},v{0,.01,0};
        mesh.Add(a,a+u,a+v,4,{0,0,4.8,.35});mesh.Add(a+u,a+u+v,a+v,4,{0,0,4.8,.35});
    }
    mesh.Build();
    auto begin=Clock::now();
    for(int i=0;i<100000;++i){
        Hit hit{.6};const auto o=V{.15+.002*(i%500),.324,-.3};V d{0,0,1};
        mesh.Cast(o,d,w.broken,hit);assert(hit.surface==4&&hit.normal.z<0.);
        assert(Contact(b[i%2?Shard:Spade].edge,hit.material,.1,true)==Result::Score);
        strokes.Sample(hit.surface,o+d*hit.range,hit.normal,save);
    }
    strokes.Finish(save);
    printf("80k triangles, 100k contacts %.3f us/sample, %d segments\n",us(begin)/100000.,segments);
    assert(segments<6000);
    if(argc!=2)return 2;
    ActiveEarthAtlas=std::make_unique<const EarthAtlas>(argv[1]);
    KenoMode=KenoPass::Works;WorkshopEnabled=true;
    const auto& atlas=*ActiveEarthAtlas;PlanetSurface surface{Planet{},5000.};
    EarthSoilAdmission earth(atlas,surface);
    const auto player=KenogamiSurvey::Player();const auto spawn=surface.RadialContact(surface.body.center+player);
    assert(spawn&&!atlas.At(player).Water());
    auto region=earth.Acquire(*spawn);assert(region&&region->river);
    const auto at=surface.body.center+KenogamiSurvey::LotPoint(-.48,-.391);
    assert(earth.Floor(at)&&(*earth.Floor(at)-at).Length()<.04);
    assert(earth.ExposedAsphalt(at));
    double entered=0.,drained=0.;
    b[Hot].setting=b[Cold].setting=1.;w.sink.litres=20.;
    double elapsed=0.,peak=0.,emit=0.;unsigned count=0;
    for(int i=0;i<720;++i){
        auto t=Clock::now();
        w.Water(1./72.,[&](V,double v){entered+=v;assert(std::abs(earth.ExchangeWater(at,v*.001)*1000.-v)<1.e-10);});
        auto& r=*region;
        r.patch.SettleWater(1./72.,[&](auto k){return r.soil.Height({(k.x+.5)*.1,(k.y+.5)*.1});});
        const auto work=us(t);peak=std::max(work,peak);elapsed+=work;
        t=Clock::now();count=0;
        earth.WetCells([&](auto...){++count;});
        emit+=us(t);
    }
    for(auto& [k,h]:region->patch.Film())drained+=h*10.;
    printf("spill %.6f L, soil %.6f L, %u wet cells, avg %.1f peak %.1f us, vertices %.1f us\n",
        entered,drained,count,elapsed/720,peak,emit/720);
    assert(std::abs(entered-3.6)<1.e-7&&std::abs(drained-entered)<1.e-7&&count>1);
    auto removed=earth.ExchangeWater(at,-1.);
    assert(removed<0.&&removed>=-entered*.001);
}
