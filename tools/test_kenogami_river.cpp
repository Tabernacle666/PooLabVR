// g++ -O2 -std=c++20 -Isrc/app -Isrc/core tools/test_kenogami_river.cpp -o river
// Run with the prepared earth directory. No XR or graphics device required.
#include "EarthSoilAdmission.h"
#include "PlanetReception.h"
#include "VehicleFourTraxDynamics.h"
#include "SpxWater.h"
#include "../src/forest/ForestData.h"
#include <chrono>
#include <cstdio>
#include <stdexcept>

using namespace OASIS;
// Keep the open bounds usable in constant expressions under C++20.
static_assert(RiverReach::Inside({0.,0.}));
static_assert(RiverReach::Inside(RiverReach::Center(0)));
static_assert(RiverReach::Inside(RiverReach::Center(RiverReach::Count-1)));
static_assert(!RiverReach::Inside({-RiverReach::Half,0.}));
static_assert(!RiverReach::Inside({RiverReach::Half,0.}));
static_assert(!RiverReach::Inside({0.,-RiverReach::Bank}));
static_assert(!RiverReach::Inside({0.,RiverReach::Bank}));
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

static double InChannel(const RiverReach& w){
    double volume=0.;
    for(int i=0;i<RiverReach::Count;++i){
        const auto p=RiverReach::Center(i);
        if(std::abs(p.n)<w.radius)
            volume+=std::max(0.,w.Cells()[i].floor-w.Bed(p))*RiverReach::Area;
    }
    return volume;
}

static void PushBank(const EarthAtlas& atlas,const PlanetSurface& surface){
    using namespace VehicleLab;
    EarthSoilAdmission a(atlas,surface);
    const auto site=surface.body.center+(KenoMode==KenoPass::Basin?KenogamiSurvey::BasinCentre():KenogamiSurvey::Centre());
    const auto arrival=a.RiverArrival(site);
    Check(bool(arrival),"bank landing");
    auto r=a.Acquire(arrival->parking);
    Check(r&&r->river&&r.get()==a.Flowing(),"pilot parking chart");
    const auto& c=*r->river;
    const auto uv=r->Local(surface.body.center+KenogamiSurvey::Quad());
    Check((surface.body.Surface(arrival->parking)-surface.body.Surface(surface.body.center+KenogamiSurvey::Quad())).Length()<.04,
          "arrival vs launcher");
    const auto right=KenogamiSurvey::BankRight(KenogamiSurvey::Quad(),KenogamiSurvey::Across());
    Check(EarthGeo::Dot(arrival->right,right)>.9999,"wrong heading");
    const auto measure=[&]{
        double m=0.;
        for(const auto& [k,col]:r->patch.Edits()){
            const auto p=r->river->Coordinates({(k.x+.5)*.1,(k.y+.5)*.1});
            if(p.n<-1.4)m+=std::max(0.,r->patch.SurfaceRelief(k))*.01;
        }
        return m;
    };
    const double initial=measure();
    Check(initial>1.&&InChannel(c.flow)<1.e-8,"missing initial material");
    FourTraxDynamics d;
    r->drive.setup=FourTraxSoilSetup();d.soilDrive=&r->drive;
    d.x=uv.x;d.z=uv.y;
    const auto heading=KenogamiSurvey::Across();
    d.yaw=std::atan2(EarthGeo::Dot(heading,r->east),EarthGeo::Dot(heading,r->north));
    d.SetEngine(true);d.SetBlade(true);d.bladeUp=false;
    for(int i=0;i<720;++i){
        d.Step({0.,i<160?0.:.95,0.,0.,i<160?AtcGear::Neutral:AtcGear::First},0.,64.,0.,64.);
        a.Tick(FourTraxDynamics::Tick);
        if(c.Coordinates({d.x,d.z}).n> -1.65)break;
    }
    const double end=measure(),fill=InChannel(c.flow);
    double drySoil=0.;
    for(const auto& [k,col]:r->patch.Edits()){
        const auto p=c.Coordinates({(k.x+.5)*.1,(k.y+.5)*.1});
        if(std::abs(p.n)<c.flow.radius)drySoil+=.01*col.looseM*col.looseHistory.dryEarthFraction;
    }
    std::printf("dry loose earth in bed %.4f m3\n",drySoil);
    std::printf("physical blade stock %.3f -> %.3f m3, channel gain %.4f m3\n",initial,end,fill);
    Check(!d.bladeUp&&d.bladeAngle==0.&&end<initial-.03&&fill>.02&&drySoil>.01,"no physical push into channel");
    const auto state=c.state;
    a.Update(site+surface.body.Up(site)*5000.);
    // Release flushes the latest blade sweep, even between hydraulic steps.
    const auto committed=InChannel(*state);
    Check(committed>.02,"lost final blade sweep");
    Check(!a.Flowing(),"airborne simulation");
    a.Update(arrival->site+surface.body.Up(arrival->site)*1.72);
    Check(r->river&&std::abs(measure()-end)<1.e-6&&std::abs(InChannel(r->river->flow)-committed)<1.e-6,
          "duplicate stock or lost dam");
    if(KenoMode==KenoPass::Basin){
        const auto check=a.Basin().Downstream(atlas.Hydrography(),KenogamiSurvey::BasinAxis(),2000.);
        r.reset();
        a.Update(site+surface.body.Up(site)*5000.);
        for(int i=0;i<1500;++i)a.Tick(1./72.);
        const double ratio=a.Basin().Scale(check);
        std::printf("single FourTrax push, downstream flow %.6f of baseline\n",ratio);
        Check(ratio<1.&&ratio>=0.,"blade did not restrict downstream flow");
    }
}

static void PlanetRivers(const EarthAtlas& atlas,const PlanetSurface& surface){
    const auto world=[&](double lat,double lon){
        return surface.body.center+EarthGeo::Direction(lat,lon)*Planet::Radius;
    };
    const EarthGeo::Coord amazon{-3.098958333333,-59.88854166667};
    const auto at=world(amazon.lat,amazon.lon);
    EarthSoilAdmission a(atlas,surface);
    Check(!a.RiverArrival(world(0.,-140.))&&!a.RiverArrival(world(24.,15.)),"ocean or desert became river");
    Check(!a.RiverArrival(surface.body.center+KenogamiLaunch::Berth()),"lake became river");
    const auto arrival=a.RiverArrival(at);
    Check(arrival.has_value()&&a.Flowing(),"global mask not active");
    const auto& w=a.Flowing()->river->flow;
    const auto bank=a.Acquire(arrival->parking);
    Check(bank&&bank->river&&bank->patch.WaterDepth(bank->patch.Key(bank->Local(arrival->parking)))==0.,"submerged parking");
    a.Tick(.25);
    const double parked=w.Balance().seconds;
    Check(a.RiverArrival(surface.body.center+KenogamiSurvey::Centre()).has_value(),"second landing");
    a.Tick(.5);
    Check(w.Balance().seconds==parked&&a.Flowing()->river->flow.Balance().seconds>.49,"two simultaneous solvers");
    Check(a.RiverArrival(at).has_value(),"remote landing");
    Check(&a.Flowing()->river->flow==&w,"lost remote state");

    // Find an unplanned landing where a projectile must cross a cube-page
    // boundary to hit the centre. Exercise both unmodified Scoria modes.
    for(int step=-45;step<=45;++step){
        EarthSoilAdmission b(atlas,surface);
        const auto origin=at+EarthGeo::LongitudeEast(amazon.lon)*step;
        if(!b.RiverArrival(origin))continue;
        auto* r=b.Flowing();
        const auto& c=*r->river;
        const auto muzzle=r->Position(c.Local({-3.,0.}),c.datum+1.6);
        auto shooter=b.Acquire(muzzle);
        if(!shooter||shooter.get()==r)continue;
        const auto dest=r->Position(c.Local({0.,0.}),c.datum+.36);
        const auto ray=dest-muzzle;
        auto& flow=c.flow;
        b.Tick(.125);
        for(bool snow:{false,true}){
            const double before=InChannel(flow);
            Check(b.Project(muzzle,ray*(1./ray.Length()),snow),"no Scoria supply");
            const auto& parcels=shooter->mobility.Parcels();
            Check(parcels.size()==4&&InChannel(flow)==before,"instantaneous stamp");
            for(const auto& p:parcels)Check(p.volumeM3==.008&&(snow?p.history.snowFraction:p.history.forgivingMudFraction)==1.,"wrong ammo");
            for(int i=0;i<72;++i)b.Tick(1./72.);
            const double gain=InChannel(flow)-before;
            std::printf("global seam shot snow=%d gain=%.5f m3\n",int(snow),gain);
            Check(parcels.empty()&&gain>.03&&gain<.034,"lost projectile at page boundary");
        }
        // Isolate one swept slab just before a cut. The first receiving
        // column across the cut must gain the actual dry parcel.
        for(double along=-3.;along<=0.;along+=.025){
            const auto key=shooter->patch.Key(shooter->river->Local({along,0.}));
            if(!shooter->patch.InMatterDomain(key))continue;
            const Matter::Tangent2 p{(key.x+.5)*.1,(key.y+.5)*.1};
            for(const auto delta:{Matter::SoilCellKey{1,0},{0,1},{-1,0},{0,-1}}){
                const auto to=shooter->patch.ResolveTool({key.x+delta.x,key.y+delta.y});
                if(to.patch!=&r->patch)continue;
                const auto earth=[&]{
                    const auto col=to.patch->Read(to.key);
                    return col.looseM*col.looseHistory.dryEarthFraction*.01;
                };
                const double before=earth();
                Matter::SoilHistory dry{};dry.dryEarthFraction=1.;
                shooter->patch.Deposit(key,{.24,dry});
                VehicleLab::AtcSoilMotion sweep{p.x-.02*delta.x,p.y-.02*delta.y,
                    std::atan2(double(delta.x),double(delta.y)),1.};
                shooter->drive.PlowSweep(sweep,0.,shooter->Ground(p),.8,.04);
                std::printf("seam blade %.6f m3 transferred\n",earth()-before);
                Check(earth()-before>.001,"seam stopped the blade");
                return;
            }
        }
        Check(false,"no two adjacent owners");
    }
    Check(false,"no seam fixture found");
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
    Check(!baseline.Flowing(),"default world");
    KenoMode=KenoPass::River;
    EarthSoilAdmission a(atlas,s);
    ActivePlanetSoil=&a; // Registered by SurfaceSupply in game.
    a.Update(p);
    auto* r=a.Active();
    Check(r&&a.Flowing()==r,"pilot not activated");
    auto& c=*r->river;
    auto& w=c.flow;
    const auto bed=r->patch.Key(c.Local({3.,0.}));
    Check(w.grade>.07&&w.radius==1.&&r->patch.WaterDepth(bed)>.14,"natural stream");
    const auto changes=a.SnapshotChanges();
    Check(!changes.empty()&&a.SnapshotChanges().empty(),"one-time bed publication");
    const auto l=r->Local(p);
    std::printf("pilot grade=%.4f Q=%.4f m3/s spawn_ground_delta=%.3f m leaves=%zu\n",
        w.grade,w.Discharge(),r->Ground(l)-r->NativeGround(l),changes.size());
    // Known geometry isolates conservation, exposure and bypass from the
    // rider's steering. Player tools use the real physics path tested below.
    std::vector<std::pair<Matter::SoilCellKey,double>> wall;
    const auto build=[&]{
        Matter::SoilHistory earth{};earth.dryEarthFraction=1.;
        const auto origin=r->patch.Key(c.center);
        for(int j=-37;j<=37;++j)for(int i=-37;i<=37;++i){
            const Matter::SoilCellKey k{origin.x+i,origin.y+j};
            const auto pos=c.Coordinates({(k.x+.5)*.1,(k.y+.5)*.1});
            if(std::abs(pos.s)>.48||pos.n>1.7||pos.n< -3.55)continue;
            const double h=1.-w.Bed(pos);
            r->patch.Deposit(k,{h,earth});wall.emplace_back(k,h);
        }
    };
    double wet=0.,dry=0.,returning=0.,side=0.,maxUp=0.;
    size_t leaves=0;
    const auto t=std::chrono::steady_clock::now();
    for(int i=0;i<72*72;++i){
        if(i==72*5)build();
        if(i==72*60)for(auto [k,h]:wall)r->patch.Extract(k,h);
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
    PushBank(atlas,s); // default basin launch
    KenoMode=KenoPass::River; // exercise the original Moise launch
    PushBank(atlas,s);
    PlanetRivers(atlas,s);
}
