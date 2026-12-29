#pragma once
#ifdef _WIN32
#include <Windows.h>
#include <mmsystem.h>
#pragma comment(lib,"winmm.lib")
#endif
namespace OASIS::Social::Review {
// Short PCM blocks. Envelopes are driven by the same cycle as the face.
struct BreathSound {
    static constexpr unsigned profiles=10;
    unsigned profile=2;
    unsigned rng=90121;
    float low=0,high=0,volume=0,balance=0,soft=0;
    short sample(float target,bool inhale){
        rng=1664525u*rng+1013904223u;
        float white=float(rng>>8)/8388608.f-1.f;
        // LP, high-pass subtraction and final smoothing, inhalation then exhalation.
        static constexpr float filters[profiles][6]={
            {.53f,.25f,.36f,.32f,.084f,.36f},{.29f,.12f,.24f,.18f,.061f,.22f},
            {.42f,.11f,.32f,.28f,.08f,.29f},{.24f,.16f,.31f,.26f,.12f,.24f},
            {.51f,.19f,.46f,.38f,.10f,.34f},{.19f,.08f,.19f,.15f,.052f,.16f},
            {.45f,.066f,.22f,.36f,.041f,.18f},{.7f,.36f,.48f,.44f,.16f,.4f},
            {.41f,.24f,.23f,.29f,.14f,.25f},{.34f,.14f,.26f,.21f,.09f,.31f}};
        auto k=filters[profile?profile-1:0]+(inhale?0:3);
        low+=(white-low)*k[0];
        high+=(low-high)*k[1];
        volume+=.004f*(target-volume);
        soft+=k[2]*((low-high)-soft);
        return short(1380.f*volume*soft);
    }
#ifdef _WIN32
    HWAVEOUT dev=nullptr;
    WAVEHDR blocks[4]{};
    short pcm[4][960]{};
    unsigned index=0;
    bool tried=false;
    ~BreathSound(){
        if(!dev)return;
        waveOutReset(dev);
        for(auto& b:blocks)if(b.dwFlags&WHDR_PREPARED)waveOutUnprepareHeader(dev,&b,sizeof b);
        waveOutClose(dev);
    }
    void play(float gain,bool in,float pan){
        if(!tried&&gain>0){
            tried=true;
            WAVEFORMATEX format{WAVE_FORMAT_PCM,2,24000,96000,4,16,0};
            if(waveOutOpen(&dev,WAVE_MAPPER,&format,0,0,CALLBACK_NULL)!=MMSYSERR_NOERROR){dev=nullptr;return;}
            for(unsigned j=0;j<4;j++){
                blocks[j].lpData=reinterpret_cast<char*>(pcm[j]);
                blocks[j].dwBufferLength=sizeof pcm[j];
                waveOutPrepareHeader(dev,&blocks[j],sizeof(WAVEHDR));
            }
        }
        if(!dev)return;
        for(int k=0;k<4;k++){
            auto& b=blocks[index];
            if((b.dwFlags&WHDR_INQUEUE)||!(b.dwFlags&WHDR_PREPARED))break;
            if(gain==0&&volume<.0001f)break;
            for(int i=0;i<960;i+=2){
                balance+=.0025f*(std::clamp(pan,-.95f,.95f)-balance);
                float value=float(sample(gain,in));
                pcm[index][i]=short(value*std::sqrt(1.f-balance));
                pcm[index][i+1]=short(value*std::sqrt(1.f+balance));
            }
            if(waveOutWrite(dev,&b,sizeof b)!=MMSYSERR_NOERROR)break;
            index=(index+1)%4;
        }
    }
#else
    void play(float,bool,float){}
#endif
};
}
