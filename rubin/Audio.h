#pragma once
#include "Race.h"
#include <atomic>
#ifdef __ANDROID__
#include <aaudio/AAudio.h>
#endif
namespace OASIS::Rubin {
// Original four-bar electro sequence, 144 BPM. No allocations or locks on AAudio.
struct Synth {
    std::atomic<float> speed{},boost{},impact{},volume{},song{};
    std::atomic<int> filter{};
    float tone{},bass{},lead{},phase{},level{},music{},motor{},rush{},thud{},low[2]{},mid[2]{};
    unsigned rng=934,tick{};
    void update(const Race& g,bool focus){
        volume=focus?1.f:0.f;
        song=g.music?1.f:0.f;filter=g.filter;
        speed=g.menu&&!g.bench.active?0:g.ship.speed/1200.f;
        boost=g.ship.boost>0?1.f:0.f;
        impact=g.ship.scrape;
    }
    void mix(float* dst,int frames){
        float v=speed.load(),b=boost.load(),gain=volume.load(),tune=song.load();
        float crash=impact.load();
        constexpr float alpha[]={1,.64908f,.40762f,.23033f};
        float a=alpha[filter.load()];
        auto wave=[](float& p,float hz){
            p+=tau*hz/48000;
            if(p>tau)p-=tau;
            return std::sin(p);
        };
        for(int i=0;i<frames;i++){
            rng=rng*1664525u+1013904223u;
            float noise=float(rng>>8)/8388608-1;
            motor+=(v-motor)*.001f;rush+=(b-rush)*.002f;thud+=(crash-thud)*.003f;
            level+=(gain-level)*.003f;music+=(tune-music)*.002f;
            float f=53+motor*(118+55*motor);
            float drive=(wave(phase,f)+.32f*std::sin(phase*3)+.14f*std::sin(phase*7))*(.014f+.06f*motor)
                +noise*(.018f*motor+.025f*rush+.28f*thud)+rush*.047f*wave(tone,f*2.03f);
            constexpr float root[]={55,43.654f,65.406f,49};
            constexpr float arp[]={4,6,8,9,12,8,6,4,8,12,9,6,8,6,4,3};
            int step=tick/5000;
            float u=(tick%5000)/5000.f,beat=(step%4+u)*.25f;
            float key=root[step/16];
            float kick=.21f*std::sin(beat*136+22*(1-std::exp(-beat*31)))*std::exp(-beat*6);
            float hat=noise*(step%4==2?.092f:.031f)*std::exp(-u*11);
            float snare=step%8==4?.126f*noise*std::exp(-u*4):0;
            float sub=wave(bass,key*(step%4==3?2:1))*.13f*smooth(beat*5);
            float top=wave(lead,key*arp[step%16])*(.062f+.026f*std::sin(lead*2))*std::exp(-u*3)*smooth(u*29);
            float mono=drive+music*(kick+hat+snare+sub);
            for(int j=0;j<2;j++){
                float x=mono+top*music*((step+j)%2?1.f:.54f);
                mid[j]+=a*(x-mid[j]);low[j]+=a*(mid[j]-low[j]);
                *dst++=std::clamp(level*low[j],-1.f,1.f);
            }
            tick=(tick+1)%320000;
        }
    }
#ifdef __ANDROID__
    AAudioStream* stream{};
    void open(){
        AAudioStreamBuilder* builder=nullptr;
        if(AAudio_createStreamBuilder(&builder)!=AAUDIO_OK)return;
        AAudioStreamBuilder_setFormat(builder,AAUDIO_FORMAT_PCM_FLOAT);
        AAudioStreamBuilder_setChannelCount(builder,2);
        AAudioStreamBuilder_setSampleRate(builder,48000);
        AAudioStreamBuilder_setPerformanceMode(builder,AAUDIO_PERFORMANCE_MODE_LOW_LATENCY);
        AAudioStreamBuilder_setDataCallback(builder,[](AAudioStream*,void* context,void* data,int32_t count) -> aaudio_data_callback_result_t {
            static_cast<Synth*>(context)->mix(static_cast<float*>(data),count);
            return AAUDIO_CALLBACK_RESULT_CONTINUE;
        },this);
        auto result=AAudioStreamBuilder_openStream(builder,&stream);
        AAudioStreamBuilder_delete(builder);
        if(result==AAUDIO_OK)result=AAudioStream_requestStart(stream);
        QUEST_LOG("Rubin AAudio %d",int(result));
    }
    ~Synth(){if(stream){AAudioStream_requestStop(stream);AAudioStream_close(stream);}}
#endif
};
}
