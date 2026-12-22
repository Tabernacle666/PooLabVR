#pragma once
#include "Course.h"
#include <ctime>
#include <iomanip>
#include <sstream>

namespace OASIS::Rubin {
struct Quality {
    int scale=85,sky=1,layers=1;
};
struct Bench {
    static constexpr int warm=90,samples=300,total=19;
    int level{},frame{},passed{};
    bool active{},dirty{};
    std::string csv;
    struct Timing {double cpu{},gpu=-1;int triangles{};};
    Timing previous{};
    double last{},minHz{},maxHz{};
    std::vector<double> intervals,cpu,gpu,tri;
    Quality quality()const{
        // Rerun the lightest configuration at the end to expose thermal drift.
        int i=level%18;
        return {70+15*(i/6),i/2%3,1+2*(i%2)};
    }
    void reset(){
        frame=0;last=0;minHz=1000;maxHz=0;
        for(auto v:{&intervals,&cpu,&gpu,&tri}){v->clear();v->reserve(samples);}
    }
    void begin(){
        active=true;level=passed=0;reset();
        csv="RUBIN_01,"+std::to_string(std::time(nullptr))+",120,19\n"
            "step,scale,sky,layers,width,height,min_hz,max_hz,frames,seconds,fps,late,p95_ms,p99_ms,worst_ms,cpu95_ms,gpu95_ms,triangles_eye,verdict\n";
    }
    Ship replay()const{
        // Pose, camera and material animation depend only on the frame index.
        float t=frame/120.f;
        Ship p;
        p.s=40+230*t+30*t*t;
        p.speed=(230+60*t)*3.6f;
        if(t>1.6f){p.s-=30*(t-1.6f)*(t-1.6f);p.speed=1173.6f;}
        p.x=-8*smooth((t-.8f)/1.4f)+16*smooth((t-2.2f)/1.1f);
        p.roll=-.17f*std::sin(3*t);p.boost=t>.6f?1.f:0.f;
        return p;
    }
    static double percentile(std::vector<double>& v,float p){
        if(v.empty())return 0;
        std::sort(v.begin(),v.end());
        return v[std::max(1,int(std::ceil(p*v.size())))-1];
    }
    void finish(int w,int h,bool cancel){
        auto q=quality();
        double duration=0;
        int late=0;
        for(double t:intervals){duration+=t/1000;late+=t>12.5;}
        double fps=duration?intervals.size()/duration:0;
        if(intervals.empty())minHz=0;
        bool rate=minHz>=119.5&&maxHz<=120.5;
        bool pass=rate&&fps>=119&&late<=3&&!cancel;
        passed+=pass;
        std::ostringstream out;
        out<<std::fixed<<std::setprecision(3)<<level+1<<','<<q.scale<<','<<q.sky<<','<<q.layers
           <<','<<w<<','<<h<<','<<minHz<<','<<maxHz<<','<<intervals.size()<<','<<duration
           <<','<<fps<<','<<late<<','<<percentile(intervals,.95f)<<','<<percentile(intervals,.99f)
           <<','<<percentile(intervals,1)<<','<<percentile(cpu,.95f)<<',';
        if(!gpu.empty())out<<percentile(gpu,.95f);
        out<<','<<int(percentile(tri,.5f))<<','<<(cancel?"cancel":!rate?"rate":pass?"ok":"slow")<<'\n';
        csv+=out.str();dirty=true;
        active=!cancel&&++level<total;
        if(active)reset();
    }
    // Called after xrEndFrame. The GPU fence read this frame belongs to
    // the previous submission, as does the interval that just ended.
    void submitted(double now,double hz,Timing current,int w,int h){
        if(frame>=warm){
            intervals.push_back(1000*(now-last));
            cpu.push_back(previous.cpu);tri.push_back(previous.triangles);
            if(current.gpu>=0)gpu.push_back(current.gpu);
            minHz=std::min(minHz,hz);maxHz=std::max(maxHz,hz);
        }
        previous=current;last=now;
        if(++frame==warm+samples)finish(w,h,false);
    }
};
}
