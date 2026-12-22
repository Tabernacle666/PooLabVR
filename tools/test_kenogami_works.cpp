#include "MunicipalDynamics.h"
#include "MunicipalControls.h"
#include "RiverSheet.h"
#include <cstdio>
#include <set>
#include <stdexcept>
using namespace OASIS;
using namespace OASIS::VehicleLab;
static void Check(bool ok,const char* msg){if(!ok)throw std::runtime_error(msg);}
int main(int argc,char** argv){
    if(argc!=2)return 2;
    MunicipalControls wheel;
    MunicipalControls::Hand l{-.2,0,0,.35,true},h{.2,0,0,.35,true};
    auto steer=[&](double stick=0.){wheel.Update(l,h,stick,stick,.1);};
    steer();l.x+=.14;h.x+=.14;l.y=h.y=.15;steer(1.);
    Check(wheel.steering==0.&&wheel.yaw>1.&&wheel.pitch<0.,"free look");
    h.y-=.01;steer();Check(wheel.steering==0.,"dead band");
    h.y-=.16;steer();double turn=wheel.steering;
    Check(turn>.4&&turn<.8,"clockwise");
    l.grip=0.;h.y=l.y;steer();l.grip=.4;steer();
    Check(wheel.steering==turn,"one hand hold and regrip");
    h.y+=.42;steer();Check(wheel.steering<0.,"counterclockwise");
    l.valid=h.valid=false;steer();Check(!wheel.paired&&wheel.steering==0.,"lost tracking");
    ActiveEarthAtlas=std::make_unique<const EarthAtlas>(argv[1]);
    const auto& atlas=*ActiveEarthAtlas;
    KenoMode=KenoPass::Works;
    const auto& w=KenogamiSurvey::Works();
    PlanetSurface s{Planet{},5000.};
    EarthSoilAdmission a(atlas,s);
    printf("reach %.2f, grade %.3f, datum %.3f\n",w.half*2,w.grade,w.datum);
    Check(!atlas.At(KenogamiSurvey::Player()).Water()&&!atlas.At(KenogamiSurvey::Quad()).Water(),"spawn");
    const auto at=[&](double x,double n){return s.body.center+w.At(x,n);};
    const auto spawn=s.body.center+KenogamiSurvey::Quad();
    const auto quad=w.FourTrax();
    Check(std::abs(quad.Length()-Planet::Radius)<.001&&!atlas.At(quad).Water(),"quad parking");
    Check((quad-KenogamiSurvey::Quad()).Length()>12.,"distinct parking");
    a.Admit(*s.RadialContact(spawn));
    auto r=a.Acquire(*s.RadialContact(spawn));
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
    for(int i=0;i<=100;++i){
        const auto q=atlas.Hydrography().AtStation(122,HydroArcs[122].metres*.01*i);
        auto v=EarthGeo::Direction(q.lat,q.lon)*Planet::Radius-w.center;
        Check(std::abs(flow->Centre(EarthGeo::Dot(v,w.along))-EarthGeo::Dot(v,w.across))<.2,"thalweg");
    }
    const auto mesh=[&](bool blocked){
        int ends[2]{};
        RiverSheet::Build(*flow,[&](auto b,auto c,auto e){
            Check((c.n-b.n)*(e.s-b.s)>(e.n-b.n)*(c.s-b.s),"winding");
            for(auto v:{b,c,e})if(std::abs(v.s)>w.half+1.){
                ++ends[v.s>0.];
                Check(std::abs(w.datum+v.h-w.Level(v.s))<.001,"lake stage");
            }
            if(blocked)Check(std::abs((b.s+c.s+e.s)/3.)>1.||std::abs((b.n+c.n+e.n)/3.)>2.,"dry dam covered");
        });
        Check(ends[0]&&ends[1],"wet mouths");
    };
    mesh(false);
    double gap=100.;
    for(int side:{-1,1}){
        const double end=side*(w.half+2.);
        auto lake=s.RadialContact(at(end,0.));
        Check(lake&&std::abs(s.body.Altitude(*lake)-w.Level(end))<.025,"native mouth");
        const auto target=w.At(side*(w.half+40.),side>0?10.:0.);
        auto sample=atlas.At(target);
        Check(sample.Water(),"lake view");
        double clearance=100.;
        for(int j=1;j<99;++j){
            const auto t=j*.01;
            const auto q=s.body.center+eye*(1.-t)+target*t;
            auto f=a.Floor(q);
            if(!f)f=s.RadialContact(q);
            Check(bool(f),"sight");
            clearance=std::min(clearance,std::lerp(w.datum+1.45+2.27,double(sample.height),t)-s.body.Altitude(*f));
        }
        printf("side %d sight %.3f\n",side,clearance);
        gap=std::min(gap,clearance);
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
        d.Locate(*r,origin,heading,spawn,w.Forward(),reset);
    };
    auto run=[&](MunicipalCommand c,int ticks){
        for(int i=0;i<ticks;++i){
            d.Step(*r,c,1./120.,&a);
            if(!r->Owns({d.x,d.z}))locate(r->Position({d.x,d.z},d.height),r->east*sin(d.yaw)+r->north*cos(d.yaw),false);
            if(i%4==3)a.Tick(1./30.);
        }
        auto p=r->river->Coordinates({d.x,d.z});
        printf("machine %.2f %.2f v%.2f yaw%.2f payload %.3f sand%.2f\n",p.s,p.n,d.speed,d.yaw,d.front.volume,d.front.mix.sandFraction);
    };
    Check(d.lock[1]&&!d.lock[0]&&!d.lock[2],"open axles, locked centre");
    Check(d.Differential(11.,30.,false)==22.&&d.Differential(11.,30.,true)==41.,"traction split");
    locate(spawn,w.Forward(),true);
    d.Buttons({.coupler=true});Check(d.blade&&d.lock[1],"X at parking");
    d.Buttons({.ly=1.,.coupler=true});Check(!d.blade,"previous up+X");
    locate(spawn+w.Right()*8.,w.Forward(),true);
    d.lift=10.;d.front.volume=.65;d.front.mass=1000.;
    d.Buttons({.coupler=true});
    Check(d.blade&&d.front.volume==.65,"stow loaded bucket at blade");
    d.Buttons({.coupler=true});
    Check(!d.blade&&d.front.mass==1000.,"retrieve loaded bucket");
    d=MunicipalDynamics{};
    locate(at(-3,-26),w.Forward(),true);
    run({.reverse=1},180);Check(d.speed< -1,"reverse");
    run({.forward=1},240);Check(d.speed>1,"forward");
    run({},240);Check(d.speed==0,"hold");
    // Back around the near end of the stockpile from the real parking pose.
    locate(spawn,w.Forward(),true);
    run({.reverse=1},413);
    run({.lx=-1,.reverse=1},178);
    run({.reverse=1},55);
    run({.lx=1,.reverse=1},178);
    run({.reverse=1},46);run({},145);
    run({.forward=.55},305);run({},150);
    Check(d.front.volume>.85&&d.front.mix.sandFraction>.9,"scoop");
    run({.reverse=1},180);Check(d.speed< -1.,"loaded reverse");run({.ry=-1},108);
    // Deliver the same load without moving the machine outside the simulation.
    const auto bedVolume=[&](){
        double v=0.;
        for(int i=0;i<RiverReach::Count;++i)
            v+=(flow->Cells()[i].floor-flow->Bed(flow->MetricCenter(i)))*flow->area;
        return v;
    };
    const double before=bedVolume(),load=d.front.volume;
    run({.lx=1},40);
    run({.lx=1,.forward=.58},256);
    run({.forward=.58},93);
    run({.lx=-1,.forward=.58},142);
    run({},135);
    run({.forward=.45},435);run({},320);
    const auto stop=r->river->Coordinates({d.x,d.z});
    printf("arrival %.2f %.2f\n",stop.s,stop.n);
    Check(std::abs(stop.s)<3.&&stop.n> -6.&&stop.n<0.&&d.speed==0.,"stop at channel");
    run({.rx=1},230);run({},120);
    Check(d.front.volume<.001,"dump");
    const double deposited=bedVolume()-before;
    printf("bed gain %.3f m3, load %.3f m3\n",deposited,load);
    Check(deposited>.75&&deposited<load+.05,"bed");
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
    mesh(true);
    Check(up>.44&&down<.25,"dam");
    Check(std::abs(flow->Balance().Error())<1.e-6,"water balance");
    // A single straight pass on the side of the original stock. No lift,
    // curl or discharge input after touching down. Measure sand in the bed,
    // including deposits mixed into an initially unlayered bank.
    d=MunicipalDynamics{};
    locate(at(-9.,-35.),w.Forward(),true);
    const auto sandAtWater=[&](){
        double amount=0.;
        for(int x=-105;x<-75;++x)for(int n=-39;n<0;++n){
            const auto p=r->river->Local({(x+.5)*.1,(n+.5)*.1});
            const auto owner=r->patch.ResolveTool(r->patch.Key(p));
            Check(owner.patch!=nullptr,"bank owner");
            const auto c=owner.patch->Read(owner.key);
            amount+=.01*(c.looseM*c.looseHistory.sandFraction+(c.thicknessM-c.looseM)*c.history.sandFraction);
        }
        return amount;
    };
    const double start=sandAtWater();
    run({.ry=1.},110);
    Check(d.floating&&d.front.volume<.005,"edge rides packed gravel");
    double pushed=0.,slip=0.;
    for(int j=0;j<48;++j){
        run({.forward=1.},40);
        for(auto speed:d.slipSpeed)slip=std::max(slip,std::abs(speed));
        const auto lip=r->river->Coordinates(d.Chart(d.Edge()));
        if(lip.n> -6.)pushed=std::max(pushed,sandAtWater()-start);
        if(lip.n> -2.)break;
    }
    printf("straight push into channel %.3f, slip %.2f\n",pushed,slip);
    Check(d.front.volume>.87&&d.front.mix.sandFraction>.9&&pushed>.05&&slip>.15,"full loader ploughs");
    const auto peakPoint=at(-12.,-18.);
    const double original=s.body.Altitude(*a.Floor(peakPoint));
    a.Admit(at(0.,0.)+s.body.Up(at(0.,0.))*5000.);
    Check(!a.Flowing(),"release");
    locate(at(-3.,-26.),w.Forward(),true);
    Check(std::abs(s.body.Altitude(*a.Floor(peakPoint))-original)<.001,"stock on return");
}
