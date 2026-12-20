#pragma once
#include <aaudio/AAudio.h>
#include "../maree/Game.h"
namespace OASIS::Maree {
class Sound {
    AAudioStream* stream{};
    static constexpr int rate=48000;
    std::atomic<float> goal{54},wind{},balance{};
    std::atomic<int> cue{},effect{};
    int lastCue{};
    double lastEvent=-1;
    float phase{},motor=54,blast{},chime{},chimePhase{},hz=660;
    uint32_t random=91;
    static aaudio_data_callback_result_t render(AAudioStream*,void* context,void* output,int32_t count){
        auto& s=*static_cast<Sound*>(context);
        auto* samples=static_cast<float*>(output);
        float target=s.goal.load(), air=s.wind.load(), pan=s.balance.load();
        if(auto c=s.cue.exchange(0)){s.hz=c==4?1100.f:660.f;s.chime=.36f;}
        if(auto e=s.effect.exchange(0)) s.blast=e==1?1.f:.27f;
        for(int j=0;j<count;j++){
            s.random=s.random*1664525u+1013904223u;
            float noise=float(s.random>>8)/8388608.f-1;
            s.motor+=.001f*(target-s.motor);
            s.phase+=s.motor*tau/rate;
            s.chimePhase+=s.hz*tau/rate;
            if(s.phase>tau)s.phase-=tau;
            if(s.chimePhase>tau)s.chimePhase-=tau;
            float mix=std::sin(s.phase)*.035f+noise*air+s.chime*std::sin(s.chimePhase);
            float fx=noise*s.blast*.38f;
            s.blast*=.99979f;s.chime*=.99946f;
            *samples++=std::clamp(mix+fx*(1-pan),-1.f,1.f);
            *samples++=std::clamp(mix+fx*(1+pan),-1.f,1.f);
        }
        return AAUDIO_CALLBACK_RESULT_CONTINUE;
    }
public:
    void open(){
        AAudioStreamBuilder* b=nullptr;
        if(AAudio_createStreamBuilder(&b)!=AAUDIO_OK) return;
        AAudioStreamBuilder_setFormat(b,AAUDIO_FORMAT_PCM_FLOAT);
        AAudioStreamBuilder_setChannelCount(b,2);
        AAudioStreamBuilder_setSampleRate(b,rate);
        AAudioStreamBuilder_setPerformanceMode(b,AAUDIO_PERFORMANCE_MODE_LOW_LATENCY);
        AAudioStreamBuilder_setDataCallback(b,render,this);
        auto result=AAudioStreamBuilder_openStream(b,&stream);
        AAudioStreamBuilder_delete(b);
        if(result==AAUDIO_OK) AAudioStream_requestStart(stream);
    }
    void play(const Game& g){
        if(g.seat.cue!=lastCue){lastCue=g.seat.cue;if(lastCue)cue=lastCue;}
        goal=g.mode==Flight?42+1.9f*g.pilot.velocity.len():g.mode==Walk?27.f:54.f;
        wind=g.mode==Flight?.042f:.009f;
        for(const auto& e:g.w.effects) if(e.born>lastEvent){
            lastEvent=e.born;
            balance=.65f*dot((e.a-g.camera).unit(),g.rig.turn({1,0,0}));
            effect=e.type==1||e.type==5?1:2;
        }
    }
    ~Sound(){if(stream){AAudioStream_requestStop(stream);AAudioStream_close(stream);}}
};
}
