#pragma once

#include <xaudio2.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace OASIS {

// The voices share the same output setup as OASIS's other XAudio2 emitters.
class BookAudio {
    static constexpr unsigned Rate=24000;
    IXAudio2* audio_{};
    IXAudio2MasteringVoice* output_{};
    IXAudio2SourceVoice* voice_{};
    std::array<std::array<int16_t,Rate/4>,3> clips_{};
    unsigned channels_{};
public:
    BookAudio() {
        if(FAILED(XAudio2Create(&audio_)))return;
        if(FAILED(audio_->CreateMasteringVoice(&output_)))return;
        XAUDIO2_VOICE_DETAILS details{};
        output_->GetVoiceDetails(&details);
        channels_=details.InputChannels;
        const WAVEFORMATEX format{WAVE_FORMAT_PCM,1,Rate,Rate*2,2,16,0};
        if(FAILED(audio_->CreateSourceVoice(&voice_,&format)))return;
        voice_->Start();
        uint32_t seed=1668;
        for(unsigned clip=0;clip<clips_.size();++clip){
            float low{},last{};
            auto& samples=clips_[clip];
            for(unsigned i=0;i<samples.size();++i){
                seed=1664525u*seed+1013904223u;
                const float noise=float(seed>>16u)/32768.f-1.f;
                low+=.15f*(noise-low);
                const float age=float(i)/Rate;
                const float swell=std::min(1.f,age*95.f)*std::exp(-(clip==0?16.f:32.f)*age);
                const float fiber=(noise-low)*.43f+low*.34f+(noise-last)*.13f;
                const float tap=clip==1?std::sin(720.f*age)*std::exp(-85.f*age):0.f;
                // Fracturing fibres produce short irregular impulses,
                // distinct from the softer lift and landing sounds.
                const float rip=clip==2?(.42f*noise+.58f*(noise-last))*
                    std::exp(-12.f*age)*(.25f+.75f*std::abs(std::sin(530.f*age+12.f*low))):0.f;
                samples[i]=int16_t(std::clamp((clip==2?rip:fiber*swell+tap*.20f)*9500.f,-16000.f,16000.f));
                last=noise;
            }
        }
    }
    ~BookAudio(){
        if(voice_)voice_->DestroyVoice();
        if(output_)output_->DestroyVoice();
        if(audio_)audio_->Release();
    }
    BookAudio(const BookAudio&)=delete;
    BookAudio& operator=(const BookAudio&)=delete;

    void Play(unsigned clip,float pan,float distance,float pitch=1.f,float gain=1.f) {
        if(!voice_)return;
        voice_->SetFrequencyRatio(std::clamp(pitch,.5f,2.f));
        if(channels_==2){
            voice_->SetVolume(gain);
            const float t=std::clamp(.5f+.45f*pan,0.f,1.f);
            const float level=std::clamp(.35f/std::max(.3f,distance),.10f,.75f);
            const float mix[]{level*std::sqrt(1.f-t),level*std::sqrt(t)};
            voice_->SetOutputMatrix(output_,1,2,mix);
        }else voice_->SetVolume(.3f*gain);
        const auto& samples=clips_[std::min(clip,unsigned(clips_.size()-1))];
        XAUDIO2_BUFFER sample{};
        sample.AudioBytes=UINT32(samples.size()*sizeof(int16_t));
        sample.pAudioData=reinterpret_cast<const BYTE*>(samples.data());
        sample.Flags=XAUDIO2_END_OF_STREAM;
        voice_->Stop();
        voice_->FlushSourceBuffers();
        voice_->SubmitSourceBuffer(&sample);
        voice_->Start();
    }
};

}
