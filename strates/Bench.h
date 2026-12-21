#pragma once
#include "Matter.h"
#include <chrono>
#include <cstdio>
#include <string>

namespace OASIS::Strates {
struct Load {uint64_t triangles{},faces{},draws{};bool guard{};};
struct Bench {
    static constexpr int levels=10;
    static constexpr int loads[3][levels]={
        {1,2,3,4,6,9,14,22,35,56},
        {1,4,12,32,64,128,256,512,1024,2048},
        {1,4,8,16,32,48,72,96,144,192}};
    static constexpr const char* names[]={"facets","edits","light"};
    int room{},level{},frames{},late{},samples{},warm{},serial{};
    double previous=-1,elapsed{},cpu{},gpu{},worst{},age{};
    uint64_t triangles{},faces{},draws{},edits{},recent{};
    float pixelError=1.1f;
    bool done{};
    std::string csv;
    int amount()const{return loads[room][level];}
    int divide()const{return room==0?amount():1;}
    int lighting()const{return room==2?amount():1;}
    void begin(){
        *this=Bench{};
        auto time=std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
        csv="OASIS_STRATES_01,"+std::to_string(time)+",72,1mm\n"
            "test,level,load,seconds,frames,fps,late,worst_ms,cpu_ms,gpu_ms,faces,triangles_per_eye,draws,edits,width,height,mg2_px,exit\n";
    }
    int width{},height{};
    void finish(const char* why,bool next){
        char line[384],timing[40]="";
        if(samples)std::snprintf(timing,sizeof timing,"%.3f",gpu/samples);
        int n=std::max(1,frames);
        std::snprintf(line,sizeof line,"%s,%d,%d,%.4f,%d,%.2f,%d,%.3f,%.3f,%s,%llu,%llu,%llu,%llu,%d,%d,%.1f,%s\n",
            names[room],level,amount(),elapsed,frames,elapsed>0?frames/elapsed:0.,late,worst,cpu/n,timing,
            (unsigned long long)(faces/n),(unsigned long long)(triangles/n),(unsigned long long)(draws/n),
            (unsigned long long)edits,width,height,double(pixelError),why);
        csv+=line;++serial;
        if(next||level+1==levels){level=0;if(room==2){done=true;return;}++room;}else ++level;
        previous=-1;frames=late=samples=warm=0;cpu=gpu=elapsed=worst=age=0;
        faces=triangles=draws=edits=recent=0;
    }
    void cancel(){if(!done){finish("cancel",true);done=true;}}
    void collect(double now,double cpuMs,double gpuMs,const Load& load){
        if(done)return;
        double dt=previous<0?0:std::max(0.,now-previous);previous=now;
        // Ignore the in-flight GPU query and first submission after a load change.
        if(load.guard){finish("guard",true);return;}
        if(dt>.20){worst=dt*1000.;finish("stall",true);return;}
        if(warm++<2)return;
        age+=dt;
        if(age<(level==0?.65:.15))return;
        elapsed+=dt;++frames;worst=std::max(worst,dt*1000.);
        if(dt>1.35/72.)++late;
        cpu+=cpuMs;edits+=recent;
        if(gpuMs>=0){gpu+=gpuMs;++samples;}
        faces+=load.faces;triangles+=load.triangles;draws+=load.draws;
        bool slow=elapsed>=.48&&(frames/elapsed<62.||late*5>frames);
        if(slow)finish("saturated",true);
        else if(elapsed>=1.15)finish(level+1==levels?"ceiling":"step",false);
    }
    // Alternate excavation and refill on an isolated mother-of-pearl wall.
    // A batch edits true millimetre cells, with one surface rebuild per tick.
    void work(Matter& m){
        recent=0;
        if(room!=1||done)return;
        for(int i=0;i<amount();i++){
            int x=(i*13)%64,y=i/64;
            Point p={x*2,128+y*2,-5121};
            if(m.set({p,1,m.cell(p)?0:6},false))++recent;
        }
        m.rebuild();
    }
};
}
