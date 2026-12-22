#pragma once
#include "CbTarget.h"
#include <array>
#include <span>

namespace OASIS::VehicleLab {
namespace CbVoice {
#include "CbDigits.inl"
inline float Decode(unsigned code){
    const unsigned u=255-code;
    const int sample=((132+int((u&15)<<3))<<((u>>4)&7))-132;
    return float(u&128?-sample:sample)/32768.f;
}
}

// Single emitter, positioned at the grille. Audio worker only.
class CbRadioDsp {
    struct Ear {float level{},delay{},low{},shadow{};};
    Ear ears[2]{};
    std::array<float,64> history{};
    unsigned cursor{},random;
    CbTarget::Mode mode{};
    float phase{},motion{},spike{},burst{},envelope{},low{},high{},speaker{};
    float position{},pitch{},voiceLevel{};
    int remaining{},wait{},digit=-1;

    float Noise(){
        random^=random<<13;random^=random>>17;random^=random<<5;
        return float(random>>8)*(1.f/8388608.f)-1.f;
    }
    int Pause(float seconds,float spread){return int((seconds+spread*Noise())*rate);}
    float Numbers(){
        if(wait>0){--wait;return 0.f;}
        if(digit<0){
            if(!remaining){Noise();remaining=2+int(random%4);}
            Noise();digit=int(random%10);
            position=float(CbVoice::offsets[digit]);
            pitch=(.94f+.031f*Noise())*(8000.f/rate);
            voiceLevel=.95f+.23f*Noise();
        }
        const unsigned i=unsigned(position),end=CbVoice::offsets[digit+1];
        const float a=CbVoice::Decode(CbVoice::digits[i]);
        const float b=i+1<end?CbVoice::Decode(CbVoice::digits[i+1]):0.f;
        const float out=voiceLevel*(a+(b-a)*(position-float(i)));
        position+=pitch;
        if(position>=float(end)){
            digit=-1;
            wait=--remaining?Pause(.38f,.22f):Pause(3.7f,1.65f);
        }
        return out;
    }
    float Source(float speed){
        const bool tx=mode==CbTarget::Keyed;
        motion+=.00085f*(speed-motion);
        const float swing=motion/(motion+1.35f);
        phase+=(6.2831853f/rate)*(50.f+19.f*swing);
        if(phase>=6.2831853f)phase-=6.2831853f;
        const float sine=std::sin(phase);
        // Fundamental and speaker harmonics. Only tip travel changes the hum.
        const float hum=(sine+.47f*std::sin(2.f*phase)+.32f*std::sin(3.f*phase))*
                        (.042f+.094f*swing)*(tx?1.f:.24f);
        const float hiss=Noise();
        if(Noise()>.99953f-.00072f*swing)spike=.39f+.21f*hiss;
        spike*=.989f;burst*=.9987f;
        const float voice=mode==CbTarget::Listen?Numbers():0.f;
        const float input=voice*1.7f+hiss*((tx?.176f:.092f)+spike+burst);
        // Narrow AM passband, with the ground loop injected at the amplifier.
        low+=.030f*(input-low);
        high+=.37f*(input-low-high);
        speaker+=.46f*(high-speaker);
        return .68f*std::tanh(1.93f*(speaker+hum));
    }
public:
    static constexpr unsigned rate=48000;
    explicit CbRadioDsp(unsigned seed):random(seed?seed:1){}
    void Mix(CbTarget target,std::span<const float> engine,std::span<std::int16_t> stereo){
        if(target.mode!=mode){
            mode=target.mode;
            digit=-1;remaining=0;wait=Pause(.86f,.37f);
            burst=mode==CbTarget::Keyed?.43f:.27f;
        }
        if(mode==CbTarget::Off&&envelope==0.f){
            for(size_t i=0;i<engine.size();++i)
                stereo[2*i]=stereo[2*i+1]=std::int16_t(engine[i]*32767.f);
            return;
        }
        // Near field: actual path difference, distance falloff, smooth
        // high-frequency shadow around the far side of the head.
        float distance[2]{};
        for(int i=0;i<2;++i)
            distance[i]=std::hypot(target.x+(i?-.088f:.088f),target.y,target.z);
        const float nearest=std::min(distance[0],distance[1]);
        Ear delta[2]{};
        for(int i=0;i<2;++i){
            const float excess=distance[i]-nearest;
            const float shade=std::min(1.f,excess/.176f);
            const float gain=std::min(1.f,.115f/(.042f+distance[i]))*(1.f-.79f*shade);
            const float delay=excess*(rate/343.f);
            const float alpha=.85f-.76f*shade;
            auto& e=ears[i];
            if(envelope==0.f)e={gain,delay,0.f,alpha};
            const float step=1.f/float(engine.size());
            delta[i]={(gain-e.level)*step,(delay-e.delay)*step,0.f,(alpha-e.shadow)*step};
        }
        for(size_t i=0;i<engine.size();++i){
            envelope=std::clamp(envelope+(mode==CbTarget::Off?-.0026f:.0035f),0.f,1.f);
            history[cursor]=Source(target.whip);
            for(int j=0;j<2;++j){
                auto& e=ears[j];
                e.level+=delta[j].level;e.delay+=delta[j].delay;e.shadow+=delta[j].shadow;
                const float shift=std::max(0.f,e.delay);
                const unsigned back=unsigned(shift),at=(cursor-back)&63;
                const float sample=history[at]+(history[(at-1)&63]-history[at])*(shift-float(back));
                e.low+=e.shadow*(sample-e.low);
                const float radio=e.low*e.level*envelope;
                const float mix=engine[i]*(1.f-.41f*envelope*std::max(ears[0].level,ears[1].level))+radio;
                stereo[i*2+j]=std::int16_t(32767.f*std::clamp(mix,-1.f,1.f));
            }
            cursor=(cursor+1)&63;
        }
        if(envelope==0.f){history.fill(0.f);low=high=speaker=spike=0.f;}
    }
};
}
