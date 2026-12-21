#pragma once
#include <aaudio/AAudio.h>
#include <android/asset_manager.h>
#include "../maree/Game.h"
#include "../museum/Trials.h"

namespace OASIS::Maree {
class Sound {
    AAudioStream* stream{};
    static constexpr int rate=48000;
    struct Direction { std::atomic<float> x{},back{},gain{}; };
    Direction direction[4];
    Ears ears[4];
    Guide guide;
    Choir* choir{};
    std::atomic<int> cue{},effect{},start{-2};
    std::atomic<float> goal{54}, wind{}, note{440};
    std::atomic<bool> gallery{}, silent{true},voiceOff{};
    int lastCue{}, spoken{}, hit{};
    double lastEvent=-1;
    V impact{};
    float phase{},motor=54,blast{},chime{},chimePhase{},hz=660;
    float drift{},tone{},noiseLow{},level{},voiceLevel{},tail[2][4811]{};
    unsigned head{};
    uint32_t random=91;

    static aaudio_data_callback_result_t render(AAudioStream*,void* context,void* output,int32_t count){
        auto& s=*static_cast<Sound*>(context);
        auto* samples=static_cast<float*>(output);
        float target=s.goal.load(), air=s.wind.load(), pitch=s.note.load();
        bool exhibition=s.gallery.load(), muted=s.silent.load(), quiet=s.voiceOff.load();
        float x[4],rear[4],gain[4];
        for(int j=0;j<4;j++){
            x[j]=s.direction[j].x.load();
            rear[j]=s.direction[j].back.load();
            gain[j]=s.direction[j].gain.load();
        }
        if(auto c=s.cue.exchange(0)){s.hz=c==4?1100.f:c==5?pitch*2:660.f;s.chime=.32f;}
        if(auto e=s.effect.exchange(0)) s.blast=e==1?1.f:.27f;
        if(int id=s.start.exchange(-2);id!=-2){s.guide.clip=id;s.guide.pos=0;}
        for(int j=0;j<count;j++){
            s.random=s.random*1664525u+1013904223u;
            float noise=float(s.random>>8)/8388608.f-1;
            s.noiseLow+=.065f*(noise-s.noiseLow);
            s.motor+=.001f*(target-s.motor);
            auto step=[](float& p,float f){p+=f*tau/rate;if(p>tau)p-=tau;};
            step(s.phase,s.motor);step(s.chimePhase,s.hz);step(s.drift,.157f);step(s.tone,pitch);
            float a=s.phase, b=s.tone;
            float engine=exhibition?.04f*(std::sin(b)+.31f*std::sin(2*b+s.drift)):
                .048f*(std::sin(a)+.45f*std::sin(3*a)+.27f*std::sin(6*a)+.16f*std::sin(12*a));
            float water=air*(s.noiseLow*2+.24f*noise)*(.78f+.22f*std::sin(s.drift));
            float event=(noise*.34f+std::sin(a*2)*.3f)*s.blast;
            s.blast*=.99979f;s.chime*=.99967f;
            s.voiceLevel+=.003f*((quiet?0.f:1.f)-s.voiceLevel);
            float voice=muted?0.f:s.guide.next()*s.voiceLevel*.84f;
            float l=0,r=0;
            float inputs[]={engine,water,event,voice};
            for(int i=0;i<4;i++) s.ears[i].mix(inputs[i]*gain[i],x[i],rear[i],l,r);
            auto chorus=s.choir->next();
            if(exhibition){l+=chorus.l;r+=chorus.r;}
            float bell=s.chime*std::sin(s.chimePhase);
            l+=bell;r+=bell;
            auto i=s.head%3917, k=s.head%4811; ++s.head;
            float u=s.tail[0][i], v=s.tail[1][k];
            s.tail[0][i]=r+.21f*v; s.tail[1][k]=l+.21f*u;
            s.level+=.003f*((muted?0.f:1.f)-s.level);
            *samples++=std::clamp((l+.095f*u)*s.level,-1.f,1.f);
            *samples++=std::clamp((r+.095f*v)*s.level,-1.f,1.f);
        }
        return AAUDIO_CALLBACK_RESULT_CONTINUE;
    }
public:
    bool open(AAssetManager* manager,Choir& source){
        choir=&source;
        if(auto* file=AAssetManager_open(manager,"guide.adpcm",AASSET_MODE_BUFFER)){
            bool ok=guide.load(static_cast<const unsigned char*>(AAsset_getBuffer(file)),AAsset_getLength(file));
            QUEST_LOG("Guide FR %s",ok?"ready":"unavailable");
            AAsset_close(file);
        }
        AAudioStreamBuilder* b=nullptr;
        if(AAudio_createStreamBuilder(&b)!=AAUDIO_OK) return false;
        AAudioStreamBuilder_setFormat(b,AAUDIO_FORMAT_PCM_FLOAT);
        AAudioStreamBuilder_setChannelCount(b,2);
        AAudioStreamBuilder_setSampleRate(b,rate);
        AAudioStreamBuilder_setPerformanceMode(b,AAUDIO_PERFORMANCE_MODE_LOW_LATENCY);
        AAudioStreamBuilder_setDataCallback(b,render,this);
        auto result=AAudioStreamBuilder_openStream(b,&stream);
        AAudioStreamBuilder_delete(b);
        if(result==AAUDIO_OK) result=AAudioStream_requestStart(stream);
        QUEST_LOG("Spatial stereo 48000 Hz status %d",int(result));
        return result==AAUDIO_OK;
    }
    void pause(){silent=true;}
    unsigned lastDig{};
    void play(const Game& g){
        auto& m=g.museum;
        gallery=m.active;
        silent=m.active&&m.suspended;
        voiceOff=m.muted;
        if(spoken!=m.soundId){spoken=m.soundId;start=m.clip;}
        auto locate=[&](int i,V delta,float amplitude){
            auto v=m.fixed()?delta.unit():g.seat.relative.inv().turn(delta.unit());
            direction[i].x=v.x;direction[i].back=std::max(0.f,v.z);direction[i].gain=amplitude;
        };
        if(g.portal.active()){
            voiceOff=true;
            goal=43.f;wind=.008f;
            locate(0,{0,0,-1},.07f);locate(1,{.3f,0,-1},1);locate(3,{0,0,-1},0);
            auto& p=g.portal;
            locate(2,p.hit.valid?g.rig.inv().turn(p.hit.point-g.camera):V{0,0,-1},.65f);
            if(lastDig!=p.clicks){lastDig=p.clicks;effect=1;}
            return;
        }
        if(g.ride.active){
            auto& r=g.ride;
            goal=float(r.red.Rpm()/60.);
            wind=.009f+float(std::abs(r.red.speed))*.002f;
            locate(0,g.rig.inv().turn(V{0,.45f,0}-g.camera),r.menu?.18f:1.35f);
            locate(1,{.3f,0,-1},1);locate(2,{0,0,-1},.8f);locate(3,{0,0,-1},0);
            if(g.seat.cue!=lastCue){lastCue=g.seat.cue;if(lastCue)cue=lastCue;}
            return;
        }
        if(m.active){
            float t=float(m.time),side=m.room%2?-1.f:1.f;
            static constexpr float notes[]={164.81f,220.f,293.66f,246.94f,329.63f,196.f};
            note=notes[(std::max(0,m.room)+int(t/2)+m.score)%6];
            locate(0,{std::cos(t*.81f),.1f,std::sin(t*.81f)},1);
            locate(1,{-std::cos(t*.57f),0,-.7f},1);
            locate(2,{m.hitX,m.hitY,-1},.45f);
            locate(3,{side*.85f*std::cos(.45f*t),.05f,-.58f},1);
            wind=.012f;
            if(hit!=m.hitId){hit=m.hitId;cue=5;effect=2;}
            return;
        }
        auto relative=[&](V p){return g.rig.inv().turn((p-g.camera)*(1/g.scale))-g.seat.offset;};
        if(g.seat.cue!=lastCue){lastCue=g.seat.cue;if(lastCue)cue=lastCue;}
        goal=g.mode==Flight?42+1.9f*g.pilot.velocity.len():g.mode==Walk?27.f:54.f;
        wind=g.mode==Flight?.055f:.035f;
        auto ship=g.mode==Flight?V{-.25f,-.6f,1}:relative(g.pilot.ship);
        locate(0,ship,g.mode==Flight?1.f:.28f+.72f/(1+.18f*ship.len()));
        locate(1,g.outside()?relative({g.w.river(g.camera.z),g.w.sea(),g.camera.z}):V{.9f,.2f,-.45f},1);
        if(g.w.visual<lastEvent) lastEvent=-1;
        for(const auto& e:g.w.effects) if(e.born>lastEvent){
            lastEvent=e.born; impact=e.a;
            effect=e.type==1||e.type==5?1:2;
        }
        auto d=relative(impact);
        locate(2,d,.25f+.75f/(1+.04f*d.len()));
        locate(3,{},0);
    }
    ~Sound(){if(stream){AAudioStream_requestStop(stream);AAudioStream_close(stream);}}
};
}
