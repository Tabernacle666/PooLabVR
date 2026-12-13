// Standalone mechanical regression: cl /EHsc /std:c++20 tools\BusRoadBench.cpp
// or c++ -std=c++20 -O2 tools/BusRoadBench.cpp -o bus-road-bench
#include "../src/app/FSeries94Rig.h"
#include <cstdio>
int main(){
    using namespace OASIS::FSeries94;
    Motion m;
    m.range=1;
    constexpr double dt=1./72.;
    constexpr double speeds[]{30.,50.,70.,85.,90.};
    double times[5]{};
    unsigned crossed=0;
    int lastGear=1,highestGear=1;
    for(int i=0;i<72*150;++i){
        m.step(geometry(Variant::F256),dt,0.,1.,0.,true,true);
        const double t=(i+1)*dt, kmh=m.speed*3.6;
        if(m.automaticGear!=lastGear){
            std::printf("gear %d at %.2fs, %.1f km/h\n",m.automaticGear,t,kmh);
            lastGear=m.automaticGear;
            highestGear=std::max(highestGear,lastGear);
        }
        while(crossed<5&&kmh>=speeds[crossed]){
            times[crossed]=t;
            std::printf("%.0f km/h: %.2fs\n",speeds[crossed],t);
            ++crossed;
        }
    }
    std::printf("150 s: %.1f km/h, %d gear, %.0f rpm\n",m.speed*3.6,m.automaticGear,m.rpm);
    return !(crossed==5&&highestGear==4&&times[0]>4.&&times[1]>9.&&times[4]<90.);
}
