#pragma once
#include "ObjectCausality.h"
#include <xaudio2.h>
#include <memory>

namespace OASIS::Objects94 {
class Sound {
    static constexpr unsigned rate=24000;
    enum Clip { Hiss,Boil,Crash,Snip,Click,Tap,Clips };
    IXAudio2* engine_{};
    IXAudio2MasteringVoice* out_{};
    IXAudio2SourceVoice* voice_[Clips]{};
    std::vector<int16_t> samples_[Clips];
    float last_[2]{};
public:
    Sound(){
        if(FAILED(XAudio2Create(&engine_))||FAILED(engine_->CreateMasteringVoice(&out_)))return;
        const WAVEFORMATEX format{WAVE_FORMAT_PCM,1,rate,rate*2,2,16,0};
        unsigned seed=4;
        for(int k=0;k<Clips;++k){
            if(FAILED(engine_->CreateSourceVoice(&voice_[k],&format)))continue;
            auto& buf=samples_[k];buf.resize(k<=Boil?rate:rate/2);
            double low=0;
            for(unsigned i=0;i<buf.size();++i){
                double t=double(i)/rate;
                seed=seed*1664525u+1013904223u;
                double noise=double(seed>>16)/32768.-1.;
                low+=.12*(noise-low);
                double value=noise-low;
                if(k==Boil)value=low*(1.+.43*std::sin(t*62.83));
                if(k==Crash)value=(noise+.25*std::sin(18435*t)+.32*std::sin(27444*t))*std::exp(-8*t);
                if(k==Snip)value=(noise+std::sin(3851*t))*std::exp(-65*t);
                if(k==Click)value=(low+std::sin(6700*t))*std::exp(-90*t);
                if(k==Tap)value=(low+std::sin(811*t))*std::exp(-29*t);
                buf[i]=int16_t(value*9500.);
            }
            if(k<=Boil){voice_[k]->SetVolume(0.f);Play(Clip(k));}
        }
    }
    ~Sound(){
        for(auto v:voice_)if(v)v->DestroyVoice();
        if(out_)out_->DestroyVoice();
        if(engine_)engine_->Release();
    }
    Sound(const Sound&)=delete;
    Sound& operator=(const Sound&)=delete;
    void Play(Clip k){
        auto* v=voice_[k];if(!v)return;
        XAUDIO2_BUFFER b{};b.AudioBytes=UINT32(samples_[k].size()*2);
        b.pAudioData=reinterpret_cast<const BYTE*>(samples_[k].data());
        if(k<=Boil)b.LoopCount=XAUDIO2_LOOP_INFINITE;
        else b.Flags=XAUDIO2_END_OF_STREAM;
        v->Stop();v->FlushSourceBuffers();v->SubmitSourceBuffer(&b);v->Start();
    }
    void Event(Result e){
        if(e==Result::None)return;
        Play(e==Result::Break?Crash:e==Result::Sever?Snip:e==Result::Join||e==Result::Switch?Click:Tap);
    }
    void Ambient(float hiss,float boil){
        float levels[]{hiss,boil};
        for(int k=0;k<2;++k)if(voice_[k]&&std::abs(last_[k]-levels[k])>.0001f){
            last_[k]=levels[k];voice_[k]->SetVolume(levels[k]);
        }
    }
};
}
