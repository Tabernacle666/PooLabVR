// g++ -std=c++20 -O2 -Isrc/app -Isrc/core tools/test_kenogami_network.cpp -o network
#include "EarthSoilAdmission.h"
#include "EarthFlight.h"
#include <cstdio>
#include <stdexcept>
using namespace OASIS;
static void Check(bool ok,const char* msg){if(!ok)throw std::runtime_error(msg);}
int main(int argc,char** argv){
    if(argc!=2)return 2;
    ActiveEarthAtlas=std::make_unique<const EarthAtlas>(argv[1]);
    const auto& atlas=*ActiveEarthAtlas;
    const auto& map=atlas.Hydrography();
    PlanetSurface s{Planet{},5000.};
    KenoMode=KenoPass::Basin;
    const auto from=KenogamiSurvey::BasinAxis();
    EarthSoilAdmission a(atlas,s);
    const auto to=a.Basin().Downstream(map,from,2000.);
    printf("start %.8f %.8f, end %.8f %.8f (arc %d metre %.2f)\n",from.lat,from.lon,to.lat,to.lon,to.arc,to.station);
    Check(to.arc==183&&std::abs(to.station+HydroArcs[63].metres+HydroArcs[94].metres-2300.)<1.e-6,"route");
    const auto world=[&](Kenogami::Axis at){return s.body.center+EarthGeo::Direction(at.lat,at.lon)*Planet::Radius;};
    Check(!atlas.At(KenogamiSurvey::Player()).Water()&&!atlas.At(KenogamiSurvey::Quad()).Water(),"spawn");
    const auto start=a.RiverArrival(world(from));
    Check(start&&a.Flowing(),"bank");
    Check((s.body.Surface(start->parking)-s.body.Surface(s.body.center+KenogamiSurvey::Quad())).Length()<.05,"launch alignment");
    const auto origin=world(from);
    auto r=a.Acquire(*s.RadialContact(origin));
    const auto& c=*r->river;
    const auto phase=c.flow.Balance().seconds;
    struct Fill {Matter::SoilPatch* patch;Matter::SoilCellKey key;double h;};
    std::vector<Fill> fill;
    Matter::SoilHistory earth{};earth.dryEarthFraction=1.;
    const auto mid=r->patch.Key(c.center);
    for(int j=-49;j<=49;++j)for(int i=-49;i<=49;++i){
        const Matter::SoilCellKey k{mid.x+i,mid.y+j};
        const auto p=c.Coordinates({(k.x+.5)*.1,(k.y+.5)*.1});
        if(std::abs(p.s)>.48||std::abs(p.n)>4.4)continue;
        const auto at=r->patch.ResolveTool(k);
        if(!at.patch)continue;
        const double h=std::max(0.,1.1-c.flow.Bed(p));
        at.patch->Deposit(at.key,{h,earth});
        fill.push_back({at.patch,at.key,h});
    }
    // Leave before any local solver step.
    const auto sky=origin+s.body.Up(origin)*5000.;
    a.Update(sky);
    Check(!a.Flowing(),"sleep at subpixel scale");
    a.Tick(6.);
    Check(a.Basin().Scale(from)==0.&&a.Basin().Scale(to)==1.,"no instantaneous or missing closure");
    const auto end=a.DownstreamArrival(sky,2000.);
    Check(end&&a.Flowing(),"downstream admission");
    const auto state=a.Flowing()->river->state;
    EarthFlight flight(1.72);
    const auto ground=[&](WorldPoint p){return s.body.Altitude(*s.RadialContact(p));};
    flight.BeginRiverTrip(s.body,start->site+s.body.Up(start->site)*1.72,end->site,ground);
    while(flight.Landing()){
        const auto head=flight.Descend(s.body,1./72.);
        Check(s.body.Altitude(head)>ground(head),"trip collision");
        a.Landing(flight.Landing());
        a.Update(head);
    }
    Check(a.Flowing()&&a.Flowing()->river->state==state,"wrong destination");
    const auto& water=*state;
    double first=0.,before=0.,after=0.;
    for(int i=1;i<=72*72;++i){
        a.Tick(1./72.);
        const double t=6.+i/72.;
        if(i==72*13)before=water.At({0.,0.}).water;
        if(water.inflowScale<.99&&!first)first=t;
        if(i==72*72)after=water.At({0.,0.}).water;
    }
    printf("wave %.3f s, depth %.4f -> %.4f m, Q ratio %.5f, error %.3g m3\n",first,before,after,water.inflowScale,a.Basin().Error());
    Check(std::abs(first-2000./RiverBasin::WaveSpeed)<.15&&after<.5*before,"downstream response");
    Check(std::abs(water.Balance().Error())<1.e-8&&std::abs(a.Basin().Error())<1.e-8,"balance");
    Check(bool(a.RiverArrival(origin))&&a.Flowing()->river->flow.Balance().seconds==phase,"offscreen 2D work");
    for(auto f:fill)f.patch->Extract(f.key,f.h);
    a.Update(sky);
    a.Tick(23.);
    Check(a.Basin().Scale(to)>.99&&std::abs(a.Basin().Error())<1.e-8,"breach");
    RiverReach wall(1.,.05);
    wall.ReadBed(1,[](auto add){
        for(int i=0;i<RiverReach::Count;++i){
            const auto p=RiverReach::Center(i);
            if(std::abs(p.s)<.45)add(p,2.*RiverReach::Area);
        }
    });
    RiverBasin all;
    int count=0;
    for(int i=0;i<int(std::size(HydroArcs));++i){
        if(!HydroArcs[i].segments)continue;
        const auto mid=map.AtStation(i,HydroArcs[i].metres*.5);
        const auto projected=map.Reach(mid.lat,mid.lon);
        Check(projected.arc==i&&std::abs(projected.station-mid.station)<.01,"bank identity");
        all.ReadBed(mid,wall);
        ++count;
    }
    all.Advance(RiverReach::Dt);
    for(int i=0;i<int(std::size(HydroArcs));++i)if(HydroArcs[i].segments)
        Check(all.Scale(map.AtStation(i,HydroArcs[i].metres*.5))==0.,"inactive control");
    printf("%d simultaneous closures, error %.3g m3\n",count,all.Error());
    Check(count==123&&std::abs(all.Error())<1.e-8,"all channels");
    RiverBasin branch;
    const auto left=map.AtStation(304,500.),right=map.AtStation(337,10.);
    const auto below=branch.Downstream(map,left,2000.);
    branch.ReadBed(left,wall);
    branch.Advance(24.);
    printf("confluence %.3f upstream second arm %.3f, error %.3g m3\n",branch.Scale(below),branch.Scale(right),branch.Error());
    Check(below.arc>=0&&branch.Scale(below)>0.&&branch.Scale(below)<1.&&branch.Scale(right)==1.,"tributary");
    branch.Advance(600.);
    Check(std::abs(branch.Error())<1.e-7&&branch.Scale(below)>.99,"overflow");
}
