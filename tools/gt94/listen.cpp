// See audition.py. Offline stereo render of the production physics and DSP.
#include "V8.h"
#include "../../src/app/VehicleCabin.h"
#include "../../src/app/G27Controls.h"
#include "../../src/app/FSeries94Rig.h"
#include <numbers>
#include "drive.h"
#include <cassert>
#include <cstdio>
#include <fstream>
using namespace OASIS::VehicleLab;
using OASIS::GT94::V8;
constexpr double dt=1./120.;
static CanadaDrive steady(double target,double grade=0.,bool rally=false){
    CanadaDrive d;d.gt=true;d.rally=rally;d.rpm=550;
    for(int i=0;i<12000;++i){
        int gear=d.gear;
        if(target)d.Cruise(dt,target/3.6,-std::atan(grade));
        else d.Step(dt,0.,1.,0.,false,-std::atan(grade));
        if(i>9600)assert(d.gear==gear);
        assert(std::isfinite(d.rpm)&&std::isfinite(d.speed));
    }
    std::printf("grade %+.0f%% %6.2f km/h g%d %4.0f rpm lock %.2f boost %.2f AFR %.2f %5.1f hp\n",
                grade*100,d.speed*3.6,d.gear,d.rpm,d.lock,d.boost,d.afr,d.rpm*d.torqueNm/7121.);
    if(target)assert(std::abs(d.speed*3.6-target)<.15);
    return d;
}
static EngineTelemetry telemetry(const CanadaDrive& d){
    EngineTelemetry t;
    d.Sound(t);
    return t;
}
static void direction(EngineTelemetry t,int bus,float head){
    VehicleCabin cabin(EngineModel::PomonaV8);
    V8 v8;
    std::array<EngineStems,480> stems;
    t.mix.fill(0);t.mix[bus]=1;t.headSide=head;t.headForward=0;
    double l=0,r=0;
    for(int n=0;n<100;++n){
        v8.Render(stems,t);
        for(unsigned i=0;i<480;++i){
            auto y=cabin.Tick(t,0,stems[i]);
            if(n>50){l+=y[0]*y[0];r+=y[1]*y[1];}
        }
    }
    assert(l+r>.001);
    assert((bus==2)==(head>0)?r>2*l:l>2*r);
}
// Measure both buses on the same accelerating engine. A directional
// whistle must remain audible without masking the combustion pulses.
static void compressorCheck(){
    CanadaDrive d;d.gt=true;d.rpm=550.;
    VehicleCabin turbo(EngineModel::PomonaV8),engine(EngineModel::PomonaV8);
    V8 v8;
    std::array<EngineStems,400> stems;
    double air=0.,motor=0.;
    for(int n=0;n<1200;++n){
        d.Step(dt,0.,1.,0.,false,0.);
        auto t=telemetry(d);
        v8.Render(stems,t);
        t.mix.fill(0);t.mix[2]=1;
        auto other=t;other.mix[2]=0;other.mix[0]=other.mix[1]=other.mix[3]=1;
        for(auto frame:stems){
            auto a=turbo.Tick(t,0,frame),b=engine.Tick(other,0,frame);
            if(n<240)continue;
            air+=a[0]*a[0]+a[1]*a[1];
            motor+=b[0]*b[0]+b[1]*b[1];
        }
    }
    assert(motor>0.&&air>0.&&air<.01*motor);
    std::printf("Cabin turbo vs engine %.1f dB\n",10*std::log10(air/motor));
}
static double roadEnergy(EngineModel model,EngineTelemetry t,bool treble=false){
    VehicleCabin cabin(model);
    t.mix.fill(0);t.mix[5]=1;
    double power=0.;
    float previous=0;
    for(unsigned n=0;n<24000;++n){
        auto y=cabin.Tick(t,0);
        // First-difference energy distinguishes rough ground from pitch
        // noise on asphalt even when their overall levels are similar.
        const float diff=y[0]-previous;
        if(n>=12000)power+=treble?diff*diff:y[0]*y[0]+y[1]*y[1];
        previous=y[0];
    }
    return power;
}
static void roadChecks(EngineTelemetry t){
    constexpr auto gt=EngineModel::PomonaV8;
    t.cabin=3;
    const double luxury=roadEnergy(gt,t);
    t.cabin=2;
    const double car=roadEnergy(gt,t);
    t.cabin=1;
    const double machine=roadEnergy(gt,t);
    t.aperture=3;
    const double open=roadEnergy(gt,t);
    assert(luxury>0.&&luxury<car&&car<machine&&machine<open);
    t.aperture=0;t.exterior=true;
    assert(std::abs(roadEnergy(gt,t)-open)<.005*open); // glazing fades over several blocks
    t.rally=true;
    const double rally=roadEnergy(gt,t);
    assert(std::abs(rally-open)>.05*open);
    const double paved=roadEnergy(gt,t,true);
    t.pavement=0;
    assert(std::abs(roadEnergy(gt,t,true)-paved)>.05*paved);
    t.pavement=1;t.contact=0;
    assert(roadEnergy(gt,t)==0.);
    t.contact=1;
    for(auto model:{EngineModel::FordDiesel66,EngineModel::XL500R,EngineModel::BigRed250,
                    EngineModel::FourTrax300,EngineModel::Turbo3900,EngineModel::Civic1500})
        assert(roadEnergy(model,t)>0.);
}
// The two independent outlets must still carry the low cross-plane orders.
// At 2400 RPM, a four-stroke V8 has a 20 Hz cycle and fires at 160 Hz.
static void devilCheck(){
    V8 v;
    EngineTelemetry t;
    t.rpm=2400;t.throttle=.62f;t.combustionLoad=.62f;
    t.airGps=44;t.fuelGps=3;t.exhaustBar=.29f;t.exhaustK=860;
    std::array<EngineStems,480> frames{};
    double low[2]{},even[2]{},side=0.,total=0.;
    for(int n=0;n<200;n++){
        v.Render(frames,t);
        if(n<100)continue;
        for(int i=0;i<480;i++){
            const auto& x=frames[i];
            const double a=2.*std::numbers::pi*(n*480+i)/48000.;
            low[0]+=x.block*std::cos(60*a);low[1]+=x.block*std::sin(60*a);
            even[0]+=x.block*std::cos(160*a);even[1]+=x.block*std::sin(160*a);
            side+=std::abs(x.exhaust-x.otherTail);
            total+=std::abs(x.exhaust)+std::abs(x.otherTail);
        }
    }
    assert(std::hypot(low[0],low[1])>.2*std::hypot(even[0],even[1]));
    assert(total>1.&&side>.15*total);
}
int main(int argc,char** argv){
    devilCheck();
    auto d=steady(100),climb=steady(100,.06),descent=steady(100,-.06);
    assert(d.rpm<1900&&climb.boost>d.boost&&climb.afr<d.afr&&descent.boost<d.boost);
    auto fast=steady(180),rough=steady(180,0,true);
    for(auto car:{fast,rough})assert(car.gear==6&&car.lock>.985&&
                    std::abs(car.rpm-2250.)<8.&&car.rpm==car.turbine);
    auto hill=steady(180,.06);
    assert(hill.gear<fast.gear&&hill.afr<fast.afr);
    auto vmax=steady(0);
    assert(vmax.speed*3.6>255&&vmax.speed*3.6<265&&vmax.rpm*vmax.torqueNm>400.*7121.);
    assert(steady(0,-.06).speed>vmax.speed&&steady(0,.06).speed<vmax.speed);
    for(int bus:{2,3})for(float head:{-1.f,1.f})direction(telemetry(hill),bus,head);
    roadChecks(telemetry(d));
    compressorCheck();
    if(argc<2)return 0;
    V8 v8;
    VehicleCabin cabin(EngineModel::PomonaV8);
    std::array<EngineStems,480> stems;
    std::ofstream out(argv[1],std::ios::binary);
    // Level road, climb looking left/right, descent, kickdown, lift and open roof.
    int frame=0;
    for(int n=0;n<3600;++n){
        double sec=n*.01;
        while(frame*100<(n+1)*120){
            const double grade=sec<4.?0.:sec<11.?.06:sec<15.?-.06:0.;
            if(sec<15.)d.Cruise(dt,100./3.6,-std::atan(grade));
            else if(sec<26.5)d.Step(dt,0.,sec<24.?1.:.02,0.,false,0.);
            else d.Cruise(dt,180./3.6,0.);
            ++frame;
        }
        auto t=telemetry(d);
        const double yaw=sec>=5&&sec<11?1.5*std::sin((sec-5.)*std::numbers::pi/3.):0.;
        t.headSide=float(std::sin(yaw));t.headForward=float(std::cos(yaw));
        t.exterior=sec>=20.&&sec<25.;
        t.aperture=sec>=32.?3:0;
        v8.Render(stems,t);
        for(unsigned i=0;i<480;++i){
            auto pair=cabin.Tick(t,0,stems[i]);
            for(float y:pair){
                assert(std::isfinite(y)&&std::abs(y)<=1.f);
                auto sample=int(y*32767*std::min({1.,sec*10.,(36.-sec)*4.}));
                out.put(char(sample&255)).put(char((sample>>8)&255));
            }
        }
    }
    return out?0:2;
}
