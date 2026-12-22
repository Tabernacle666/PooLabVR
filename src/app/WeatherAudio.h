#pragma once
#include "WeatherField.h"
#include "BisonSound.h"
#include "TerrBench.h"
#include <xaudio2.h>
#if __has_include(<hrtfapoapi.h>)
#include <xapo.h> // IXAPO must be declared before the HRTF factory header.
#include <hrtfapoapi.h>
#define OASIS_WEATHER_NATIVE_HRTF 1
#else
#define OASIS_WEATHER_NATIVE_HRTF 0
#endif
#include <array>
#include <chrono>
#include <cmath>
#include <mutex>
#include <thread>

namespace OASIS {
// BETA only. Dedicated CPU producer + XAudio2 mixer; no render waits, no GPU
// resource, no audio per tree. XAPO HRTF uses Windows' native HRIR dataset.
class WeatherAudio {
    static constexpr unsigned Count=10,Block=1024,Rate=48000;
    struct Target {XMFLOAT3 direction{0,0,1};float gain{},gust{},brightness{1.f};unsigned kind{};double emission{},heard{};std::array<Lamar::Strike,6> feet{};};
    struct Snapshot {std::array<Target,Count> targets{};};
    std::mutex mutex_;
    Snapshot pending_{};
    std::array<std::optional<XMFLOAT3>,8> emitters_{};
    double nextSelection_{};
    float selectedRadius_{};
    std::jthread worker_;
    static Weather::Vec V(XMFLOAT3 p){return {p.x,p.y,p.z};}
    static Weather::Vec V4(XMFLOAT4 p){return {p.x,p.y,p.z};}
    static XMFLOAT3 P(Weather::Vec p){return {p.x,p.y,p.z};}
    static bool Occluded(Weather::Vec a,Weather::Vec b,const Weather::Obstacle& o){
        float lo=0.f,hi=1.f;const auto d=b-a;
        const float origin[3]{a.x,a.y,a.z},delta[3]{d.x,d.y,d.z};
        const float center[3]{o.center.x,o.center.y,o.center.z},half[3]{o.half.x,o.half.y,o.half.z};
        if(half[0]<=0.f||half[1]<=0.f||half[2]<=0.f)return false;
        for(unsigned k=0;k<3;++k){
            if(std::abs(delta[k])<1.e-6f){
                if(std::abs(origin[k]-center[k])>half[k])return false;
            }else{
                float x=(center[k]-half[k]-origin[k])/delta[k],y=(center[k]+half[k]-origin[k])/delta[k];
                if(x>y)std::swap(x,y);
                lo=std::max(lo,x);hi=std::min(hi,y);
                if(lo>=hi)return false;
            }
        }
        return hi>0.f&&lo<1.f;
    }
    struct Voice {
        IXAudio2SourceVoice* source{};
        IXAudio2SubmixVoice* submix{};
#if OASIS_WEATHER_NATIVE_HRTF
        IXAPOHrtfParameters* parameters{};
#endif
        std::array<std::array<float,Block>,3> buffers{};
        unsigned next{};
        uint32_t rng{1};
        float low{},slow{},high{},crackle{},gain{},bright{1.f},grain{},envelope{};
        double callPhase{},callClock{};
        float Noise(){
            rng^=rng<<13;rng^=rng>>17;rng^=rng<<5;
            return float(rng&0xffffffu)*(2.f/16777216.f)-1.f;
        }
        Lamar::Pressure pressure;
        void Fill(std::array<float,Block>& buffer,const Target& target){
            if(target.kind>=3u){
                const auto step=pressure.Step(target.emission,Block,Rate);
                const auto sector=(target.kind-3u)%4u;
                pressure.SetFeet(target.feet,target.heard);
                for(auto& sample:buffer){
                    gain+=.002f*(target.gain-gain);
                    sample=gain*pressure.Sample(step,sector,target.brightness);
                    if(target.kind<7u)sample+=pressure.Close(1./Rate,sector);
                }
                return;
            }
            for(float& sample:buffer){
                const float white=Noise();
                low+=.055f*(white-low);slow+=.003f*(white-slow);
                high+=.38f*(white-high);
                const float mid=high-low,air=white-high;
                // Independent, irregular leaf grains; no repeated audio loop.
                const float trigger=Noise();
                if(trigger>.9992f){
                    crackle=.18f+.55f*target.gust;grain=Noise();
                }
                crackle*=.982f;
                envelope+=.0009f*(std::abs(Noise())-envelope);
                const float rustle=mid*(.55f+.65f*target.gust)+air*(.12f+.23f*target.gust)+
                    low*.32f+crackle*(.55f*mid+.25f*grain);
                const float wind=low*.55f+slow*1.65f+mid*.12f;
                const float rain=air*.33f+mid*.65f+crackle*mid*.7f;
                float signal=target.kind==0?rustle:target.kind==2?rain:wind;
                if(target.kind==3u){
                    // Two gliding partials with a long pause between calls.
                    callClock+=1./Rate;
                    if(callClock>14.6)callClock-=14.6;
                    double t=callClock;
                    double f=91.+29.*std::sin(.94*t)+4.*std::sin(5.3*t);
                    callPhase+=6.283185307179586*f/Rate;
                    if(callPhase>6.283185307179586)callPhase-=6.283185307179586;
                    double gate=t<5.8?std::sin(3.141592653589793*t/5.8):0.;
                    signal=float(gate*gate*(.64*std::sin(callPhase)+.21*std::sin(2.*callPhase+.6*std::sin(t))));
                }else if(target.kind==4u){
                    signal=slow*1.9f+low*.71f+mid*.21f+crackle*mid*.38f;
                }
                // Rustle voices also ease in after a silent sector replacement.
                gain+=(target.kind==0u?.0002f:.0012f)*(target.gain-gain);
                bright+=.0008f*(target.brightness-bright);
                // Occluded sources lose their upper band, retain diffuse body.
                signal=signal*bright+low*.52f*(1.f-bright);
                sample=std::clamp(signal*gain*(.85f+.30f*envelope),-.2f,.2f);
            }
        }
        void Destroy(){
            if(source){source->DestroyVoice();source=nullptr;}
            if(submix){submix->DestroyVoice();submix=nullptr;}
#if OASIS_WEATHER_NATIVE_HRTF
            if(parameters){parameters->Release();parameters=nullptr;}
#endif
        }
    };
    void Run(std::stop_token stop){
        IXAudio2* engine{};IXAudio2MasteringVoice* master{};
        std::array<Voice,Count> voices{};
#if OASIS_WEATHER_NATIVE_HRTF
        HMODULE module=LoadLibraryExW(L"HrtfApo.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
        const auto create=module?reinterpret_cast<decltype(&CreateHrtfApo)>(GetProcAddress(module,"CreateHrtfApo")):nullptr;
#else
        HMODULE module{};
#endif
        bool quantum=false;
#if OASIS_WEATHER_NATIVE_HRTF && defined(XAUDIO2_1024_QUANTUM)
        quantum=SUCCEEDED(XAudio2Create(&engine,XAUDIO2_1024_QUANTUM));
#endif
        if(!engine&&FAILED(XAudio2Create(&engine)))engine=nullptr;
        if(engine&&SUCCEEDED(engine->CreateMasteringVoice(&master,2,Rate))){
            const WAVEFORMATEX format{WAVE_FORMAT_IEEE_FLOAT,1,Rate,Rate*4u,4,32,0};
            unsigned hrtfCount=0;
            for(unsigned i=0;i<Count;++i){
                auto& voice=voices[i];voice.rng=(i+1u)*0x9e3779b9u;
#if OASIS_WEATHER_NATIVE_HRTF
                if(quantum&&create){
                    HrtfApoInit init{};IXAPO* apo{};
                    if(SUCCEEDED(create(&init,&apo))&&apo){
                        if(SUCCEEDED(apo->QueryInterface(__uuidof(IXAPOHrtfParameters),reinterpret_cast<void**>(&voice.parameters)))){
                            XAUDIO2_EFFECT_DESCRIPTOR fx{apo,TRUE,2};
                            XAUDIO2_EFFECT_CHAIN chain{1,&fx};
                            XAUDIO2_SEND_DESCRIPTOR out{0,master};
                            XAUDIO2_VOICE_SENDS sends{1,&out};
                            if(FAILED(engine->CreateSubmixVoice(&voice.submix,1,Rate,0,0,&sends,&chain))){
                                voice.parameters->Release();voice.parameters=nullptr;
                            }
                        }
                        apo->Release();
                    }
                }
#endif
                if(voice.submix){
                    XAUDIO2_SEND_DESCRIPTOR out{0,voice.submix};
                    XAUDIO2_VOICE_SENDS sends{1,&out};
                    if(FAILED(engine->CreateSourceVoice(&voice.source,&format,0,1.f,nullptr,&sends)))voice.Destroy();
                }
                if(!voice.source)engine->CreateSourceVoice(&voice.source,&format,0,1.f);
                if(voice.source){
#if OASIS_WEATHER_NATIVE_HRTF
                    if(voice.parameters)++hrtfCount;
#endif
                    voice.source->Start();
                }
            }
            OutputDebugStringA(hrtfCount==Count?"OASIS weather: native HRTF active\n":
                hrtfCount?"OASIS weather: partial HRTF; remaining voices stereo\n":"OASIS weather: stereo fallback (HRTF unavailable)\n");
            Snapshot current{};
            while(!stop.stop_requested()){
                if(mutex_.try_lock()){current=pending_;mutex_.unlock();}
                for(unsigned i=0;i<Count;++i){
                    auto& voice=voices[i];if(!voice.source)continue;
                    const auto& target=current.targets[i];
                    const auto dir=Unit(target.direction);
#if OASIS_WEATHER_NATIVE_HRTF
                    if(voice.parameters){
                        // Engine +Z forward; HRTF is right-handed, -Z forward.
                        const HrtfPosition position{dir.x,dir.y,-dir.z};
                        voice.parameters->SetSourcePosition(&position);
                    }else
#endif
                    {
                        const float pan=std::clamp(dir.x,-1.f,1.f);
                        const float matrix[]{std::sqrt(.5f*(1.f-pan)),std::sqrt(.5f*(1.f+pan))};
                        voice.source->SetOutputMatrix(master,1,2,matrix);
                    }
                    XAUDIO2_VOICE_STATE state{};
                    voice.source->GetState(&state,XAUDIO2_VOICE_NOSAMPLESPLAYED);
                    // At most two submitted buffers, three immutable storage slots.
                    for(unsigned n=state.BuffersQueued;n<2u;++n){
                        auto& buffer=voice.buffers[voice.next];
                        voice.Fill(buffer,target);
                        XAUDIO2_BUFFER block{};
                        block.AudioBytes=uint32_t(sizeof(buffer));
                        block.pAudioData=reinterpret_cast<const BYTE*>(buffer.data());
                        if(FAILED(voice.source->SubmitSourceBuffer(&block)))break;
                        voice.next=(voice.next+1u)%unsigned(voice.buffers.size());
                    }
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
            }
        }else OutputDebugStringA("OASIS weather: audio output unavailable\n");
        for(auto& voice:voices)voice.Destroy();
        if(master)master->DestroyVoice();
        if(engine)engine->Release();
        if(module)FreeLibrary(module);
    }
public:
    WeatherAudio():worker_([this](std::stop_token stop){Run(stop);}){}
    ~WeatherAudio(){worker_.request_stop();if(worker_.joinable())worker_.join();}
    WeatherAudio(const WeatherAudio&)=delete;
    WeatherAudio& operator=(const WeatherAudio&)=delete;
    void Update(const FrameInput& input,const AtmosphereSettings& a,const TerrBenchFlora& flora,
                const BuildingCampus& building,bool enabled,std::optional<WorldPoint> whale={},
                std::array<float,2> wash={}){
        Snapshot snapshot{};
        const float radius=std::clamp(a.weatherRadius,3.f,112.f);
        const float tail=std::clamp(a.audioTail,0.f,30.f);
        const float audibleEnd=radius+tail;
        const auto head=V(input.head.p);
        const auto basis=Matrix(input.head);
        const auto right=TransformDirection({1,0,0},basis),up=TransformDirection({0,1,0},basis),
                   front=TransformDirection({0,0,1},basis);
        const auto relative=[&](Weather::Vec delta){const auto p=P(delta);return XMFLOAT3{Dot(p,right),Dot(p,up),Dot(p,front)};};
        std::array<Weather::Obstacle,5> obstacles{};
        for(unsigned i=0;i<obstacles.size();++i)obstacles[i]={V4(a.weatherCenters[i]),V4(a.weatherHalves[i])};
        const float rain=input.weatherRainEffective>=0.f?input.weatherRainEffective:a.weatherRain;
        const Weather::Settings settings{radius,std::clamp(input.weatherPhysicalIntensity,0.f,2.f),rain>0.f,a.weatherSnow>0.f};
        if(input.lamarActive){
            if(enabled&&input.focused&&!input.herdPaused){
                const auto eye=WorldPoint{head.x,head.y,head.z}+input.headResidual;
                const auto paths=Lamar::Paths(eye,input.herdTime,Lamar::population,building.Territory().Body());
                for(unsigned j=0;j<paths.size();++j){
                    const auto& p=paths[j];auto& t=snapshot.targets[j];
                    const auto dir=p.direction;
                    if(dir.Length()>.001)t.direction=relative({float(dir.x),float(dir.y),float(dir.z)});
                    t.kind=3u+j;t.gain=p.gain;t.brightness=p.presence;t.emission=p.emitted;
                    t.feet=p.feet;t.heard=input.herdTime;
                }
                snapshot.targets[8].kind=1;snapshot.targets[8].gain=.033f*a.windVolume;
                snapshot.targets[8].direction={-.8f,.1f,.4f};
                snapshot.targets[9].gain=.021f*a.windVolume;snapshot.targets[9].direction={.7f,.15f,.2f};
            }
        }else if(enabled&&input.focused&&input.earthBarrenKind){
            // No tree emitter traversal in a barren biome. The same rare
            // envelope controls the visible spindrift and the wind voice.
            for(auto& emitter:emitters_)emitter.reset();
            nextSelection_=0.;
            for(unsigned i=8;i<Count;++i){
                auto& target=snapshot.targets[i];
                const auto d=V(input.earthGustDirection)*(i==8?-1.f:1.f);
                target.direction=relative(d);target.kind=1u;
                target.gust=input.earthGust;
                target.brightness=input.earthBarrenKind==1u?.72f:.91f;
                target.gain=input.earthGust*a.windVolume*(i==8?.065f:.023f);
            }
        }else if(enabled&&input.focused){
            if(input.weatherTime>=nextSelection_||std::abs(radius-selectedRadius_)>.5f){
                // Keep prior sources inside to allow a muffled exterior instead of silence.
                if(input.forestExterior||selectedRadius_==0.f){
                    const auto candidates=flora.WeatherEmitters(building,input.head.p,std::min(112.f,audibleEnd));
                    // A selected tree is a world-fixed voice: do not jump to
                    // a better-scoring neighbor during its audible tail.
                    for(auto& emitter:emitters_)
                        if(emitter&&Weather::Len(V(*emitter)-head)>=audibleEnd)emitter.reset();
                    for(unsigned i=0;i<emitters_.size();++i){
                        if(emitters_[i]||!candidates[i])continue;
                        bool duplicate=false;
                        for(const auto& other:emitters_)
                            if(other&&Weather::Len(V(*other)-V(*candidates[i]))<.05f)duplicate=true;
                        if(!duplicate)emitters_[i]=candidates[i];
                    }
                }
                nextSelection_=input.weatherTime+.20;selectedRadius_=radius;
            }
            for(unsigned i=0;i<emitters_.size();++i){
                if(!emitters_[i])continue;
                const auto p=V(*emitters_[i]),delta=p-head;
                const float distance=Weather::Len(delta);
                if(distance>=audibleEnd)continue;
                const float audioWeight=tail>0.f?1.f-Weather::Smooth(radius,audibleEnd,distance):1.f;
                const auto field=Weather::Evaluate(p,head,input.weatherTime,settings,obstacles,audioWeight);
                bool blocked=!input.forestExterior;
                for(const auto& o:obstacles)blocked=blocked||Occluded(head,p,o);
                auto& target=snapshot.targets[i];
                target.direction=relative(delta);target.kind=0;target.gust=field.gust;
                target.brightness=blocked?.20f:std::clamp(1.f-distance*.009f,.35f,1.f);
                // Residual rustling, then coherent traveling gusts. Bounded total gain.
                target.gain=(.016f+.075f*field.flutter+.035f*field.gust)*field.weight*
                    (blocked?.15f:1.f)/(1.f+.075f*distance)*a.windVolume;
            }
            const auto field=Weather::Evaluate(head,head,input.weatherTime,settings,obstacles);
            const float speed=Weather::Len(field.wind)*Weather::WindScale(input.head.p.y-a.center.y);
            for(unsigned i=8;i<Count;++i){
                auto& target=snapshot.targets[i];
                const float sign=i==8?1.f:-1.f;
                const Weather::Vec dir{sign*(field.wind.x+.35f),settings.rain?.9f:.2f,sign*(field.wind.z+.15f)};
                target.direction=relative(dir);target.gust=field.gust;
                target.kind=settings.rain?2u:1u;
                target.brightness=input.forestExterior?1.f:.22f;
                target.gain=(settings.rain?(.012f+.058f*std::sqrt(std::clamp(rain,0.f,1.f))):std::min(.045f,.004f+.004f*speed))*
                    (input.forestExterior?1.f:.10f)*(settings.rain?a.rainVolume:a.windVolume)*(1.f+.45f*input.weatherStorm);
            }
        }
        if(enabled&&input.focused&&MarineSurvey::enabled){
            const auto rel=WorldPoint{input.head.p.x,input.head.p.y,input.head.p.z}+
                input.headResidual-building.Territory().Body().center;
            if(const auto* site=MarineSurvey::Find(rel)){
                const auto q=site->Local(rel);
                const double t=input.worldTime>=0.?input.worldTime:input.time;
                const float wet=float(std::clamp((MarineSurvey::Wave(q.x,q.z,t)-q.y+.045)/.09,0.,1.));
                for(auto& target:snapshot.targets){
                    target.gain*=1.f-.94f*wet;
                    target.brightness*=1.f-.96f*wet;
                }
                for(unsigned i=8;i<Count;i++){
                    auto& target=snapshot.targets[i];
                    target.gain+=wet*a.windVolume*(.043f+.009f*float(std::sin(t*.82+i)));
                    if(wet>.5f){
                        target.kind=4u;target.direction={i==8?-1.f:1.f,-.25f,.47f};
                        target.gain+=wet*a.windVolume*.18f*wash[i-8];
                        target.brightness=.28f+.56f*wash[i-8];
                    }
                }
                if(wet>.5f&&whale){
                    const auto d=*whale-building.Territory().Body().center-rel;
                    auto& sound=snapshot.targets[7];
                    sound.direction=relative({float(d.x),float(d.y),float(d.z)});
                    sound.gain=wet*a.windVolume*.068f/(1.f+float(d.Length())*.052f);
                    sound.brightness=1.f;sound.kind=3u;
                }
            }
        }
        // Never wait on the graphics thread. A missed update retains the prior snapshot.
        if(mutex_.try_lock()){pending_=snapshot;mutex_.unlock();}
    }
};
}
#undef OASIS_WEATHER_NATIVE_HRTF
