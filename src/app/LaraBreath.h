#pragma once
#ifdef _WIN32
#include <Windows.h>
#include <mmsystem.h>
#pragma comment(lib,"winmm.lib")
#endif
namespace OASIS::Social::Review {
// Short PCM blocks. Envelopes are driven by the same cycle as the face.
struct BreathSound {
    unsigned rng=90121;
    float low=0,high=0,volume=0;
    short sample(float target,bool inhale){
        rng=1664525u*rng+1013904223u;
        float white=float(rng>>8)/8388608.f-1.f;
        low+=(white-low)*(inhale?.53f:.32f);
        high+=(low-high)*(inhale?.25f:.084f);
        volume+=.004f*(target-volume);
        return short(1850.f*volume*(low-high));
    }
#ifdef _WIN32
    HWAVEOUT dev=nullptr;
    WAVEHDR blocks[4]{};
    short pcm[4][480]{};
    unsigned index=0;
    bool tried=false;
    ~BreathSound(){
        if(!dev)return;
        waveOutReset(dev);
        for(auto& b:blocks)if(b.dwFlags&WHDR_PREPARED)waveOutUnprepareHeader(dev,&b,sizeof b);
        waveOutClose(dev);
    }
    void play(float gain,bool in){
        if(!tried&&gain>0){
            tried=true;
            WAVEFORMATEX format{WAVE_FORMAT_PCM,1,24000,48000,2,16,0};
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
            for(short& v:pcm[index])v=sample(gain,in);
            if(waveOutWrite(dev,&b,sizeof b)!=MMSYSERR_NOERROR)break;
            index=(index+1)%4;
        }
    }
#else
    void play(float,bool){}
#endif
};
}
