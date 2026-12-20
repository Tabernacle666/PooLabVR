#pragma once
#include "VehicleEngineDsp.h"
#include <algorithm>
#include <cmath>

namespace OASIS::VehicleLab {
// Shared 48 kHz listener. All positions are relative to the vehicle.
// Each radiator has its own delay, head shadow and glazing filter.
class VehicleCabin {
    struct Filter {
        float y{};
        float Tick(float x,float k){y+=k*(x-y);return y;}
    };
    struct Stereo {
        float l{},r{};
        void Add(Stereo s){l+=s.l;r+=s.r;}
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
    static Tread Tyres(EngineModel m,bool rally){
        switch(m){
            case EngineModel::PomonaV8:return rally?Tread{.32695f,43,.24f,.25f,1.16f}:Tread{.32615f,71,.075f,.44f,.84f};
            case EngineModel::FordDiesel66:return {.5095f,54,.19f,.18f,1.4f};
            case EngineModel::XL500R:return {.323f,33,.21f,.33f,.70f};
            case EngineModel::BigRed250:return {.31f,19,.35f,.10f,1.14f};
            case EngineModel::FourTrax300:return {.305f,24,.31f,.14f,1.10f};
            case EngineModel::Turbo3900:return {.66f,17,.44f,.065f,1.6f};
            case EngineModel::Rotax657:return {1,0,0,0,0};
            default:return {.2876f,65,.10f,.35f,.86f};
        }
    }
    struct Insulation {float seal,engine,tail,tyres,wind,body;};
    static Insulation Cabin(EngineModel model,unsigned preset){
        if(!preset){
            switch(model){
                case EngineModel::Turbo3900:case EngineModel::FordDiesel66:preset=1;break;
                case EngineModel::Civic1500:case EngineModel::Ford300:case EngineModel::L6_japan:preset=2;break;
                case EngineModel::PomonaV8:preset=3;break;
                default:return {0,1,1,1,1,0}; // open seat
            }
        }
        if(preset==1)return {.53f,.84f,.74f,.66f,.57f,1.f};
        if(preset==2)return {.80f,.68f,.54f,.41f,.36f,.81f};
        return {.94f,.54f,.42f,.26f,.24f,.63f};
    }
    static float Wave(float& phase,float hz){
        phase+=hz/48000.f;
        phase-=std::floor(phase);
        return std::sin(6.2831853f*phase);
    }
    std::uint32_t seed=0x9465;
    float Noise(){seed=seed*1664525u+1013904223u;return float(seed>>8)/8388608.f-1.f;}
    EngineModel model;
    bool devilVoice;
    Source motor,tail[2],compressor;
    Filter seal,inside,side,forward,aperture,road,paved,slip,wind,rpm,shaft,charge,rich,fluid;
    Filter ventLow,ductLow,buffet,bus[8],rubber[2],air[2],body,thump,rumble[2],caseLow,boxLow;
    float tread[2]{},mesh{},converter{},driven{},gearHit{};
    Stereo previous{},hp{};
    int lastGear=-1;
public:
    explicit VehicleCabin(EngineModel m,bool devil=true):model(m),devilVoice(devil){}
    std::array<float,2> Tick(const EngineTelemetry& t,float mono,
                             EngineStems engine={},fairlady::wiring::Ports* patch=nullptr){
        const auto cab=Cabin(model,t.cabin);
        const float interior=inside.Tick(t.exterior?0.f:1.f,.0007f);
        constexpr float ports[]{0.f,.68f,.52f,1.f};
        const float open=aperture.Tick(ports[t.aperture&3],.00045f);
        const float closed=interior*(1.f-open);
        const float wall=seal.Tick(cab.seal*closed,.001f);
        const float pan=side.Tick(std::clamp(t.headSide,-1.f,1.f),.0014f);
        const float front=forward.Tick(std::clamp(t.headForward,-1.f,1.f),.0014f);
        const float v=road.Tick(std::min(100.f,t.rollingSpeed),.0008f);
        const float asphalt=paved.Tick(t.pavement,.00055f);
        const float scrub=slip.Tick(std::min(1.f,std::abs(t.slipSpeed)*.15f+t.braking*.44f+
                                              v*std::abs(t.steer)*.17f),.0008f);
        const float crank=rpm.Tick(t.rpm,.0012f);
        const float turbine=shaft.Tick(t.turbineRpm,.0012f);
        const float load=charge.Tick(t.combustionLoad,.00065f);
        const float fuel=rich.Tick(std::clamp((14.7f-t.afr)/2.4f,0.f,1.f),.0006f);
        float gain[8];
        for(unsigned i=0;i<8;++i)gain[i]=bus[i].Tick(t.mix[i],.001f);
        const auto pass=[&](float level){return std::lerp(1.f,level,closed);};
        Stereo out{};
        const float turbulence=Noise();
        float tyres[2]{},airflow[2]{};
        const Tread set=Tyres(model,t.rally);
        const float roll=std::clamp((v-2.f)/38.f,0.f,1.6f)*set.volume*t.contact;
        const float dynamicPressure=wind.Tick(v*v/2500.f,.00025f);
        const float gust=buffet.Tick(turbulence,.0008f);
        const float windLevel=dynamicPressure*(pass(cab.wind)+.45f*open*interior)*
                              std::clamp(1.f+6.f*gust,.6f,1.4f);
        const float roadBody=body.Tick(turbulence,.035f);
        for(int i=0;i<2;++i){
            const float white=Noise();
            const float speed=std::abs(v+(i?t.slipSpeed:0.f));
            const float hz=speed*set.blocks/(6.2831853f*set.radius);
            const float pattern=Wave(tread[i],hz*(i?.997f:1.003f)*(1.f+.08f*roadBody));
            const float rubberBand=rubber[i].Tick(white,set.hiss);
            const float hiss=rubberBand*(.135f+.24f*scrub)+pattern*set.pitch*(.015f+.13f*white);
            const float tyre=roll*pass(cab.tyres)*std::lerp(.28f*roadBody+.05f*white,hiss,asphalt);
            const float leak=air[i].Tick(white,.105f+.10f*open);
            const float breeze=windLevel*(.174f*leak+.26f*roadBody);
            tyres[i]=tyre;airflow[i]=breeze;
        }
        float trans=0.f;
        if(model==EngineModel::PomonaV8){
            constexpr float teeth[]{17,17,21,26,31,35,39};
            const float tooth=Wave(mesh,turbine/60.f*teeth[std::clamp(t.gear,0,6)]);
            const float slipRatio=fluid.Tick((1.f-t.lock)*std::min(1.f,std::abs(crank-turbine)/1700.f),.001f);
            const float pump=Wave(converter,crank*31.f/60.f)+.64f*Wave(driven,turbine*29.f/60.f);
            // The case transmits vibration under torque and fluid slip.
            // Avoid a permanent free-running gear or pump tone.
            trans=caseLow.Tick(.009f*load*tooth*std::min(v*.25f,1.f),.095f)+
                  boxLow.Tick(slipRatio*(.004f*pump+.038f*roadBody),.14f);
        }
        if(lastGear>=0&&t.gear!=lastGear)gearHit=.09f;
        lastGear=t.gear;
        gearHit*=.99915f;
        const float bump=thump.Tick(turbulence,.016f);
        float box=trans+gearHit*bump*4.f;
        float vibration=bump*roll*(.27f+.42f*(1.f-asphalt)+.21f*scrub);
        if(patch){
            namespace w=fairlady::wiring;
            w::Frame x{};
            x[w::Block]=engine.block;x[w::Intake]=engine.intake;x[w::Tail]=engine.exhaust;
            x[w::Right]=engine.otherTail;x[w::Turbo]=engine.compressor;
            x[w::Gear]=box;x[w::Tyre]=tyres[0];x[w::Shell]=airflow[0];x[w::Mount]=vibration;
            patch->Stereo(x,tyres[1],airflow[1]);
            engine={x[w::Block],x[w::Intake],x[w::Tail],x[w::Turbo],x[w::Right]};
            box=x[w::Gear];tyres[0]=x[w::Tyre];airflow[0]=x[w::Shell];vibration=x[w::Mount];
        }
        if(model==EngineModel::PomonaV8){
            // The duct has already radiated its pressure wave. There is
            // no separate shaft oscillator, artificial vent or intake hiss.
            const float nose=gain[0]*engine.block+gain[1]*((devilVoice?1.f:.21f)*engine.intake);
            out.Add(motor.Tick(nose,pan,front,wall,pass(cab.engine)));
            // Pressure in the charge system is not sound pressure at the
            // listener. Two acoustic high passes reject bulk surge flow.
            const float vent=engine.compressor-ventLow.Tick(engine.compressor,.026f);
            const float duct=vent-ductLow.Tick(vent,.026f);
            out.Add(compressor.Tick(gain[2]*.19f*duct,pan,front,wall,pass(cab.engine)));
            for(int bank=0;bank<2;++bank){
                const float x=bank?engine.otherTail:engine.exhaust;
                const float bass=rumble[bank].Tick(x,.028f);
                const float rear=gain[3]*(x+(devilVoice?fuel*.35f:1.f+fuel*2.f)*bass);
                const float direction=devilVoice?-.75f*pan+(bank?.65f:-.65f)*front:
                    -.94f*pan+(bank?.32f:-.32f)*front;
                out.Add(tail[bank].Tick(rear*(devilVoice?.82f:10.f),direction,-front,wall,pass(cab.tail)));
            }
        }else{
            out.Add(motor.Tick(gain[0]*mono,pan,front,wall,pass(cab.engine)));
        }
        out.l+=gain[5]*tyres[0]+gain[6]*airflow[0];
        out.r+=gain[5]*tyres[1]+gain[6]*airflow[1];
        const float chassis=interior*cab.body*(gain[4]*box+gain[7]*vibration);
        const float volume=model==EngineModel::PomonaV8?t.gain*std::clamp(t.rpm/350.f,0.f,1.f):1.f;
        const auto limit=[&](float x){
            // Other engines have already gone through their calibrated limiter.
            if(model!=EngineModel::PomonaV8&&std::abs(x)<=.8f)return x;
            if(model!=EngineModel::PomonaV8)return std::copysign(.8f+.2f*std::tanh((std::abs(x)-.8f)*5),x);
            return std::tanh(x*volume);
        };
        Stereo y{limit(out.l+chassis),limit(out.r+chassis)};
        if(model!=EngineModel::PomonaV8)return {y.l,y.r};
        hp={y.l-previous.l+.995f*hp.l,y.r-previous.r+.995f*hp.r};
        previous=y;
        return {std::clamp(hp.l,-1.f,1.f),std::clamp(hp.r,-1.f,1.f)};
    }
};
}
