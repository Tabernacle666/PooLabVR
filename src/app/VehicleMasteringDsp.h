#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <span>
#include <vector>

namespace OASIS::VehicleLab {
// Normalized MIDI parameters, four independent inserts per source. All wet
// controls default to zero: the existing dry sound is unchanged.
struct MasteringSettings {
    static constexpr unsigned Buses=4, Parameters=16;
    using Strip=std::array<float,Parameters>;
    std::array<Strip,Buses> strips{};
    bool bypass{};
    MasteringSettings() {
        for(auto& s:strips)s={0.f,.30f,.45f,.65f, 0.f,.12f,.25f,.7f,
                             0.f,.08f,.30f,.10f, 0.f,.06f,.40f,.15f};
    }
};
class MasteringStrip {
    static constexpr float Rate=48000.f, Pi=3.14159265358979323846f;
    struct Delay {
        std::vector<float> data;
        unsigned cursor{};
        explicit Delay(unsigned n):data(n,0.f){}
        float Read(float samples) const noexcept {
            samples=std::clamp(samples,1.f,float(data.size()-2));
            const auto n=unsigned(samples);const float f=samples-float(n);
            const auto size=unsigned(data.size());
            return std::lerp(data[(cursor+size-n)%size],data[(cursor+size-n-1)%size],f);
        }
        void Push(float x) noexcept {data[cursor]=x;if(++cursor==data.size())cursor=0;}
    };
    struct Ear {
        Delay echo{48004},flange{1024};
        std::array<Delay,4> room{Delay(4096),Delay(4096),Delay(4096),Delay(4096)};
        std::array<float,4> roomLP{},allpass{};
        float echoLP{},phaseFeedback{};
        float Run(float x,const MasteringSettings::Strip& p,float phase,float flangePhase,unsigned ear,
                  float revPole,float echoPole,const std::array<float,4>& lengths,
                  const std::array<float,4>& feedback,float ap,float flangeLength) noexcept {
            // Parallel sends: room reflections, discrete echo, and modulated
            // copies. Independent wet controls preserve the unprocessed source.
            std::array<float,4> taps{};
            for(unsigned j=0;j<4;++j){
                const float y=room[j].Read(lengths[j]+float(ear*(23+11*j)));
                roomLP[j]+=revPole*(y-roomLP[j]);taps[j]=roomLP[j];
            }
            const float sum=taps[0]+taps[1]+taps[2]+taps[3];
            for(unsigned j=0;j<4;++j)
                room[j].Push(x*p[0]*.32f+feedback[j]*(taps[j]-.5f*sum));
            const float e=echo.Read(480.f+47520.f*p[5]);
            echoLP+=echoPole*(e-echoLP);
            echo.Push(x*p[4]+echoLP*(.88f*p[6]));
            float y=x*p[8]+phaseFeedback*(.82f*p[11]);
            for(auto& z:allpass){const float out=z-ap*y;z=y+ap*out;y=out;}
            phaseFeedback=y;
            const float fl=flange.Read(flangeLength);
            flange.Push(x*p[12]+fl*(.86f*p[15]));
            (void)phase;(void)flangePhase;
            return x+.50f*sum+echoLP+.65f*y+.7f*fl;
        }
    };
    Ear left_,right_;
    MasteringSettings::Strip p_=MasteringSettings{}.strips[0];
    float phase_{},flangePhase_{},wet_{1.f};
    static float Pole(float normalized) noexcept {
        const float hz=500.f+17500.f*normalized*normalized;
        return 1.f-std::exp(-2.f*Pi*hz/Rate);
    }
public:
    void Process(std::span<float> left,std::span<float> right,
                 const MasteringSettings::Strip& target,bool bypass) noexcept {
        // Smooth controls per block and wet bypass per sample. Delay state and
        // oscillator phase survive edits and bypass; no allocations in Process.
        for(unsigned j=0;j<p_.size();++j)p_[j]+=.35f*(std::clamp(target[j],0.f,1.f)-p_[j]);
        const float revPole=Pole(p_[3]),echoPole=Pole(p_[7]);
        const float size=.28f+1.62f*p_[2],decay=.12f+7.88f*p_[1]*p_[1];
        constexpr std::array<float,4> base{887.f,1171.f,1559.f,1949.f};
        std::array<float,4> lengths{},feedback{};
        for(unsigned j=0;j<4;++j){lengths[j]=base[j]*size;feedback[j]=std::pow(.001f,lengths[j]/(Rate*decay));}
        const float rate=.025f+4.975f*p_[9]*p_[9],fr=.025f+4.975f*p_[13]*p_[13];
        // Keep dry buses bit-identical with effects at zero after tails decay.
        for(std::size_t i=0;i<left.size();++i){
            phase_+=rate/Rate;if(phase_>=1.f)phase_-=1.f;
            flangePhase_+=fr/Rate;if(flangePhase_>=1.f)flangePhase_-=1.f;
            const float a=std::sin(2.f*Pi*phase_),b=std::sin(2.f*Pi*(phase_+.18f));
            const float al=.50f+.44f*p_[10]*a,ar=.50f+.44f*p_[10]*b;
            const float dl=48.f+360.f*p_[14]*(.5f+.5f*std::sin(2.f*Pi*flangePhase_));
            const float dr=48.f+360.f*p_[14]*(.5f+.5f*std::sin(2.f*Pi*(flangePhase_+.25f)));
            wet_+=.002f*((bypass?0.f:1.f)-wet_);
            const float dryL=left[i],dryR=right[i];
            const float l=left_.Run(dryL,p_,phase_,flangePhase_,0,revPole,echoPole,lengths,feedback,al,dl);
            const float r=right_.Run(dryR,p_,phase_,flangePhase_,1,revPole,echoPole,lengths,feedback,ar,dr);
            left[i]=std::lerp(dryL,l,wet_);right[i]=std::lerp(dryR,r,wet_);
        }
    }
};
}
