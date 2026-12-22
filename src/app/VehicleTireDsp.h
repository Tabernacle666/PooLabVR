#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <span>

namespace OASIS::VehicleLab {
enum class TireSurface : unsigned { Neutral, Asphalt, Dirt };
struct TireSignature {
    float rollingGain{}, treadImpact{}, spectralBalance{}, slipGain{};
    std::array<unsigned,3> treadOrders{};
};
// Authored calibration, not measured lug counts or tire pressure. The front
// tire has its own spectrum; the two broad rear tires share one signature.
inline constexpr TireSignature BigRedFrontTire{.115f,.16f,.49f,0.f,{14,28,42}};
inline constexpr TireSignature BigRedRearTire{.16f,.23f,.35f,0.f,{12,24,36}};
struct TireWheel {
    float speed{}, rotationsPerSecond{}, pan{}, attenuation{};
    TireSurface surface{TireSurface::Neutral};
    bool contact{};
    float gain{1.f},rolling{1.f},impacts{1.f},brightness{1.f},decay{1.f},tone{1.f};
    float sing{1.f},h2{1.f},h3{1.f},upper{1.f},singSpeed{35.f};
};
struct TireTelemetry {
    std::array<TireWheel,4> wheels{};
    bool enabled{};
};
class VehicleTireDsp {
    static constexpr float Rate=48000.f;
    struct State {
        float phase{}, low{}, high{}, impact{}, energy{}, rough{}, damping{}, tread{}, pan{}, attenuation{};
        float rolling{1.f},impacts{1.f},brightness{1.f},decay{.965f};
        float tonal{}, h1{}, h2{}, h3{}, h4{}, h5{};
        uint32_t seed{};
    };
    std::array<State,4> states_{};
    std::array<float,4> phase_{};
    bool highway_{};
    static constexpr unsigned TableSize=1024;
    std::array<float,TableSize+1> sine_{};
    float Sin(float cycles) const noexcept {
        const float index=Wrap(cycles)*float(TableSize);
        const unsigned i=std::min(unsigned(index),TableSize-1);
        return std::lerp(sine_[i],sine_[i+1],index-float(i));
    }
    static float Bell(float hz,float center,float width) noexcept {
        const float x=(hz-center)/width;
        return 1.f/(1.f+x*x);
    }
    static constexpr std::array<float,4> TreadOffsets{0.f,.173f,.619f,.417f};
    static float Wrap(float cycles) noexcept {return cycles-std::floor(cycles);}
    static float Noise(uint32_t& seed) noexcept {
        seed^=seed<<13;seed^=seed>>17;seed^=seed<<5;
        return float(seed>>8)*(2.f/16777216.f)-1.f;
    }
public:
    explicit VehicleTireDsp(bool highway=false) noexcept : highway_(highway) {
        for(unsigned i=0;i<=TableSize;++i)sine_[i]=std::sin(6.283185307179586f*float(i)/float(TableSize));
        sine_[TableSize]=sine_[0];
        states_[0].seed=0x6275a123u;
        states_[1].seed=0xc915ea31u;
        states_[2].seed=0x81ce3427u;
        states_[3].seed=0x4e9d267bu;
    }
    // Two angular clocks: independent front and rigid rear axle. Fixed tread
    // indexing and independently filtered road noise for each contact patch.
    // No allocations, samples, worker or device here.
    void Mix(std::span<float> left,std::span<float> right,const TireTelemetry& t) noexcept {
        const auto frames=std::min(left.size(),right.size());
        // Authored highway rib/tread calibration, not measured B700 tire spectra.
        constexpr TireSignature highwayFront{.12f,.045f,.65f,0.f,{44,88,132}};
        constexpr TireSignature highwayRear{.145f,.065f,.57f,0.f,{40,80,120}};
        const unsigned count=highway_?4u:3u;
        for(unsigned w=0;w<count;++w){
            auto& s=states_[w];const auto& v=t.wheels[w];
            const auto& sig=highway_?(w<2?highwayFront:highwayRear):(w==0?BigRedFrontTire:BigRedRearTire);
            s.phase=Wrap(phase_[w]+TreadOffsets[w]);
            const float speed=std::abs(v.speed);
            const float target=t.enabled&&v.contact?std::clamp(speed/18.f,0.f,1.7f)*v.gain:0.f;
            const float rough=v.surface==TireSurface::Asphalt?.72f:v.surface==TireSurface::Dirt?1.25f:.52f;
            const float damp=std::clamp((v.surface==TireSurface::Asphalt?.14f:v.surface==TireSurface::Dirt?.055f:.09f)*v.tone,.001f,.9f);
            const float decay=std::pow(.965f,1.f/std::max(.25f,v.decay));
            const float tread=v.surface==TireSurface::Asphalt?1.f:v.surface==TireSurface::Dirt?.38f:.55f;
            const float step=t.enabled?t.wheels[(!highway_&&w>0)?1u:w].rotationsPerSecond/Rate:0.f;
            phase_[w]=Wrap(phase_[w]+step*float(frames));
            const float order=float(sig.treadOrders[0]);
            const float hz=std::abs(step)*Rate*order;
            // Smooth transition from separate lug thumps to coherent singing.
            const float full=std::max(10.f,v.singSpeed);
            const float progress=std::clamp((speed*3.6f-.2f*full)/(.8f*full),0.f,1.f);
            const float tonal=v.sing*progress*progress*(3.f-2.f*progress);
            // Broad authored carcass response; not measured eigenfrequencies.
            const float center=w==0?260.f:210.f;
            const auto response=[&](float harmonic){
                const float f=hz*harmonic;
                return (0.75f+.40f*Bell(f,center,130.f)+.20f*Bell(f,540.f,210.f))*
                    std::clamp((Rate*.45f-f)/(Rate*.05f),0.f,1.f);
            };
            const float a1=.72f*response(1.f),a2=.40f*response(2.f)*v.h2,
                a3=.24f*response(3.f)*v.h3,a4=.12f*response(4.f)*v.upper,a5=.07f*response(5.f)*v.upper;
            if(target==0.f&&s.energy<.00001f){s.energy=0.f;continue;}
            for(std::size_t i=0;i<frames;++i){
                constexpr float smooth=.002f;
                s.energy+=(target-s.energy)*smooth;
                s.rough+=(rough-s.rough)*smooth;s.damping+=(damp-s.damping)*smooth;
                s.tread+=(tread-s.tread)*smooth;s.pan+=(v.pan-s.pan)*smooth;
                s.attenuation+=(v.attenuation-s.attenuation)*smooth;
                s.rolling+=(v.rolling-s.rolling)*smooth;s.impacts+=(v.impacts-s.impacts)*smooth;
                s.brightness+=(v.brightness-s.brightness)*smooth;s.decay+=(decay-s.decay)*smooth;
                s.tonal+=(tonal-s.tonal)*smooth;s.h1+=(a1-s.h1)*smooth;s.h2+=(a2-s.h2)*smooth;
                s.h3+=(a3-s.h3)*smooth;s.h4+=(a4-s.h4)*smooth;s.h5+=(a5-s.h5)*smooth;
                const float n=Noise(s.seed);
                s.low+=(n-s.low)*.025f;s.high+=(n-s.high)*s.damping;
                const float prev=s.phase;
                s.phase+=step;if(s.phase>=1.f)s.phase-=1.f;else if(s.phase<0.f)s.phase+=1.f;
                float excitation=0.f;
                constexpr std::array<float,3> weights{.72f,.20f,.08f};
                for(unsigned h=0;h<weights.size();++h){
                    const float order=float(sig.treadOrders[h]);
                    if(order>0.f&&int(prev*order)!=int(s.phase*order))excitation+=weights[h];
                }
                if(excitation>0.f)s.impact=std::max(s.impact,excitation*(.8f+.2f*Noise(s.seed)));
                s.impact*=s.decay;
                // Soft, broad agricultural lug impacts, plus filtered air/soil noise.
                const float rolling=(s.high*.75f+s.low*.45f+(n-s.high)*sig.spectralBalance*.24f*s.brightness)*sig.rollingGain*s.rough*s.rolling;
                const float lugs=s.impact*(.7f*s.low+.3f*n)*sig.treadImpact*s.tread*s.impacts;
                // Phase-coherent oscillator, not noise multiplied by an impact envelope.
                // Harmonics follow wheel speed; the rear wheels retain their mechanical phase offset.
                const float phase=s.phase*order;
                const float sn=Sin(phase),cs=Sin(phase+.25f);
                const float cs2=cs*cs;
                const float h2=2.f*sn*cs,h3=sn*(4.f*cs2-1.f);
                const float h4=2.f*h2*(2.f*cs2-1.f),h5=sn*(16.f*cs2*cs2-12.f*cs2+1.f);
                const float song=(s.h1*sn+s.h2*h2+s.h3*h3+
                    s.brightness*(s.h4*h4+s.h5*h5))
                    *sig.treadImpact*s.tread*s.impacts*.55f;
                const float sample=(rolling*(1.f-.78f*s.tonal)+lugs*(1.f-.82f*s.tonal)+song*s.tonal)
                    *s.energy*s.attenuation;
                left[i]+=sample*(.5f-.5f*s.pan);right[i]+=sample*(.5f+.5f*s.pan);
            }
        }

    }
};
}
