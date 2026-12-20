// Offline audition. Write stereo signed 16-bit PCM, little endian, 48 kHz.
#include "V8.h"
#include <fstream>
#include <cassert>
using namespace OASIS::GT94;
int main(int argc,char** argv){
    if(argc!=2)return 1;
    std::ofstream out(argv[1],std::ios::binary);
    V8 engine;
    struct Key {double t,rpm,gas;};
    constexpr Key score[]={{0,550,0},{1.55,550,0},{1.61,610,.94},{2.08,3620,1},
        {3.35,8430,1},{3.42,8420,.06},{3.64,5750,.04},{3.71,5670,1},
        {5.67,8580,1},{5.72,8600,0},{7.05,5960,0},{8.07,4140,0},
        {8.16,4380,.77},{8.33,6410,0},{9.97,3690,0},{10.08,3550,.85},
        {11.87,8070,1},{11.91,8050,0},{13.77,4280,0},{14.5,3200,0},
        {15.28,870,0},{15.5,501,0},{15.88,563,0},{17,550,0}};
    int k=0;
    for(int n=0;n<17*V8::rate;n++){
        const double t=double(n)/V8::rate;
        while(t>score[k+1].t)++k;
        auto a=score[k],b=score[k+1];
        const double u=(t-a.t)/(b.t-a.t);
        double rpm=std::lerp(a.rpm,b.rpm,u);
        rpm+=std::sin(35*t)*5+std::sin(9*t)*11+std::sin(21*t)*7;
        auto frame=engine.Tick(rpm,std::lerp(a.gas,b.gas,u),t<9.7,t<12?Opening::None:Opening::All);
        for(double y:frame){
            assert(std::isfinite(y)&&std::abs(y)<1.);
            auto sample=static_cast<int>(y*32767*std::min({1.,t*10,(17.-t)*5}));
            out.put(char(sample&255)).put(char((sample>>8)&255));
        }
    }
    return out?0:2;
}
