// Standalone mechanical regression: cl /EHsc /std:c++20 tools\BusRoadBench.cpp
// or c++ -std=c++20 -O2 tools/BusRoadBench.cpp -o bus-road-bench
#include "../src/app/FSeries94Rig.h"
#include <cstdio>
#include <cstdlib>
using namespace OASIS::FSeries94;
static void require(bool ok,const char* what){
    if(!ok){std::fprintf(stderr,"FAIL: %s\n",what);std::exit(1);}
}
static double road(double pedal){
    Motion m;
    m.range=1;
    constexpr double dt=1./72.;
    constexpr double speeds[]{30.,50.,70.,85.,90.,100.};
    double times[6]{};
    unsigned crossed=0;
    int lastGear=1,highestGear=1;
    for(int i=0;i<72*150;++i){
        m.step(geometry(Variant::F256),dt,0.,pedal,0.,true,true);
        const double t=(i+1)*dt, kmh=m.speed*3.6;
        require(std::isfinite(kmh)&&std::isfinite(m.rpm),"finite road solution");
        if(m.automaticGear!=lastGear){
            std::printf("gear %d at %.2fs, %.1f km/h\n",m.automaticGear,t,kmh);
            lastGear=m.automaticGear;
            highestGear=std::max(highestGear,lastGear);
        }
        while(crossed<6&&kmh>=speeds[crossed]){
            times[crossed]=t;
            std::printf("%.0f km/h: %.2fs\n",speeds[crossed],t);
            ++crossed;
        }
    }
    std::printf("150 s: %.1f km/h, gear %d, %.0f rpm\n",m.speed*3.6,m.automaticGear,m.rpm);
    require(highestGear==4,"all four automatic ratios available");
    if(pedal==1.){
        require(crossed>=5&&times[0]>4.&&times[1]>9.&&times[4]<90.,"full throttle acceleration");
    }else require(crossed>=3,"half throttle road progress");
    return m.speed*3.6;
}
int main(){
    const auto stall=BusPowertrain::converter(1800.,0.);
    require(std::abs(stall.turbine/stall.pump-1.72)<1e-8,"TC-290 stall ratio");
    require(std::abs(1800./std::sqrt(stall.pump)-80.8)<1e-8,"TC-290 stall capacity");
    for(int p=0;p<=3000;p+=25)for(int t=0;t<=3000;t+=25){
        const auto q=BusPowertrain::converter(double(p),double(t));
        require(q.pump*p-q.turbine*t>=-1e-6,"converter cannot create power");
        require((p>=t&&q.pump>=0.)||(p<t&&q.pump<=0.),"converter torque direction");
        if(p==t)require(q.pump==0.&&q.turbine==0.,"zero slip: no transmitted torque");
    }
    for(int g=1;g<4;++g)for(int k=0;k<=100;++k)
        require(BusPowertrain::upshiftOutputRpm(g,k*.01)>BusPowertrain::downshiftOutputRpm(g+1,k*.01),"shift hysteresis");
    std::puts("Full throttle");const double full=road(1.);
    std::puts("Half throttle");const double half=road(.5);
    require(full>half,"pedal/load response");
    return 0;
}
