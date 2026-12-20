#pragma once
#include "VehicleEngineDsp.h"
#include <cmath>
#include <algorithm>
#include "../src/Devil.h"

namespace OASIS::GT94 {
// Original Fairlady curve for comparisons, July cross-plane for the green GT.
// The engine's air/fuel flow, RPM and exhaust state always come from the car.
template<unsigned Cylinders,bool sport=false> class Fairlady {
    static_assert(Cylinders==6||Cylinders==8);
    static constexpr bool gt=Cylinders==8;
    static_assert(!sport||gt);
    fairlady::devil::Recipe tune{};
    float blockHz=sport?148.f:235.f,damping=sport?.23f:.19f,runner=.48f,loss=.18f;
    float ductHz=2850,inletM=.42f,plenumM3=.0048f,collectorM3=.0036f,open=118,down=.92f,tip=.62f;
    std::array<int,12> ignition=sport?fairlady::devil::crossPlane:std::array<int,12>{1,5,3,7,4,8,2,6,9,10,11,12};
    std::array<int,12> banks=sport?std::array<int,12>{0,1,0,1,0,1,0,1}:std::array<int,12>{0,0,0,0,1,1,1,1};
    std::array<float,12> phase{};
    fairlady::devil::Pipes split;
    fairlady::devil::Filter body,inletHP;
    static constexpr float pi=3.14159265358979323846f,tau=2*pi;
    static constexpr float displacement=gt&&!sport?.0035f:.00296f;
    static constexpr float area(float d){return pi*(d*.5f)*(d*.5f);}
    static float sound(float t){return std::sqrt(1.4f*287.05f*std::clamp(t,180.f,1600.f));}
    static float helmholtz(float c,float volume,float diameter,float neck){
        return c/tau*std::sqrt(area(diameter)/(volume*(neck+.85f*diameter)));
    }
    static constexpr float transfer(float a,float b){return 2*area(a)/(area(a)+area(b));}
    static float wrap(float p){return p-std::floor(p);}
    static float unit(float x){return std::clamp(x,0.f,1.f);}
    static float smooth(float x){x=unit(x);return x*x*(3-2*x);}
    static float approach(float& y,float x,float k){return y+=k*(x-y);}
    struct Mode {
        float a{},b{},gain{},last{},older{};
        void Set(float hz,float damping){
            const float angle=tau*hz/rate,r=std::exp(-angle*damping);
            a=2*r*std::cos(angle);b=-r*r;gain=1-r;
        }
        float Tick(float x){
            const float y=gain*x+a*last+b*older;
            older=last;last=std::abs(y)<1.e-20f?0.f:y;
            return last;
        }
    };
    template<unsigned N=512> struct Pipe {
        static_assert(!(N&(N-1)));
        float data[N]{},wall{};
        unsigned pos{};
        float Tick(float x,float length,float feedback=0,float damping=0){
            const float d=std::clamp(length,1.f,float(N-2));
            const unsigned i=unsigned(d);
            const float y=std::lerp(data[(pos-i)&(N-1)],data[(pos-i-1)&(N-1)],d-float(i));
            if(feedback!=0)x+=feedback*approach(wall,y,1-damping);
            data[pos]=std::abs(x)<1.e-20f?0.f:x;
            pos=(pos+1)&(N-1);
            return y;
        }
    };
    // Equal runner lengths within a bank make the path linear to the collector.
    // Tabulate the sums once, preserving each cylinder's force projection.
    struct Cycle {
        static constexpr unsigned size=8192;
        struct Point {float force{},gas{},difference{};};
        std::array<Point,size> curve{};
        std::array<float,size> discharge{},loadPulse{};
        void Build(const fairlady::devil::Recipe& tune,const std::array<int,12>& order,
                   const std::array<int,12>& bank,const std::array<float,12>& trim){
            curve.fill({});
            constexpr float amplitudes[]{1,.5f,.333333f,.25f,.2f,.166667f,.142857f,.125f,
                .111111f,.1f,.090909f,.083333f,.076923f,.071429f,.066667f,.0625f};
            std::array<float,size> pulse{};
            float norm=0;
            for(unsigned i=0;i<16;++i){
                norm+=amplitudes[i];
                for(unsigned j=0;j<size;++j)pulse[j]+=amplitudes[i]*std::cos(tau*(i+1)*j/size);
            }
            if constexpr(sport)
                for(unsigned j=0;j<size;j++){
                    float age=720.f*j/size;
                    discharge[j]=fairlady::devil::Valve(age,pulse[j]/norm,0,1,tune);
                    loadPulse[j]=fairlady::devil::Valve(age,0,1,1,tune)-fairlady::devil::Valve(age,0,0,1,tune);
                }
            for(unsigned i=0;i<Cylinders;++i){
                const bool right=gt?bank[order[i]-1]!=0:(i&1)!=0;
                const float projection=std::cos(((right?1.f:-1.f)*(gt?45.f:30.f)-30.f)*pi/180.f);
                for(unsigned j=0;j<size;++j){
                    const float p=wrap(float(j)/size-float(i)/Cylinders-trim[order[i]-1]/720.f)*size;
                    const unsigned k=unsigned(p);
                    const float x=std::lerp(pulse[k&(size-1)],pulse[(k+1)&(size-1)],p-k)/(norm*Cylinders);
                    curve[j].force+=projection*x;
                    curve[j].gas+=x;
                    curve[j].difference+=right?x:-x;
                }
            }
        }
        float Puff(float phase,float load)const{
            const float p=wrap(phase)*size;
            const unsigned i=unsigned(p);
            return std::lerp(discharge[i&(size-1)],discharge[(i+1)&(size-1)],p-i)
                 +load*std::lerp(loadPulse[i&(size-1)],loadPulse[(i+1)&(size-1)],p-i);
        }
        Point Read(float t)const{
            const float p=wrap(t)*size;
            const unsigned i=unsigned(p);
            const auto& a=curve[i&(size-1)];const auto& b=curve[(i+1)&(size-1)];
            return {std::lerp(a.force,b.force,p-i),std::lerp(a.gas,b.gas,p-i),std::lerp(a.difference,b.difference,p-i)};
        }
    } cycle;
    Mode block,plenum,duct,diffuser,volute,cooler;
    Pipe<> inlet;
    struct Exhaust {
        Mode collector;
        Pipe<> runner,downpipe,neck,first,interconnect,second,tail;
        float Tick(float pulse,float e,float load,float trim,const Fairlady& spec,fairlady::wiring::Ports* ports,int bank){
            const float length=spec.runner+trim;
            float x=runner.Tick(pulse,length*e)*std::exp(-spec.loss*length)*transfer(.036f,.052f);
            x=(.58f*x+.82f*collector.Tick(x))*(1-.42f*unit(load));
            if(ports)x=ports->Gas(x,bank);
            x=neck.Tick(downpipe.Tick(x,spec.down*e)*std::exp(-spec.loss*spec.down),.10f*e);
            constexpr float t1=transfer(.066f,.24f),t2=transfer(.050f,.22f);
            x*=t1;
            x=.62f*x+.52f*first.Tick(x,.80f*e,(t1-1)*.62f,.38f);
            x=interconnect.Tick(x*transfer(.24f,.05f),.24f*e)*t2;
            x=.62f*x+.52f*second.Tick(x,.68f*e,(t2-1)*.54f,.46f);
            float outlet=tail.Tick(x*transfer(.22f,.06f),spec.tip*e)*std::exp(-spec.loss*spec.tip);
            if(ports)ports->Outlet(outlet,bank);
            return outlet;
        }
    } pipes[gt?2:1];
    Pipe<> compressorIn,diffuserPipe,scroll,charge,post;
    Pipe<8192> intercooler;
    struct Eddy {
        std::uint32_t seed{};
        float low{},high{},lo{},hi{},weight{};
        float Tick(){
            seed^=seed<<13;seed^=seed>>17;seed^=seed<<5;
            const float n=std::int32_t(seed)/2147483648.f;
            return (approach(high,n,hi)-approach(low,n,lo))*weight;
        }
    } eddy[8];
    float bladePhase{},wheelPhase{},surgePhase{},crank{},rpm{},pedal{},load{},flow{},map=-.6f;
    float back{},intakeK=298,exhaustK=650,rotor{},boost{},mach{},mass{},margin=1,choke=1;
    static float blade(float& phase,float hz){
        if(hz<=0||hz>=rate*.45f)return 0;
        phase=wrap(phase+hz/rate);
        return std::sin(tau*phase);
    }
    void Modes(const VehicleLab::EngineTelemetry& t){
        const float c=sound(t.intakeK),e=sound(t.exhaustK);
        block.Set(blockHz,damping);plenum.Set(helmholtz(c,plenumM3,.085f,.10f),.2f+.12f*.22f);
        for(auto& pipe:pipes)pipe.collector.Set(helmholtz(e,collectorM3,.052f,.12f),.16f+.10f*.18f);
        duct.Set(ductHz,.46f);
        diffuser.Set(c/(pi*.092f),.24f);volute.Set(c/(pi*(.092f+.055f)),.20f);
        cooler.Set(helmholtz(c,.0046f,.060f,.46f),.16f+.48f*.45f);
        const float velocity=t.compressorKgS*287.05f*t.intakeK/(101325.f*area(.046f));
        constexpr float scales[]{.020f,.032f,.052f,.085f,.140f,.230f,.380f,.620f};
        for(unsigned i=0;i<8;++i){
            auto& band=eddy[i];
            const float hz=std::clamp(velocity/(tau*.046f*scales[i]),45.f,rate*.4f);
            band.lo=-std::expm1(-tau*.52f*hz/rate);
            band.hi=-std::expm1(-tau*std::min(rate*.44f,hz*1.85f)/rate);
        }
    }
    float Compressor(float c){
        // Pressure ripple is admitted through the duct only. The balanced
        // Z31 housing has zero radiated shaft tone, including at full boost.
        float bands[8],turbulence=0;
        for(int i=0;i<8;++i)turbulence+=bands[i]=eddy[i].Tick();
        const float pressure=rotor>250.f?boost:0.f;
        const float rho=101325.f/(287.05f*intakeK);
        const float velocity=mass/(rho*area(.046f));
        const float q=.5f*rho*velocity*velocity;
        const float air=unit(mass/.008f);
        const float suction=turbulence*std::min(2.5f,q/4200.f)*std::sqrt(pressure/.85f)*.045f*std::sqrt(3.f);
        const float leak=(.48f*bands[5]+.78f*bands[6]+bands[7])*(pressure/.90f)*(.00025f/.060f/.006f)*mach*.022f;
        const float comp=blade(bladePhase,rotor/60.f*15.f),turb=blade(wheelPhase,rotor/60.f*12.f);
        const float ripple=(.76f*comp+.24f*turb)*air*pressure*mach*.010f;
        const float surge=blade(surgePhase,c/(4*(1.08f+.0046f/area(.055f))))*
            smooth((.22f-margin)/.42f)*.08f*(pressure/.70f)*(.36f+.64f*std::abs(suction));
        const float loss=(.35f*bands[4]+.72f*bands[5]+.94f*bands[6]+1.15f*bands[7])*
            smooth((.20f-choke)/.36f)*.04f*air*(rotor>250.f);
        const float excitation=suction*(1+.16f*(.65f*comp+.2f*turb))+leak+.24f*ripple+surge+loss;
        const float scale=rate/c;
        float x=compressorIn.Tick(excitation,.32f*scale);
        x=diffuserPipe.Tick(x*transfer(.060f,.092f)+ripple,.016f*scale);
        x=.68f*x+.52f*diffuser.Tick(x);
        const float tongue=comp*(1-smooth(.006f/.092f/.16f))*pressure*.014f*air*(.35f+.65f*std::abs(x));
        x=scroll.Tick(x+tongue,pi*.092f*.72f*scale);
        x=charge.Tick(.72f*x+.46f*volute.Tick(x),.62f*scale);
        const float echo=intercooler.Tick(x,scale*.0046f/area(.0045f),.18f*.52f,.62f+.30f*.48f);
        x=(.62f*x+.44f*cooler.Tick(echo))*(1-.74f*.48f);
        return duct.Tick(post.Tick(x*transfer(.055f,.060f),.46f*scale))*.030f;
    }
public:
    static constexpr int rate=48000;
    template<class Parameters> void SetLab(const Parameters& p){
        const auto& motor=p.engine;
        const bool changed=ignition!=motor.firingOrder||banks!=motor.cylinderBank||phase!=motor.ignitionPhaseTrimDegrees||
          (sport&&(tune.rise!=p.pipes.rise||tune.decay!=p.pipes.decay||tune.blow!=p.pipes.blow));
        ignition=motor.firingOrder;banks=motor.cylinderBank;phase=motor.ignitionPhaseTrimDegrees;
        blockHz=motor.blockModalFrequencyHz;damping=motor.blockDampingRatio;open=motor.exhaustValveOpenDegreesAfterFire;
        inletM=p.intake.runnerLengthM;plenumM3=p.intake.plenumVolumeM3;ductHz=p.turbo.ductModalFrequencyHz;
        runner=p.exhaust.runnerLengthM;loss=p.exhaust.wallLossNepersPerM;
        collectorM3=p.exhaust.manifoldVolumeM3;down=p.exhaust.downpipeLengthM;tip=p.exhaust.tailpipeLengthM;
        tune=p.pipes;
        if(changed)cycle.Build(tune,ignition,banks,phase);
        if constexpr(sport)split.Prepare(tune,runner,loss);
    }
    Fairlady(){
        cycle.Build(tune,ignition,banks,phase);
        if constexpr(sport){
            split.Prepare(tune,.48f,.18f);
            body.Set(22,true,true);inletHP.Set(22,true,true);
        }
        for(unsigned i=0;i<8;++i){
            eddy[i].seed=0x6d2b79f5u^(0x9e3779b9u*(i+1));
            eddy[i].weight=1/std::sqrt(float(i+1));
        }
    }
    void Render(std::span<VehicleLab::EngineStems> samples,const VehicleLab::EngineTelemetry& t,fairlady::wiring::Ports* ports=nullptr){
        Modes(t);
        const float events=t.rpm*Cylinders/120.f;
        const float burnt=.001f*std::min(t.fuelGps,t.airGps/14.7f);
        const float pressure=events>.05f?std::clamp(burnt/events*44.e6f*.29f*.23f/(displacement/Cylinders),0.f,6.5e6f):0.f;
        const float piston=pressure*area(gt&&!sport?.085f:.087f)/22000.f;
        const float k=1-std::exp(-1.f/(rate*(t.rpm>0?.018f:.060f)));
        constexpr float calibration=199.05359f; // +12 dB / 0.020 full scale
        for(auto& sample:samples){
            approach(rpm,t.rpm,k);approach(pedal,t.throttle,k);approach(load,t.combustionLoad,k);
            approach(flow,t.airGps,k);approach(map,t.manifoldBar,k);approach(back,t.exhaustBar,k);
            approach(intakeK,t.intakeK,k);approach(exhaustK,t.exhaustK,k);
            approach(rotor,t.fanRpm,k);approach(boost,t.boostBar,k);approach(mach,t.tipMach,k);
            approach(mass,t.compressorKgS,k);approach(margin,t.surgeMargin,k);approach(choke,t.chokeMargin,k);
            crank=wrap(crank+(rpm/60.f)*.5f/rate);
            const float c=sound(intakeK),e=rate/sound(exhaustK);
            const float force=block.Tick(cycle.Read(crank).force*piston);
            const float vacuum=std::clamp(-map+std::max(0.f,pedal-.15f)*.35f,0.f,1.4f);
            const float pulse=-cycle.Read(crank-.5f).gas*vacuum*std::min(1.4f,flow/280.f);
            const float mouth=inlet.Tick(pulse,inletM*rate/c)*std::exp(-.22f*inletM);
            const float intake=.45f*mouth*transfer(.038f,.085f)+.85f*plenum.Tick(mouth);
            const auto valve=cycle.Read(crank-open/720.f);
            const float amplitude=(pressure/6.5e6f)*std::min(1.6f,.18f+back);
            if constexpr(sport){
                float sum[2]{};
                for(unsigned slot=0;slot<8;slot++){
                    int i=ignition[slot]-1;
                    const float puff=cycle.Puff(crank-open/720.f-float(slot)/8.f-phase[i]/720.f,load);
                    sum[banks[i]]+=split.Primary(i,puff*amplitude,e);
                }
                // Feed the cabin separate radiators. Crossfeed, head delay, roof
                // and final saturation belong to the moving listener there.
                const float scale=tune.drive*tune.level;
                const float common=pipes[0].Tick(valve.gas*amplitude,e,load,0,*this,ports,0)*.070f*tune.common;
                const float travel=rate/std::sqrt(1.4f*287.f*std::max(295.f,exhaustK));
                sample={body.Tick(force*.035f)*scale,
                        inletHP.Tick(intake*.055f*tune.intake)*scale,
                        (split.Exit(0,ports?ports->Side(sum[0],0):sum[0],travel,tune)+.5f*common)*scale,
                        Compressor(c)*calibration,
                        (split.Exit(1,ports?ports->Side(sum[1],1):sum[1],travel,tune)+.5f*common)*scale};
            }else{
                // The V6 has a common collector. On the GT the alternating
                // banks pressurize separate exhausts on the same crank.
                const float left=pipes[0].Tick((valve.gas-(gt?valve.difference:0.f))*amplitude,e,load,gt?-.036f:0.f,*this,ports,0);
                float right=left;
                if constexpr(gt)right=pipes[1].Tick((valve.gas+valve.difference)*amplitude,e,load,.042f,*this,ports,1);
                sample={force*.035f*calibration,intake*.055f*calibration,left*.070f*calibration,
                        Compressor(c)*calibration,right*.070f*calibration};
            }
            if(ports)ports->NextPressure();
        }
    }
};
using V8=Fairlady<8,true>;
}
