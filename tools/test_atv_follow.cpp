#include "AtvFollower.h"
#include "VehicleFourTraxDynamics.h"
#include <cassert>
#include <iostream>
using namespace OASIS;
using namespace OASIS::VehicleLab;
template<class D> void run(AtcSoilSetup setup,bool curve){
    D q;AtvFollower driver(42);AtcAutomatic box;
    const double dt=q.Tick;
    q.x=2.7;
    WorldPoint lead{};double yaw=0.,gap=0.,mean=0.,maxGap=0.;int count=0;
    for(int i=0;i<120*45;++i){
        const double t=i*dt;
        const double speed=std::clamp(std::min(t,35.-t),0.,6.);
        if(curve&&t>=15.&&yaw<std::numbers::pi/2.)yaw=std::min(std::numbers::pi/2.,yaw+speed*dt/30.);
        const WorldPoint course{std::sin(yaw),0.,std::cos(yaw)};
        lead=lead+course*(speed*dt);
        WorldPoint delta{lead.x-q.x,0.,lead.z-q.z},right{std::cos(q.yaw),0.,-std::sin(q.yaw)},f{std::sin(q.yaw),0.,std::cos(q.yaw)};
        auto pedals=driver.Control(dt,{q.x,0,q.z},lead,course,speed,right,f,q.speed,setup);
        assert(driver.Gap()>=9.&&driver.Gap()<=11.&&driver.Delay()>=.2&&driver.Delay()<=2.);
        auto c=box.Select(q,box.FollowPedals(q,pedals,dt),false,q.Reduction(q.gear));
        q.Step(c,-500,500,-500,500,0.);
        gap=delta.Length();
        if(t>15.&&t<29.){mean+=gap;++count;maxGap=std::max(maxGap,gap);}
        if(i%600==0)std::cout<<t<<" gap="<<gap<<" speed="<<q.speed<<"\n";
    }
    std::cout<<"mean="<<mean/count<<" stopped="<<gap<<std::endl;
    std::cout<<"curve="<<curve<<" max gap during cruise="<<maxGap<<std::endl;
    assert(std::isfinite(gap));
}
int main(){
    for(bool turn:{false,true}){
        run<FourTraxDynamics>(FourTraxSoilSetup(),turn);
        run<AtcDynamics>({},turn);
    }
    // Same driver, same observations until the lead brakes and turns.
    // Both decisions must remain identical throughout the perception delay.
    AtvFollower a(7),b(7);
    constexpr double dt=1./120.;
    bool reacted=false;
    for(int i=0;i<600;++i){
        const double t=i*dt;
        auto decide=[&](AtvFollower& driver,bool stop){
            return driver.Control(dt,{0,0,6*t},{0,0,10+6*(stop?3.:t)},stop?WorldPoint{1,0,0}:WorldPoint{0,0,1},
                stop?0.:6.,{1,0,0},{0,0,1},6.,FourTraxSoilSetup());
        };
        const auto x=decide(a,false),y=decide(b,t>=3.);
        if(x.front!=y.front||x.throttle!=y.throttle||x.steering!=y.steering){
            assert(t-3.+dt>=a.Delay()&&t-3.<=2.);
            std::cout<<"reaction_s="<<t-3.<<std::endl;
            reacted=true;break;
        }
    }
    assert(reacted);
    AtvFollower stuck(42);
    bool tried=false;
    for(int i=0;i<1200;++i){
        const auto pedals=stuck.Control(dt,{},{0,0,30+i*dt},{0,0,1},1.,{1,0,0},{0,0,1},0.,FourTraxSoilSetup());
        tried|=pedals.throttle>0.;
        if(i>=600)assert(stuck.Waiting()&&pedals.throttle==0.);
    }
    assert(tried);
    stuck.Reset();assert(!stuck.Waiting());
}
