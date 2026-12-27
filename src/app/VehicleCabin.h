#pragma once
#include "VehicleEngineDsp.h"
#include <algorithm>
#include <cmath>

namespace OASIS::VehicleLab {
// Open-seat path from team/vehicules. Engine delay, tread noise and wind.
class VehicleCabin {
    struct Filter {
        float y{};
        float Tick(float x,float k){y+=k*(x-y);return y;}
    };
    struct Stereo {
        float l{},r{};
    };
    struct Source {
        float history[64]{};
        unsigned pos{};
        Filter glass,shadow;
        Stereo Tick(float x,float pan,float facing,float seal,float pass){
            const float low=glass.Tick(x,.092f);
            const float direct=std::lerp(x,low,seal)*pass;
            const float back=shadow.Tick(direct,.24f);
            const float sound=std::lerp(direct,back,.34f*(1.f-facing));
            history[pos]=sound;
            const float delay=28.f*std::abs(pan);
            const unsigned n=unsigned(delay);
            const float delayed=std::lerp(history[(pos-n)&63],history[(pos-n-1)&63],delay-n);
            pos=(pos+1)&63;
            const float attenuated=delayed*(1.f-.48f*std::abs(pan));
            return pan>0.f?Stereo{attenuated,sound}:Stereo{sound,attenuated};
        }
    };
    struct Tread {float radius,blocks,pitch,hiss,volume;};
    static Tread Tyres(EngineModel m){
        switch(m){
            case EngineModel::XL500R:return {.323f,33,.21f,.33f,.70f};
            case EngineModel::BigRed250:return {.31f,19,.35f,.10f,1.14f};
            case EngineModel::FourTrax300:return {.305f,24,.31f,.14f,1.10f};
            default:return {.2876f,65,.10f,.35f,.86f};
        }
    }
    static float Wave(float& phase,float hz){
        phase+=hz/48000.f;
        phase-=std::floor(phase);
        return std::sin(6.2831853f*phase);
    }
    std::uint32_t seed=0x9465;
    float Noise(){seed=seed*1664525u+1013904223u;return float(seed>>8)/8388608.f-1.f;}
    EngineModel model;
    Source motor;
    std::array<Source,4> wheelSources{};
    Source vehicleSource{};
    std::array<SnowVoice,4> snow{};
    Filter separateSnow,vehiclePan,vehicleFacing;
    bool activeSnow{};
    Filter side,forward,road,paved,slip,wind,buffet,rubber[2],air[2],body;
    float tread[2]{};
public:
    explicit VehicleCabin(EngineModel m):model(m){
        for(unsigned i=0;i<snow.size();++i)snow[i].state=seed+unsigned(m)*unsigned(snow.size())+i;
    }
    std::array<float,2> Tick(const EngineTelemetry& t,float mono){
        const float pan=side.Tick(std::clamp(t.headSide,-1.f,1.f),.0014f);
        const float front=forward.Tick(std::clamp(t.headForward,-1.f,1.f),.0014f);
        const float v=road.Tick(std::min(100.f,t.rollingSpeed),.0008f);
        const float asphalt=paved.Tick(t.pavement,.00055f);
        const float scrub=slip.Tick(std::min(1.f,std::abs(t.slipSpeed)*.15f+t.braking*.44f+
                                              v*std::abs(t.steer)*.17f),.0008f);
        const float turbulence=Noise();
        auto out=motor.Tick(mono,pan,front,0.f,1.f);
        const Tread set=Tyres(model);
        const float roll=std::clamp((v-2.f)/38.f,0.f,1.6f)*set.volume*t.contact;
        const float dynamicPressure=wind.Tick(v*v/2500.f,.00025f);
        const float gust=buffet.Tick(turbulence,.0008f);
        const float windLevel=dynamicPressure*
                              std::clamp(1.f+6.f*gust,.6f,1.4f);
        const float roadBody=body.Tick(turbulence,.035f);
        for(int i=0;i<2;++i){
            const float white=Noise();
            const float speed=std::abs(v+(i?t.slipSpeed:0.f));
            const float hz=speed*set.blocks/(6.2831853f*set.radius);
            const float pattern=Wave(tread[i],hz*(i?.997f:1.003f)*(1.f+.08f*roadBody));
            const float rubberBand=rubber[i].Tick(white,set.hiss);
            const float hiss=rubberBand*(.135f+.24f*scrub)+pattern*set.pitch*(.015f+.13f*white);
            const float tyre=roll*std::lerp(.28f*roadBody+.05f*white,hiss,asphalt);
            const float leak=air[i].Tick(white,.105f);
            const float breeze=windLevel*(.174f*leak+.26f*roadBody);
            (i?out.r:out.l)+=tyre+breeze;
        }
        // Keep engine, rolling, air and their random stream untouched.
        // Crossfade between four head-relative paths and one summed path.
        const auto& mix=t.snow;
        if(activeSnow||mix.tyres[0].gain||mix.tyres[1].gain||mix.tyres[2].gain||mix.tyres[3].gain){
            const float detail=separateSnow.Tick(mix.separate?1.f:0.f,.0014f);
            activeSnow=false;
            Stereo nearPair{};
            float sum=0.f;
            for(unsigned i=0;i<snow.size();++i){
                auto& voice=snow[i];
                const float sample=voice.Tick(mix.tyres[i],.0014f)*set.volume;
                activeSnow|=voice.level>0.f;
                sum+=sample;
                const auto local=wheelSources[i].Tick(sample,voice.pan,voice.front,0.f,1.f);
                nearPair.l+=local.l;nearPair.r+=local.r;
            }
            const auto farPair=vehicleSource.Tick(sum,vehiclePan.Tick(mix.pan,.0014f),
                vehicleFacing.Tick(mix.front,.0014f),0.f,1.f);
            out.l+=std::lerp(farPair.l,nearPair.l,detail);
            out.r+=std::lerp(farPair.r,nearPair.r,detail);
        }
        const auto limit=[](float x){
            if(std::abs(x)<=.8f)return x;
            return std::copysign(.8f+.2f*std::tanh((std::abs(x)-.8f)*5),x);
        };
        return {limit(out.l),limit(out.r)};
    }
};
}
