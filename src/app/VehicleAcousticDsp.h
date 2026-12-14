#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <span>

namespace OASIS::VehicleLab {
// Engine coordinates relative to the actual listener, plus local dynamic
// air pressure at each ear. Pressure here is aerodynamic, not acoustic SPL.
struct VehicleAcousticFrame {
    float distanceM{}, pan{}, front{1.f}, earPressureL{}, earPressureR{}, bodyDragN{};
};
struct VehicleAirProfile {
    float frontTransmission, sideTransmission, rearTransmission, riderDragAreaM2;
};
class VehicleAcousticDsp {
    static constexpr unsigned Ring=64;
    std::array<float,Ring> history_{};
    unsigned cursor_{};
    float pan_{},front_{1.f},gain_{1.f},shadowL_{},shadowR_{};
    struct WindEar {
        uint32_t rng;
        float pressure{},slow{},low{},mid{},gust{};
        float Noise() noexcept {
            rng^=rng<<13;rng^=rng>>17;rng^=rng<<5;
            return float(rng&0xffffffu)*(2.f/16777216.f)-1.f;
        }
        float Next(float target,float drag) noexcept {
            pressure+=(target-pressure)*.0015f;
            const float n=Noise();
            slow+=.003f*(n-slow);low+=.035f*(n-low);
            mid+=.18f*(n-mid);gust+=.0005f*(std::abs(n)-gust);
            // Low-frequency buffeting, broader turbulent air, and speed-dependent
            // high band. Smooth compression maps dynamic pressure to headset gain.
            const float level=pressure/(pressure+190.f);
            const float bright=pressure/(pressure+85.f);
            const float body=drag/(drag+100.f);
            return level*(.28f*slow+(.21f+.16f*body)*low+.11f*(mid-low)
                +.065f*bright*(n-mid))*(.7f+.6f*gust);
        }
    } windL_{0x9e3779b9u},windR_{0x243f6a88u};
    float Delay(float d) const noexcept {
        const unsigned n=unsigned(d);
        const float f=d-float(n);
        return std::lerp(history_[(cursor_+Ring-n)%Ring],
                         history_[(cursor_+Ring-n-1u)%Ring],f);
    }
public:
    // Separate dry engine and wind buses; tires are already independently rendered.
    // Approximate binaural cues, not a measured HRTF. Preserve oscillator state.
    void Render(std::span<const float> mono,std::span<float> engineL,std::span<float> engineR,
                std::span<float> airL,std::span<float> airR,const VehicleAcousticFrame& a) noexcept {
        const bool positioned=a.distanceM>0.f;
        const float targetGain=positioned?std::min(1.f,1.f/std::max(1.f,a.distanceM)):1.f;
        const float targetPan=positioned?std::clamp(a.pan,-1.f,1.f):0.f;
        const float targetFront=positioned?std::clamp(a.front,-1.f,1.f):1.f;
        for(size_t i=0;i<mono.size();++i){
            gain_+=.002f*(targetGain-gain_);pan_+=.002f*(targetPan-pan_);
            front_+=.002f*(targetFront-front_);
            history_[cursor_]=mono[i];
            // Maximum interaural delay ~0.60 ms at 48 kHz.
            const float l=Delay(std::max(0.f,pan_)*29.f);
            const float r=Delay(std::max(0.f,-pan_)*29.f);
            cursor_=(cursor_+1u)%Ring;
            const float farL=std::max(0.f,pan_),farR=std::max(0.f,-pan_);
            shadowL_+=(.60f-.47f*farL)*(l-shadowL_);
            shadowR_+=(.60f-.47f*farR)*(r-shadowR_);
            const float rear=.12f*(1.f-front_);
            engineL[i]=gain_*(1.f-.45f*farL)*std::lerp(l,shadowL_,std::max(rear,farL));
            engineR[i]=gain_*(1.f-.45f*farR)*std::lerp(r,shadowR_,std::max(rear,farR));
            airL[i]=windL_.Next(std::max(0.f,a.earPressureL),std::max(0.f,a.bodyDragN));
            airR[i]=windR_.Next(std::max(0.f,a.earPressureR),std::max(0.f,a.bodyDragN));
        }
    }
};
}
