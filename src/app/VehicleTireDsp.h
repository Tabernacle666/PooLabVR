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
};
struct TireTelemetry {
    std::array<TireWheel,3> wheels{};
    bool enabled{};
};
class VehicleTireDsp {
    static constexpr float Rate=48000.f;
    struct State {
        float phase{}, low{}, high{}, impact{}, energy{}, rough{}, damping{}, tread{}, pan{}, attenuation{};
        float rolling{1.f},impacts{1.f},brightness{1.f},decay{.965f};
        uint32_t seed{};
    };
    std::array<State,3> states_{};
    float frontPhase_{}, rearPhase_{};
    static constexpr std::array<float,3> TreadOffsets{0.f,.173f,.619f};
    static float Wrap(float cycles) noexcept {return cycles-std::floor(cycles);}
    static float Noise(uint32_t& seed) noexcept {
        seed^=seed<<13;seed^=seed>>17;seed^=seed<<5;
        return float(seed>>8)*(2.f/16777216.f)-1.f;
    }
public:
    VehicleTireDsp() noexcept {
        states_[0].seed=0x6275a123u;
        states_[1].seed=0xc915ea31u;
        states_[2].seed=0x81ce3427u;
    }
    // Two angular clocks: independent front and rigid rear axle. Fixed tread
    // indexing and independently filtered road noise for each contact patch.
    // No allocations, samples, worker or device here.
    void Mix(std::span<float> left,std::span<float> right,const TireTelemetry& t) noexcept {
        const auto frames=std::min(left.size(),right.size());
        const float frontStep=t.enabled?t.wheels[0].rotationsPerSecond/Rate:0.f;
        const float rearStep=t.enabled?t.wheels[1].rotationsPerSecond/Rate:0.f;
        for(unsigned w=0;w<states_.size();++w){
            auto& s=states_[w];const auto& v=t.wheels[w];
            const auto& sig=w==0?BigRedFrontTire:BigRedRearTire;
            s.phase=Wrap((w==0?frontPhase_:rearPhase_)+TreadOffsets[w]);
            const float speed=std::abs(v.speed);
            const float target=t.enabled&&v.contact?std::clamp(speed/18.f,0.f,1.7f)*v.gain:0.f;
            const float rough=v.surface==TireSurface::Asphalt?.72f:v.surface==TireSurface::Dirt?1.25f:.52f;
            const float damp=std::clamp((v.surface==TireSurface::Asphalt?.14f:v.surface==TireSurface::Dirt?.055f:.09f)*v.tone,.001f,.9f);
            const float decay=std::pow(.965f,1.f/std::max(.25f,v.decay));
            const float tread=v.surface==TireSurface::Asphalt?1.f:v.surface==TireSurface::Dirt?.38f:.55f;
            const float step=w==0?frontStep:rearStep;
            if(target==0.f&&s.energy<.00001f){s.energy=0.f;continue;}
            for(std::size_t i=0;i<frames;++i){
                constexpr float smooth=.002f;
                s.energy+=(target-s.energy)*smooth;
                s.rough+=(rough-s.rough)*smooth;s.damping+=(damp-s.damping)*smooth;
                s.tread+=(tread-s.tread)*smooth;s.pan+=(v.pan-s.pan)*smooth;
                s.attenuation+=(v.attenuation-s.attenuation)*smooth;
                s.rolling+=(v.rolling-s.rolling)*smooth;s.impacts+=(v.impacts-s.impacts)*smooth;
                s.brightness+=(v.brightness-s.brightness)*smooth;s.decay+=(decay-s.decay)*smooth;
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
                const float sample=(rolling+lugs)*s.energy*s.attenuation;
                left[i]+=sample*(.5f-.5f*s.pan);right[i]+=sample*(.5f+.5f*s.pan);
            }
        }
        frontPhase_=Wrap(frontPhase_+frontStep*float(frames));
        rearPhase_=Wrap(rearPhase_+rearStep*float(frames));
    }
};
}
