#pragma once
#include "Trip.h"
#include <cstdint>

namespace OASIS::GT94 {
// Procedural exhaust study. Feed the mechanical crank speed at 48 kHz.
// The two banks share a crank. Combustion, pipe pressure and cabin filters
// keep their history through shifts, throttle lifts and glass transitions.
class V8 {
    struct Pipe {
        std::array<double,512> path{};
        unsigned head=0;
        double pressure=0,edge=0,wall=0,dc=0,low=0,air=0,burst=0;
        double Tick(unsigned length,double noise){
            burst*=.998;
            pressure*=.966;
            edge*=.87;
            const double source=pressure-.88*edge+noise*(.32*pressure+burst);
            const double reflection=path[(head-length)&511];
            wall+=.24*(reflection-wall);
            path[head]=source-.69*wall;
            head=(head+1)&511;
            const double sound=source+.87*wall+.36*path[(head-length/2)&511];
            dc+=.005*(sound-dc);
            low+=.054*(sound-dc-low);
            air+=.41*(sound-dc-air);
            return .8*low+.64*air;
        }
    };
    Pipe pipes[2];
    unsigned cylinder=0;
    std::uint32_t seed=94;
    double phase=0,demand=0,fill=0,lift=0,residue=0,vent=0;
    double cabin[2]{},bass[2]{};
    double Noise(){
        seed=1664525u*seed+1013904223u;
        return seed/2147483648.-1.;
    }
public:
    static constexpr int rate=48000;
    std::array<double,2> Tick(double rpm,double throttle,bool outside,Opening opening){
        rpm=std::clamp(rpm,0.,9400.);
        throttle=std::clamp(throttle,0.,1.);
        // Fast intake closure, slower exhaust unloading. No delay applied to rpm.
        demand+=(throttle-demand)*.004;
        fill+=(demand-fill)*(demand>fill?.00077:.00022);
        const double hot=std::clamp((rpm-1500.)/3500.,0.,1.);
        lift+=(hot*(1.-demand)-lift)*.00031;
        residue=std::max(residue*.999967,std::max(0.,fill-demand)*hot);
        phase+=rpm/(15.*rate);
        if(phase>=1.){
            phase-=1.;
            auto& bank=pipes[cylinder%2];
            constexpr double voice[]={1.,.93,.82,.98,1.08,.81,.95,1.05};
            const double scatter=Noise();
            const double compression=.31*lift*(1.+.47*scatter);
            const double combustion=(.24+.88*fill)*(rpm>8800?.2:1.);
            double impulse=(combustion+compression)*voice[cylinder]*(1.+.106*scatter);
            // Occasional unburnt charge ignites after the intake has closed.
            if(lift>.39 && residue>.06 && Noise()<(-1.+.105*residue)){
                impulse+=1.75*residue;
                bank.burst+=1.12*residue;
                residue*=.76;
            }
            bank.pressure+=impulse;
            bank.edge+=impulse;
            cylinder=(cylinder+1)%8;
        }
        const double a=pipes[0].Tick(337,Noise()),b=pipes[1].Tick(359,Noise());
        constexpr double open[]={.0,.53,.35,.78};
        vent+=((outside?1.:open[static_cast<int>(opening)])-vent)*.00033;
        std::array<double,2> result{};
        for(int i=0;i<2;i++){
            const double raw=i?.74*b+.38*a:.74*a+.38*b;
            cabin[i]+=.10*(raw-cabin[i]);
            bass[i]+=.044*(cabin[i]-bass[i]);
            const double muffled=.34*cabin[i]+.44*bass[i];
            result[i]=.86*std::tanh(2.2*std::lerp(muffled,raw,vent));
        }
        return result;
    }
};
}
