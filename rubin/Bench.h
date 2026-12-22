#pragma once
#include "Course.h"
#include <ctime>
#include <iomanip>
#include <numeric>
#include <sstream>

namespace OASIS::Rubin {
struct Quality {
    int scale=85,sky=1,layers=1,taps=4;
};
struct Bench {
    static constexpr int span=500,total=circuit/span,warm=24;
    static constexpr int taps[]={0,0,0,4,8,16,32,64,128,256};
    // Independently bracket the failure point of three scene types. Each
    // returns after 1500 m, at the same phase of the spiral gallery pattern.
    struct Probe {
        int level=1,scale=100,lowestFailure=int(std::size(taps));
        void observe(bool ok,bool saturated,bool rate){
            if(!rate){level=0;scale=100;return;}
            if(saturated||(!ok&&level>=lowestFailure)){
                lowestFailure=std::min(lowestFailure,level);
                // Keep the same post effect and probe its pixel cost before
                // reducing its sample count. A stable result rechecks the edge.
                if(level>=3&&scale>70)scale-=15;
                else if(level>0){
                    --level;
                    if(level<3)scale=100;
                }
            }else if(scale<100)scale+=15;
            else{
                if(ok&&level>=lowestFailure)lowestFailure=int(std::size(taps));
                level=std::min(int(std::size(taps))-1,level+1);
            }
        }
    };
    Probe probes[3];
    int sector{},frame{},window{},saturatedCount{},passed{},rateCount{},interruptions{};
    Ship pilot;
    bool active{},dirty{};
    std::string csv;
    struct Timing {double cpu{},gpu=-1;int triangles{};double post=-1;};
    Timing previous{};
    double last{},minHz{},maxHz{},start{};
    std::vector<double> intervals,cpu,gpu,post,tri;
    int family()const{return sector%3;}
    Quality quality()const{
        int i=probes[family()].level;
        return {i==0?70:i==1?85:probes[family()].scale,family()==0?1:2,family()==2?3:1,taps[i]};
    }
    void rearm(){window=0;last=0;}
    void resetWindow(){
        rearm();minHz=1000;maxHz=0;
        for(auto v:{&intervals,&cpu,&gpu,&post,&tri}){v->clear();v->reserve(640);}
        start=pilot.s;
    }
    void pause(){
        if(window){++interruptions;rearm();}
    }
    void begin(){
        active=true;sector=frame=saturatedCount=passed=rateCount=interruptions=0;
        pilot={};
        for(auto& p:probes)p={};
        probes[0].level=2;
        resetWindow();
        csv="RUBIN_02,"+std::to_string(std::time(nullptr))+",120,12000,24\n"
            "sector,start_m,end_m,profile,level,scale,sky,layers,fx_taps,width,height,min_hz,max_hz,frames,seconds,fps,late,p95_ms,p99_ms,worst_ms,cpu95_ms,gpu95_ms,post95_ms,triangles_eye,pauses,verdict\n";
        dirty=true;
    }
    // One fixed 120 Hz simulation step per submitted view, including warmup.
    // This uses the player's physics, including the actual pads and rails.
    void advance(const Course& course){
        float lane=0;
        for(auto r:ramps)if(r.start+rampLength>pilot.s){lane=r.lane;break;}
        float v=pilot.speed/3.6f;
        Input in{};
        in.gas=1;
        in.lx=std::clamp(((lane-pilot.x)*2.f+course.bend(int(pilot.s)+30)*v*v*.067f)/(10+.092f*v),-1.f,1.f);
        pilot.move(course,in,1/120.f);
        if(pilot.lap>1)pilot.s=circuit;
        ++frame;
    }
    static double percentile(std::vector<double>& v,double p){
        if(v.empty())return 0;
        std::sort(v.begin(),v.end());
        return v[std::max(1,int(std::ceil(p*v.size())))-1];
    }
    void finish(int w,int h,bool cancel){
        auto q=quality();
        auto& probe=probes[family()];
        int n=int(intervals.size());
        double duration=std::accumulate(intervals.begin(),intervals.end(),0.)/1000;
        auto late=[](double t){return t>12.5;};
        int misses=int(std::count_if(intervals.begin(),intervals.end(),late));
        auto slow=[&](int a,int b){
            auto first=intervals.begin()+a,end=intervals.begin()+b;
            // Uniform slow submissions (e.g. 100 fps) can all be below
            // 12.5 ms. Require repeated misses OR a slow majority in each half.
            auto over=[](double t){return t>1000./117.;};
            return std::accumulate(first,end,0.)>(b-a)*1000./117.
                &&(std::count_if(first,end,late)*100>=3*(b-a)
                   ||std::count_if(first,end,over)*2>b-a);
        };
        double fps=duration?n/duration:0;
        if(!n)minHz=0;
        bool rate=minHz>=119.5&&maxHz<=120.5;
        bool enough=n>=80&&!cancel;
        bool saturated=rate&&enough&&slow(0,n/2)&&slow(n/2,n);
        bool ok=rate&&enough&&fps>=119&&misses*100<=n;
        passed+=ok;saturatedCount+=saturated;rateCount+=!rate&&n>0&&!cancel;
        const char* verdict=cancel?"cancel":!enough?"short":!rate?"rate":saturated?"saturated":ok?"ok":"marginal";
        std::ostringstream out;
        out<<std::fixed<<std::setprecision(3)<<sector+1<<','<<start<<','<<pilot.s<<','<<family()<<','<<probe.level
           <<','<<q.scale<<','<<q.sky<<','<<q.layers<<','<<q.taps<<','<<w<<','<<h<<','<<minHz<<','<<maxHz
           <<','<<n<<','<<duration<<','<<fps<<','<<misses<<','<<percentile(intervals,.95)<<','<<percentile(intervals,.99)
           <<','<<percentile(intervals,1)<<','<<percentile(cpu,.95)<<',';
        if(!gpu.empty())out<<percentile(gpu,.95);
        out<<',';
        if(!post.empty())out<<percentile(post,.95);
        out<<','<<int(percentile(tri,.5))<<','<<interruptions<<','<<verdict<<'\n';
        csv+=out.str();dirty=true;
        if(enough)probe.observe(ok,saturated,rate);
        active=!cancel&&++sector<total;
        if(active)resetWindow();
    }
    // The fence gives timestamps for the previous submission. Keep the same
    // CPU and triangle sample, and discard the transition between profiles.
    void submitted(const Course& course,double now,double hz,Timing current,int w,int h){
        if(window>=warm){
            intervals.push_back(1000*(now-last));
            cpu.push_back(previous.cpu);tri.push_back(previous.triangles);
            if(current.gpu>=0)gpu.push_back(current.gpu);
            if(current.post>=0&&quality().taps)post.push_back(current.post);
            minHz=std::min(minHz,hz);maxHz=std::max(maxHz,hz);
        }
        previous=current;last=now;++window;
        if(pilot.s>=(sector+1)*span)finish(w,h,false);
        if(active)advance(course);
    }
    std::string summary()const{
        std::string result="12 KM  /  ";
        if(saturatedCount)result+=std::to_string(saturatedCount)+" SECTEURS SATURES";
        else result+="SATURATION NON CONFIRMEE";
        if(rateCount)result+="  /  HZ HORS CIBLE";
        return result;
    }
};
}
