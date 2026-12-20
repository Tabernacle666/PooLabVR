#pragma once
#include "../maree/Museum.h"
#include "Spatial.h"
#include <atomic>
#include <memory>

namespace OASIS::Maree {
// A bounded SPSC PCM queue. The expensive mix runs on the measured thread.
// AAudio only consumes ready samples. It never waits for a slow benchmark frame.
struct Choir {
    struct Pair {float l{},r{};};
    static constexpr int capacity=4096, maxGroups=2048;
    std::array<Pair,capacity> buffer{};
    std::atomic<unsigned> written{},read{};
    std::atomic<bool> enabled{};
    struct Voice {Ears ears;float phase{};};
    std::unique_ptr<Voice[]> voices;
    unsigned block{};
    void reset(){enabled=false; voices.reset(); block=0;}
    Pair next(){
        auto i=read.load(std::memory_order_relaxed);
        auto end=written.load(std::memory_order_acquire);
        if(i==end)return {};
        if(!enabled.load(std::memory_order_relaxed)){read.store(end);return {};}
        Pair p=buffer[i%capacity];
        read.store(i+1,std::memory_order_release);
        return p;
    }
    bool mix(Museum& m){
        if(!voices)voices=std::make_unique<Voice[]>(maxGroups);
        const int count=m.quantity(), groups=(count+15)/16;
        if(groups>maxGroups)return false;
        // 667 + 667 + 666 samples at 48 kHz per three 72 Hz ticks.
        int frames=block++%3==2?666:667;
        Pair out[667]{};
        static constexpr float tones[]={130.81f,196.f,261.63f,293.665f,329.63f,392.f,493.88f,523.25f};
        double start=Museum::clock();
        float gain=.087f/std::sqrt(float(groups));
        for(int k=0;k<groups;k++){
            auto& v=voices[k];
            float a=tau*(k*.618034f)+float(m.time)*.45f;
            float amp=0,pan=0,back=0;
            for(int j=0;j<16 && k*16+j<count;j++){
                float theta=a+.008f*(j-7.5f);
                float power=1+.48f*std::sin(float(m.time)*.93f+k*.93f+j*.18f);
                amp+=power;
                pan+=std::sin(theta)*power;
                back+=std::max(0.f,std::cos(theta))*power;
            }
            pan/=amp;back/=amp;
            float step=tau*tones[k%8]*(1.f+.003f*std::sin(k*7.f))/48000;
            float volume=gain*amp/std::min(16,count);
            if(v.ears.pos==0)v.phase=std::fmod(k*2.4f,tau);
            for(int j=0;j<frames;j++){
                float x=std::sin(v.phase);
                // Shared breathy harmonic per group, with individual interaural delays.
                v.ears.mix(volume*x*(1.f-.41f*x*x),pan,back,out[j].l,out[j].r);
                v.phase+=step;
                if(v.phase>tau)v.phase-=tau;
            }
            if((k&31)==31 && Museum::clock()-start>.023)return false;
        }
        auto w=written.load(std::memory_order_relaxed);
        if(w-read.load(std::memory_order_acquire)+frames<=capacity){
            for(int i=0;i<frames;i++)buffer[(w+i)%capacity]=out[i];
            written.store(w+frames,std::memory_order_release);
        }
        enabled=true;
        m.workers=groups;
        return true;
    }
};

// CPU agents steer around neighbours in a uniform grid, leaving a central aperture.
// Only a bounded representative sample is sent to the GPU.
struct Colony {
    struct Ant {float x,y,vx,vy;int next;};
    static constexpr int side=192, displayed=8192;
    std::vector<Ant> ants;
    std::vector<int> head;
    double last{};
    int visible{};
    void reset(){ants.clear();last=0;visible=0;}
    static int cell(float p){return std::clamp(int((p+1)*.5f*side),0,side-1);}
    bool update(Museum& m){
        double start=Museum::clock();
        int count=m.quantity();
        if(!ants.capacity())ants.reserve(Museum::loads[8][levels-1]);
        if(int(ants.size())>count)ants.resize(count);
        head.assign(side*side,-1);
        float dt=float(std::clamp(m.time-last,0.,.04));
        last=m.time;
        for(int i=0;i<count;i++){
            if(i>=int(ants.size())){
                float a=2.399963f*i,r=.22f+.7f*std::fmod(i*.75487766f,1.f);
                ants.push_back({r*std::cos(a),r*std::sin(a),0,0,-1});
            }
            auto& p=ants[i];
            auto& first=head[cell(p.x)+side*cell(p.y)];
            p.next=first; first=i;
        }
        // Read a single position snapshot. Limit neighbourhood work even at high density.
        for(int i=0;i<count;i++){
            auto& p=ants[i];
            int x=cell(p.x),y=cell(p.y);
            float dx=0,dy=0;
            int left=12;
            for(int v=std::max(0,y-1);v<=std::min(side-1,y+1) && left;v++)
                for(int u=std::max(0,x-1);u<=std::min(side-1,x+1) && left;u++)
                    for(int j=head[v*side+u];j>=0 && left;j=ants[j].next){
                        if(i==j)continue;
                        --left;
                        float a=p.x-ants[j].x,b=p.y-ants[j].y;
                        float push=std::max(0.f,1.f-(a*a+b*b)*10000.f);
                        dx+=a*push;dy+=b*push;
                    }
            float ring=.51f+.19f*std::sin(float(m.time)*.94f+float(i%7)*.9f);
            float pull=ring-std::sqrt(p.x*p.x+p.y*p.y);
            float spin=(i&1)?.54f:-.44f;
            p.vx+=dt*6.f*(p.x*pull-p.y*spin+dx*26-p.vx);
            p.vy+=dt*6.f*(p.y*pull+p.x*spin+dy*26-p.vy);
            if((i&1023)==1023 && Museum::clock()-start>.023)return false;
        }
        for(auto& p:ants){p.x+=dt*p.vx;p.y+=dt*p.vy;}
        visible=std::min(displayed,count);
        m.workers=count;
        return true;
    }
    void write(void* dst) const {
        for(int i=0;i<visible;i++){
            auto& p=ants[i];
            float v[]={p.x,p.y,p.vx,p.vy};
            std::memcpy(static_cast<unsigned char*>(dst)+i*sizeof v,v,sizeof v);
        }
    }
};
}
