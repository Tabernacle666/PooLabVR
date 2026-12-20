#include "MunicipalDynamics.h"
#include <cstdio>
#include <set>
#include <stdexcept>
using namespace OASIS;
using namespace OASIS::VehicleLab;
static void Check(bool ok,const char* msg){if(!ok)throw std::runtime_error(msg);}
int main(int argc,char** argv){
    if(argc!=2)return 2;
    ActiveEarthAtlas=std::make_unique<const EarthAtlas>(argv[1]);
    const auto& atlas=*ActiveEarthAtlas;
    KenoMode=KenoPass::Works;
    const auto& w=KenogamiSurvey::Works();
    PlanetSurface s{Planet{},5000.};
    EarthSoilAdmission a(atlas,s);
    printf("reach %.2f, grade %.3f, datum %.3f\n",w.half*2,w.grade,w.datum);
    Check(!atlas.At(KenogamiSurvey::Player()).Water()&&!atlas.At(KenogamiSurvey::Quad()).Water(),"spawn");
    const auto at=[&](double x,double n){return s.body.center+w.At(x,n);};
    a.Admit(*s.RadialContact(at(-3,-26)));
    auto r=a.Acquire(*s.RadialContact(at(-3,-26)));
    Check(r&&r->river&&r->river->flow.Works(),"no works");
    auto flow=r->river->state;
    printf("regions %zu\n",a.ResidentRegions());
    double sand=0,peak=0;
    for(int i=-180;i<-60;i++)for(int j=-280;j<-80;j++){
        auto q=at(.1*i,.1*j);
        auto h=a.Floor(q);
        Check(h.has_value(),"no lot");
        double rel=s.body.Altitude(*h)-w.datum-1.45;
        peak=std::max(peak,rel);
        sand+=.01*rel;
    }
    printf("stock %.3f m3 peak %.3f\n",sand,peak);
    Check(sand>190&&sand<205&&peak>2.9,"stock");
    for(double n=-40;n<=-10;n+=1.)for(double x=-5;x<=20;x+=1.){
        auto f=a.Floor(at(x,n));
        Check(f&&std::abs(s.body.Altitude(*f)-w.datum-1.45)<.025,"parking");
    }
    for(int side:{-1,1})Check(atlas.At(w.At(side*(w.half+8.),0.)).Water(),"lake");
    const auto eye=KenogamiSurvey::Quad()-w.Forward()*.592;
    const auto target=w.At(w.half+40.,10.);
    auto sample=atlas.At(target);
    Check(sample.Water(),"downstream view");
    double gap=100.;
    for(int j=1;j<99;++j){
        const auto t=j*.01;
        const auto q=s.body.center+eye*(1.-t)+target*t;
        auto f=a.Floor(q);
        if(!f)f=s.RadialContact(q);
        Check(bool(f),"sight");
        gap=std::min(gap,std::lerp(w.datum+1.45+2.27,double(sample.height),t)-s.body.Altitude(*f));
    }
    std::set<std::tuple<GpuTileKey,EarthSoilAdmission::Key,int64_t,int64_t>> groups;
    for(const auto& l:a.SnapshotChanges())
        groups.emplace(GpuTileKey::At(l->Mid()-s.Origin(),PlanetSurface::Page),l->region,l->key.x/2,l->key.y/2);
    printf("view clearance %.2f m, opening groups %zu\n",gap,groups.size());
    Check(gap>0.&&!groups.empty(),"view and opening");
    MunicipalDynamics d;
    const auto locate=[&](WorldPoint origin,WorldPoint heading,bool reset){
        r=a.Acquire(origin);
        Check(r&&r->river&&r->river->state==flow,"lost working site");
        d.Locate(*r,origin,heading,at(-3,-26),w.Forward(),reset);
    };
    auto run=[&](MunicipalCommand c,int ticks){
        for(int i=0;i<ticks;++i){
            d.Step(*r,c,1./120.,&a);
            if(!r->Owns({d.x,d.z}))locate(r->Position({d.x,d.z},d.height),r->east*sin(d.yaw)+r->north*cos(d.yaw),false);
            if(i%4==3)a.Tick(1./30.);
        }
        auto p=r->river->Coordinates({d.x,d.z});
        printf("machine %.2f %.2f v%.2f payload %.3f sand%.2f\n",p.s,p.n,d.speed,d.front.volume,d.front.mix.sandFraction);
    };
    locate(at(-3,-26),w.Forward(),true);
    run({.reverse=1},180);Check(d.speed< -1,"reverse");
    run({.forward=1},240);Check(d.speed>1,"forward");
    run({},240);Check(d.speed==0,"hold");
    locate(at(-12,-34),w.across,true);
    run({.forward=.55},305);run({},150);
    Check(d.front.volume>.20&&d.front.mix.sandFraction>.9,"scoop");
    run({.reverse=1},180);run({.ry=-1},108);
    // Isolate the discharge test from driving and steering.
    const auto bedVolume=[&](){
        double v=0.;
        for(int i=0;i<RiverReach::Count;++i)
            v+=(flow->Cells()[i].floor-flow->Bed(flow->MetricCenter(i)))*flow->area;
        return v;
    };
    const double before=bedVolume(),load=d.front.volume;
    locate(at(0.,-3.),w.across,true);
    run({.rx=1},230);run({},120);
    Check(d.front.volume<.001,"dump");
    const double deposited=bedVolume()-before;
    printf("bed gain %.3f m3, load %.3f m3\n",deposited,load);
    Check(deposited>.20&&deposited<load+.05,"bed");
    // A full barrier is a separate fixture deposited on actual soil columns.
    Matter::SoilHistory mix{};mix.sandFraction=1.;
    for(int i=-14;i<14;++i)for(int j=-60;j<60;++j){
        auto k=r->patch.Key(r->river->Local({(i+.5)*.1,(j+.5)*.1}));
        auto dst=r->patch.ResolveTool(k);
        Check(dst.patch!=nullptr,"dam owner");
        dst.patch->Deposit(dst.key,{1.5,mix});
    }
    a.Tick(.05);
    flow->Advance(12.);
    const double up=flow->At({-5.,0.}).water,down=flow->At({5.,0.}).water;
    printf("dam upstream %.3f m downstream %.3f m\n",up,down);
    Check(up>.44&&down<.25,"dam");
    Check(std::abs(flow->Balance().Error())<1.e-6,"water balance");
    const auto peakPoint=at(-12.,-18.);
    const double original=s.body.Altitude(*a.Floor(peakPoint));
    a.Admit(at(0.,0.)+s.body.Up(at(0.,0.))*5000.);
    Check(!a.Flowing(),"release");
    locate(at(-3.,-26.),w.Forward(),true);
    Check(std::abs(s.body.Altitude(*a.Floor(peakPoint))-original)<.001,"stock on return");
}
