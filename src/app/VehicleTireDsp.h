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
inline constexpr TireSignature BigRedTire{.16f,.23f,.35f,0.f,{12,24,36}}; // preliminary acoustic calibration, not a measured tread count
struct TireWheel {
    float speed{}, rotationsPerSecond{}, pan{}, attenuation{};
    TireSurface surface{TireSurface::Neutral};
    bool contact{};
};
struct TireTelemetry {
    std::array<TireWheel,3> wheels{};
    bool enabled{};
};
class VehicleTireDsp {
    static constexpr float Rate=48000.f;
    struct State {
        float phase{}, low{}, high{}, impact{}, energy{}, rough{}, damping{}, tread{}, pan{}, attenuation{};
        uint32_t seed{};
    };
    std::array<State,3> states_{{{0.f,0.f,0.f,0.f,0.f,0.f,0.f,0.f,0.f,0.f,0x6275a123u},
        {.173f,0.f,0.f,0.f,0.f,0.f,0.f,0.f,0.f,0.f,0xc915ea31u},
        {.619f,0.f,0.f,0.f,0.f,0.f,0.f,0.f,0.f,0.f,0.f,0x81ce3427u}}};
    static float Noise(uint32_t& seed) noexcept {
        seed^=seed<<13;seed^=seed>>17;seed^=seed<<5;
        return float(seed>>8)*(2.f/16777216.f)-1.f;
    }
public:
    // Add to the existing mechanical stream. One signature, independent phase
    // and noise per wheel. No allocations, samples, worker or device here.
    void Mix(std::span<float> left,std::span<float> right,const TireTelemetry& t,
             const TireSignature& sig=BigRedTire) noexcept {
        for(unsigned w=0;w<states_.size();++w){
            auto& s=states_[w];const auto& v=t.wheels[w];
            const float speed=std::abs(v.speed);
            const float target=t.enabled&&v.contact?std::clamp(speed/18.f,0.f,1.7f):0.f;
            const float rough=v.surface==TireSurface::Asphalt?.72f:v.surface==TireSurface::Dirt?1.25f:.52f;
            const float damp=v.surface==TireSurface::Asphalt?.14f:v.surface==TireSurface::Dirt?.055f:.09f;
            const float tread=v.surface==TireSurface::Asphalt?1.f:v.surface==TireSurface::Dirt?.38f:.55f;
            const float step=v.rotationsPerSecond/Rate;
            if(target==0.f&&s.energy<.00001f){s.energy=0.f;continue;}
            for(size_t i=0;i<left.size()&&i<right.size();++i){
                constexpr float smooth=.002f;
                s.energy+=(target-s.energy)*smooth;
                s.rough+=(rough-s.rough)*smooth;s.damping+=(damp-s.damping)*smooth;
                s.tread+=(tread-s.tread)*smooth;s.pan+=(v.pan-s.pan)*smooth;
                s.attenuation+=(v.attenuation-s.attenuation)*smooth;
                const float n=Noise(s.seed);
                s.low+=(n-s.low)*.025f;s.high+=(n-s.high)*s.damping;
                const float prev=s.phase;
                s.phase+=step;if(s.phase>=1.f)s.phase-=1.f;else if(s.phase<0.f)s.phase+=1.f;
                const float order=float(sig.treadOrders[0]);
                if(order>0.f&&int(prev*order)!=int(s.phase*order))
                    s.impact=.65f+.35f*Noise(s.seed);
                s.impact*=.965f;
                // Soft, broad agricultural lug impacts, plus filtered air/soil noise.
                const float rolling=(s.high*.75f+s.low*.45f+(n-s.high)*sig.spectralBalance*.24f)*sig.rollingGain*s.rough;
                const float lugs=s.impact*(.7f*s.low+.3f*n)*sig.treadImpact*s.tread;
                const float sample=(rolling+lugs)*s.energy*s.attenuation;
                left[i]+=sample*(.5f-.5f*s.pan);right[i]+=sample*(.5f+.5f*s.pan);
            }
        }
    }
};
}
