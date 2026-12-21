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
        {30,20,15,11,9,7,6,4,3,2},
        {1,8,32,128,256,512,1024,2048,4096,8192},
        {1,4,8,16,32,128,512,1024,4096,8192}};
    static constexpr const char* names[]={"relief","grain","tunnel"};
    int room{},level{},frames{},late{},samples{},warm{},serial{};
    double previous=-1,elapsed{},cpu{},gpu{},worst{},age{};
    uint64_t triangles{},faces{},draws{},edits{},recent{},volume{},removed{},cursor{};
    float pixelError=1.1f;
    bool done{};
    std::string csv;
    int amount()const{return loads[room][level];}
    float error(float normal)const{return room==0?amount()*.1f:normal;}
    V camera()const{
        if(room==0)return {0,.235f,-4.56f};
        if(room==1)return {0,.16f,-4.82f};
        // Horizontal bore in undisturbed bedrock away from the entrance.
        return {20.48f,.512f,.68f};
    }
    void begin(){
        *this=Bench{};
        auto time=std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
        csv="OASIS_STRATES_02,"+std::to_string(time)+",72,1mm\n"
            "test,level,load,seconds,frames,fps,late,worst_ms,cpu_ms,gpu_ms,faces,triangles_per_eye,draws,edits,width,height,mg2_px,removed_mm3,exit\n";
    }
    int width{},height{};
    void finish(const char* why,bool next){
        char line[384],timing[40]="";
        if(samples)std::snprintf(timing,sizeof timing,"%.3f",gpu/samples);
        int n=std::max(1,frames);
        std::snprintf(line,sizeof line,"%s,%d,%d,%.4f,%d,%.2f,%d,%.3f,%.3f,%s,%llu,%llu,%llu,%llu,%d,%d,%.1f,%llu,%s\n",
            names[room],level,amount(),elapsed,frames,elapsed>0?frames/elapsed:0.,late,worst,cpu/n,timing,
            (unsigned long long)(faces/n),(unsigned long long)(triangles/n),(unsigned long long)(draws/n),
            (unsigned long long)edits,width,height,double(pixelError),(unsigned long long)volume,why);
        csv+=line;++serial;
        if(next||level+1==levels){cursor=0;level=0;if(room==2){done=true;return;}++room;}else ++level;
        previous=-1;frames=late=samples=warm=0;cpu=gpu=elapsed=worst=age=0;
        faces=triangles=draws=edits=recent=volume=removed=0;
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
        cpu+=cpuMs;edits+=recent;volume+=removed;
        if(gpuMs>=0){gpu+=gpuMs;++samples;}
        faces+=load.faces;triangles+=load.triangles;draws+=load.draws;
        bool slow=elapsed>=.48&&(frames/elapsed<62.||late*5>frames);
        if(slow)finish("saturated",true);
        else if(elapsed>=1.15)finish(level+1==levels?"ceiling":"step",false);
    }
    // Every address is new. Drill successive 32 mm bricks in 1 mm
    // increments. Whole bricks in the parallel bore use exactly the same
    // mineral law and count only solid grains, excluding intrinsic pores.
    void work(Matter& m){
        recent=removed=0;
        if(done||room==0)return;
        if(room==2&&cursor==0){
            for(int i:{19,20})m.set({{i*1024,0,0},1024,0},false);
        }
        for(int i=0;i<amount();i++,cursor++){
            if(room==1){
                auto t=int(cursor/32768),j=int(cursor%32768);
                Point at={-64+(t%4)*32+j%32,96+((t/4)%4)*32+(j/32)%32,-5121-(t/16)*32-j/1024};
                if(m.set({at,1,0},false)){++recent;++removed;}
            }else{
                int n=int(cursor);
                Point at={19968+(n%32)*32,((n/32)%32)*32,-32-(n/1024)*32};
                if(!Matter::inside(at))break;
                if(m.set({at,32,0},false)){
                    ++recent;removed+=32768;
                    for(int d=0;d<6;d++)removed-=Grain::holeCount(Grain::variant(at,d));
                }
            }
        }
        m.rebuild();
    }
};
}
