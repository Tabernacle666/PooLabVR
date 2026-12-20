// Standalone design bench. No changes to the FourTrax or the projector.
// g++ -std=c++20 -O2 tools/test_bercomac_contract.cpp -o berco && ./berco <atlas>
#include "../src/app/EarthSoilAdmission.h"
#include <cassert>
#include <iostream>
#include <numbers>

namespace {
using namespace OASIS;
using namespace OASIS::Matter;
constexpr double pi=std::numbers::pi,dt=1./120.,cfm=60./.028316846592;
constexpr double rho=PowderSnow.bulkDensityKgM3;
constexpr double feed(int inches){return inches*.0254*.10*(4./3.6);}

// Provisional parameters for comparison, not factory data.
// Mean effective torque with one whole four-stroke cycle cut on request.
struct Bench {
    static constexpr double idle=1400., work=2200., torque=25., inertia=.105;
    static constexpr double loss=2., efficiency=.65, gain=.00165;
    double omega=idle*pi/30., throttle=loss/torque, integral=loss/torque, phase{};
    bool missing=false;
    int misses=0;
    double rpm()const{return omega*30./pi;}
    double jet()const{return .68*.381*.5*.4*omega;}
    double step(double demand,bool inject=false){
        const double error=(demand>0.?work:idle)-rpm();
        const double command=std::clamp(integral+gain*error,0.,1.);
        if((command<1.||error<0.)&&(command>0.||error>0.))
            integral=std::clamp(integral+.0025*error*dt,0.,1.);
        throttle+=(command-throttle)*(1.-std::exp(-dt/.10));
        phase+=omega*dt;
        if(phase>=4.*pi){
            phase-=4.*pi;
            missing=inject&&misses==0;
            if(missing)++misses;
        }
        const double joulesKg=jet()*jet()*.5+9.81*1.+30.;
        const double maxLoad=.95*(torque-loss);
        const double rate=std::min({demand,.16*omega/(work*pi/30.),
                                    efficiency*maxLoad*omega/(rho*joulesKg)});
        const double load=rate*rho*joulesKg/(efficiency*std::max(omega,.01));
        const double combustion=missing?0.:torque*throttle;
        omega=std::max(0.,omega+dt*(combustion-loss-load)/inertia);
        return rate;
    }
};

void run(int inches){
    Bench b;
    for(int i=0;i<120;++i)b.step(0.);
    assert(std::abs(b.rpm()-Bench::idle)<1.);
    const double q=feed(inches);
    b.step(q);
    assert(b.rpm()<Bench::idle&&b.throttle>Bench::loss/Bench::torque);
    double output=0.;
    for(int i=0;i<720;++i)output=b.step(q);
    std::cout<<inches<<" in, "<<q*cfm<<" CFM, "<<rho*q<<" kg/s, "<<b.rpm()
             <<" rpm, "<<b.jet()<<" m/s, throttle "<<b.throttle<<std::endl;
    assert(std::abs(b.rpm()-Bench::work)<5.&&std::abs(output-q)<1.e-8);
    double dip=b.rpm();
    for(int i=0;i<60;++i){b.step(q,true);dip=std::min(dip,b.rpm());}
    assert(b.misses==1&&dip<Bench::work-10.);
    for(int i=0;i<720;++i)b.step(q);
    assert(std::abs(b.rpm()-Bench::work)<5.);
    assert(b.step(q*4.)<q*4.);
    for(int i=0;i<720;++i)b.step(0.);
    std::cout<<"one missed cycle, minimum "<<dip<<" rpm, idle "<<b.rpm()<<std::endl;
    assert(std::abs(b.rpm()-Bench::idle)<5.);
}

void transfer(const char* atlas){
    ActiveEarthAtlas=std::make_unique<EarthAtlas>(atlas);
    PlanetSurface surface{{{0,-Planet::Radius,0}}};
    EarthSoilAdmission earth(*ActiveEarthAtlas,surface);
    OASIS::Canada::laboratoryFixture=true;earth.OpenYard();
    const auto home=surface.RadialContact(surface.body.center+Yard::Point(0.,-38.));
    assert(home);
    auto r=earth.Acquire(*home);
    assert(r&&r->key==earth.YardKey());
    auto& field=r->patch;
    auto& motion=r->mobility;
    const double area=field.CellSize()*field.CellSize();
    const double start=field.EditedVolumeDelta();
    const Tangent2 outlet{Yard::Mid-12.,Yard::Mid+33.};
    const auto source=field.Key({outlet.x,outlet.y+.6});
    const double volume=feed(48)/24.,speed=12.;
    const double altitude=r->Ground(outlet)+1.;
    // Six stock cells, one compact packet with the original snow history.
    double held=0.;
    SoilHistory history{};
    for(int i=-3;i<3;++i){
        const auto cut=field.Extract({source.x+i,source.y},volume/(6.*area));
        assert(cut.history.snowFraction>.999);
        history=cut.history;
        held+=cut.thicknessM*area;
    }
    assert(std::abs(held-volume)<1.e-9);
    const auto balance=[&]{
        assert(std::abs(field.EditedVolumeDelta()+motion.MobileVolume()+held-start)<1.e-7);
    };
    balance();
    const bool sent=motion.Supply(outlet,altitude,{speed*.5,speed*.5},
                                  speed*std::sqrt(.5),held,history,.25);
    assert(sent);
    held=0.;
    balance();
    Tangent2 last=outlet;
    int ticks=0;
    while(motion.AirVolume()>0.&&ticks<360){
        last=motion.Parcels().front().p;
        earth.Tick(1./72.);
        earth.SnapshotChanges();
        balance();
        ++ticks;
    }
    const double dx=last.x-outlet.x,dz=last.y-outlet.y;
    assert(!motion.AirVolume()&&dx>9.&&std::abs(dx-dz)<1.e-8);
    double received=0.;
    for(const auto& [k,column]:field.Edits()){
        if(std::abs((k.x+.5)*field.CellSize()-last.x)>.6||
           std::abs((k.y+.5)*field.CellSize()-last.y)>.6)continue;
        received+=column.thicknessM*area*SoilPatch::ActiveHistory(column).snowFraction;
    }
    assert(std::abs(received-volume)<1.e-7);
    for(int i=0;i<360;++i){earth.Tick(1./72.);earth.SnapshotChanges();}
    balance();
    assert(!motion.LastWork()&&!motion.MobileVolume());
    std::cout<<"MT2 yard, "<<received*1000.<<" L received, "<<ticks<<" ticks at 72 Hz, "
             <<std::hypot(dx,dz)<<" m to last airborne sample, rest OK\n";
}
}

int main(int argc,char** argv){
    if(argc!=2)return 2;
    run(44);
    run(48);
    transfer(argv[1]);
}
