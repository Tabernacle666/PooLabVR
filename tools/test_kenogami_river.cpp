// g++ -O2 -std=c++20 -Isrc/app -Isrc/core tools/test_kenogami_river.cpp -o river
// Run with the prepared earth directory. No XR or graphics device required.
#include "EarthSoilAdmission.h"
#include "PlanetReception.h"
#include "SpxWater.h"
#include "../src/forest/ForestData.h"
#include <chrono>
#include <cstdio>
#include <stdexcept>

using namespace OASIS;
static void Check(bool b,const char* msg){if(!b)throw std::runtime_error(msg);}

static void Clocks(){
    float rate=0.f;
    for(const double s:{172800.,86400.,3600.,600.,240.}){
        const auto next=RiverReach::DryDial(rate,1);
        Check(std::abs(RiverReach::DrySeconds/next-s)<.01&&RiverReach::DryDial(next,-1)==rate,"long drying dial");
        rate=next;
    }
    Check(RiverReach::DryDial(rate,19)==1.f&&RiverReach::DryDial(4.f,1)==4.f,"ordinary drying dial");
    EnvironmentClocks clock;
    clock.Advance(10.,2.,.5,0.);
    Check(clock.fauna==20.&&clock.flora==5.&&clock.season==0.,"separate rates");
    clock.Advance(0.,4.,4.,4.);
    clock.Advance(450.,0.,0.,4.);
    Check(clock.fauna==20.&&clock.flora==5.&&clock.Dormancy()>.999,"pause and winter phase");
    clock.Advance(1800.,0.,0.,1.);
    Check(clock.season==0.&&clock.Dormancy()==0.,"season wrap");

    RiverReach live(1.,.074),frozen=live,fast=live;
    const auto wall=[](auto add){
        for(int i=0;i<RiverReach::Count;++i){
            const auto p=RiverReach::Center(i);
            if(std::abs(p.s)<.4)add(p,2.*RiverReach::Area);
        }
    };
    for(auto* r:{&live,&frozen,&fast})r->ReadBed(1,wall);
    constexpr RiverReach::Point probe{3.,0.};
    bool half=false;
    for(int i=0;i<34*24;++i){
        live.Advance(RiverReach::Dt);frozen.Advance(RiverReach::Dt,0.);fast.Advance(RiverReach::Dt,2.);
        const double m=live.At(probe).moisture;
        if(m>.47&&m<.49){
            half=true;
            Check(fast.At(probe).moisture==0.&&frozen.At(probe).moisture==1.,"drying factors");
        }
    }
    Check(half&&live.At(probe).moisture==0.&&frozen.At(probe).moisture==1.,"impermeable wall");
    for(int i=0;i<RiverReach::Count;++i)
        Check(live.Cells()[i].water==frozen.Cells()[i].water&&live.Cells()[i].water==fast.Cells()[i].water,"rate changed flow");
    frozen.Advance(3.,2.);
    Check(std::abs(frozen.At(probe).moisture-.5)<1.e-8,"rate change reset humidity");
}

static void Transit(){
    // Changing the outflow of the local solver must not instantaneously
    // change the far lake, even when no water at all crosses the dam.
    RiverLink open(1200.,340000.,.42,174.,383.,.62,.14),blocked=open;
    for(int i=0;i<800*24;++i){
        open.Receive(.14*RiverReach::Dt,RiverReach::Dt);
        blocked.Receive(0.,RiverReach::Dt);
        if(i==24*5)Check(open.SinkDelta()==blocked.SinkDelta(),"instantaneous lake transfer");
    }
    Check(open.SinkDelta()>blocked.SinkDelta()&&std::abs(blocked.StorageChange())<1.e-8,"missing downstream signal");
}

int main(int argc,char** argv){
    if(argc!=2)return 2;
    Clocks();
    Transit();
    ActiveEarthAtlas=std::make_unique<const EarthAtlas>(argv[1]);
    const auto& atlas=*ActiveEarthAtlas;
    const PlanetSurface s{Planet{},5000.};
    const auto crop=atlas.At(EarthGeo::Coord{48.384164,-71.796959});
    Check(crop.land==EarthCover::Canola&&KenogamiSurvey::InTriangle({48.384164,-71.796959}),"canola parcel");
    Check(!KenogamiSurvey::Wooded(crop)&&!KenogamiSurvey::InTriangle({45.51,-73.65}),"population exclusions");
    const float height=KenogamiSurvey::CropHeight(crop.land);
    const auto packed=Forest::GrassAttribute(height,true,unsigned(crop.land));
    Check((packed&31u)==3u&&std::abs(Forest::GrassHeight(packed)-1.35f)<.00001f,"grass attributes");
    PlanetComposition=ReceptionComposition::Fields;
    Check(ReceptionHasSurface()&&ReceptionHasGrass()&&!ReceptionHasTrees(),"crops only");
    PlanetComposition=ReceptionComposition::Woods;
    Check(ReceptionHasSurface()&&ReceptionHasGrass()&&ReceptionHasTrees(),"woods and crops");
    PlanetComposition=ReceptionComposition::Ground;
    auto p=s.body.center+KenogamiSurvey::Player();
    p=s.RadialContact(p).value()+s.body.Up(p)*1.72;
    Check(!atlas.At(KenogamiSurvey::Player()).Water()&&!atlas.At(KenogamiSurvey::Quad()).Water(),"parking");
    EarthSoilAdmission baseline(atlas,s);
    baseline.Update(p);
    Check(!baseline.Flowing()&&!baseline.RiverTool(p),"default world");
    KenoMode=KenoPass::River;
    EarthSoilAdmission a(atlas,s);
    ActivePlanetSoil=&a; // Registered by SurfaceSupply in game.
    a.Update(p);
    auto* r=a.Active();
    Check(r&&a.Flowing()==r&&a.RiverTool(p),"pilot not activated");
    auto& c=*r->river;
    auto& w=c.flow;
    const auto bed=r->patch.Key(c.Local({3.,0.}));
    Check(w.grade>.07&&w.radius==1.&&r->patch.WaterDepth(bed)>.14,"natural stream");
    const auto changes=a.SnapshotChanges();
    Check(!changes.empty()&&a.SnapshotChanges().empty(),"one-time bed publication");
    const auto l=r->Local(p);
    std::printf("pilot grade=%.4f Q=%.4f m3/s spawn_ground_delta=%.3f m leaves=%zu\n",
        w.grade,w.Discharge(),r->Ground(l)-r->NativeGround(l),changes.size());
    const auto emit=[&](double n,bool suction){
        const auto d=r->Position(c.Local({0.,n}),c.datum)-p;
        Check(a.Project(p,d*(1./d.Length()),suction),"projector missed the stream");
    };
    double wet=0.,dry=0.,returning=0.,side=0.,maxUp=0.;
    int shots=0;
    size_t leaves=0;
    const auto t=std::chrono::steady_clock::now();
    for(int i=0;i<72*72;++i){
        if(shots<35&&i>=72*5+shots*15){
            emit(1.-std::abs(10-shots%20)*.2,false);
            ++shots;
        }
        if(i>=72*60&&i<72*66&&(i-72*60)%15==0)emit(0.,true);
        a.Tick(1./72.);
        leaves+=a.SnapshotChanges().size();
        if(i%3!=2)continue;
        const auto b=w.Balance();
        const auto& down=w.At({3.,0.});
        const auto& crest=w.At({0.,0.});
        const auto history=r->patch.Read(bed).history;
        Check(std::abs(b.Error())<1.e-8,"volume balance");
        Check(w.Link()&&std::abs(w.Link()->StorageChange()+b.storage-b.initial)<1.e-8,"lake and reach balance");
        const auto spx=VehicleLab::SpxColumn(s,r->Position(c.Local({3.04,.04}),c.datum));
        Check(std::abs(spx.depth-down.water)<1.e-7,"hull and river disagree");
        if(i<60*72){
            maxUp=std::max(maxUp,w.At({-1.,0.}).water);
            for(int j=0;j<RiverReach::Width;++j){
                const int k=j*RiverReach::Length+RiverReach::Length/2;
                if(std::abs(RiverReach::Center(k).n)>w.radius+.5)side=std::max(side,w.Cells()[k].water);
            }
            if(!wet&&down.water<.004&&history.forgivingMudFraction>.95)wet=b.seconds;
            if(wet&&!dry&&history.dryEarthFraction>.999&&down.water<.004)dry=b.seconds;
            if(dry&&!returning&&down.water>.01&&history.forgivingMudFraction>.99){
                Check(crest.water<.001&&crest.floor>.7&&side>.01,"overtopped instead of bypass");
                returning=b.seconds;
            }
        }
        if((i+1)%(72*6)==0)std::printf("t=%.0f crest=%.3f head=%.3f downstream=%.4f wet=%.2f side=%.3f\n",
            b.seconds,crest.floor,w.At({-1.,0.}).water,down.water,history.forgivingMudFraction,side);
    }
    const double ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-t).count();
    std::printf("exposed=%.2f dry=%.2f bypass=%.2f maxUp=%.3f err=%.3g m3 leaves=%zu CPU=%.3f ms/frame\n",
        wet,dry,returning,maxUp,w.Balance().Error(),leaves,ms/(72*72));
    Check(wet>0.&&dry>wet+11.&&returning>dry&&maxUp>.48,"exposure, drying or bypass");
    Check(w.At({0.,0.}).water>.15&&w.At({0.,0.}).floor<.2,"breach still obstructed");
    Check(w.Link()->SourceDelta()<0.&&w.Link()->SinkDelta()>0.,"lake transfer");
    std::printf("feeder delta %.3f mm, receiving lake %.5f mm\n",1000.*w.Link()->SourceDelta(),1000.*w.Link()->SinkDelta());
    a.Update(p+s.body.Up(p)*5000.);
    Check(!a.Flowing(),"distant simulation");
    a.Update(p);
    Check(a.Flowing()==r&&w.At({0.,0.}).floor<.2,"lost edits on return");
    KenoMode=KenoPass::Basin;
    const auto other=EarthGeo::Direction(48.33362548,-71.73739623)*Planet::Radius;
    const auto start=s.RadialContact(s.body.center+other).value();
    a.Update(start+s.body.Up(start)*1.72);
    Check(a.Flowing()&&a.Flowing()!=r&&!a.Flowing()->river->flow.Link(),"second mapped reach");
    a.Update(p);
    Check(a.Flowing()==r,"pilot was not restored");
    ActivePlanetSoil=nullptr;
}
