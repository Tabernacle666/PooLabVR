#pragma once
#include "EarthSoilAdmission.h"

namespace OASIS::Coop {
// Continuous contact for PATCH-016. The cutting lip passes through the
// world even with both triggers released. No stored load or release state.
struct Blade {
    static constexpr double ForceN=4200.,Density=1500.;
    WorldPoint previous{};
    bool valid{};
    double scatterWait{};
    double Sweep(EarthSoilAdmission& earth,WorldPoint tip,WorldPoint right,WorldPoint forward,
                 WorldPoint up,double dt){
        const auto start=previous;
        previous=tip;
        const auto delta=tip-start;
        const double length=delta.Length();
        const bool prime=!valid;valid=true;
        if(prime||dt<=0.||length<.0001||length>1.2)return 0.;
        const double speed=std::min(10.,length/dt);
        const auto velocity=delta*(speed/length);
        const double rise=EarthGeo::Dot(velocity,up);
        const auto horizontal=velocity-up*rise;
        const double attack=std::clamp(-EarthGeo::Dot(forward,up),0.,1.);
        const double scoop=std::clamp(.35+rise*.24+.26*horizontal.Length()-.5*attack,0.,1.);
        const auto eject=horizontal*.74+up*(.16*speed+scoop*(1.1+.34*speed));
        const double launchSpeed=eject.Length();
        // Limited by impulse, excavation work and swept blade volume.
        const double limit=std::min({ForceN*dt/(Density*std::max(1.,launchSpeed)),
            ForceN*length/(20000.+.5*Density*launchSpeed*launchSpeed),.19*.15*length});
        scatterWait-=dt;
        double moved=0.;
        const int steps=std::max(1,int(std::ceil(length/.045)));
        auto region=earth.Acquire(tip);
        if(!region)return 0.;
        for(int i=1;i<=steps;++i){
            const auto point=start+delta*(double(i)/steps);
            for(int edge:{0,-1,1}){
                auto p=point+right*(edge*.085)-forward*(edge?.083:0.);
                if(!region->Owns(region->Local(p))){
                    region=earth.Acquire(p);
                    if(!region)return moved;
                }
                auto& patch=region->patch;
                auto at=region->Local(p);
                // When walking up a steep face the lip may already be far
                // under the top. Cut where the blade enters the face. Keep
                // the original motion/force budget even if buried throughout.
                if(EarthGeo::Dot(region->Position(at,region->soil.Height(at))-p,up)>.16){
                    for(int j=0;j<14;++j){
                        const auto candidate=p-forward*.08;
                        const auto q=region->Local(candidate);
                        if(!patch.InMatterDomain(patch.Key(q)))break;
                        const auto floor=region->Position(q,region->soil.Height(q));
                        const double depth=EarthGeo::Dot(floor-candidate,up);
                        if(depth<0.)break;
                        p=candidate;at=q;
                        if(depth<.10)break;
                    }
                }
                const auto key=patch.Key(at);
                if(!patch.InMatterDomain(key))continue;
                const double water=patch.WaterDepth(key);
                const auto top=region->Position(at,region->soil.Height(at)+water);
                const double contact=EarthGeo::Dot(top-p,up)+.024;
                if(contact<=0.)continue;
                const double area=patch.CellSize()*patch.CellSize();
                const double depth=std::min({contact,.075,limit/(3.*steps*area)});
                const auto original=patch.Read(key);
                const double liquid=patch.TakeWater(key,depth);
                if(patch.RootSupports(original)&&liquid<depth)
                    patch.WorkRootFace(key,ForceN*length/(3.*steps*area));
                auto cut=patch.PackedGravel(original)?Matter::SoilColumn{}:patch.Extract(key,depth-liquid);
                if(liquid>0.){
                    Matter::SoilHistory h{};h.waterFraction=1.;
                    cut.history=Matter::MixSoilHistory(cut.history,cut.thicknessM,h,liquid);
                    cut.thicknessM+=liquid;
                }
                if(cut.thicknessM<=0.)continue;
                const double volume=area*cut.thicknessM;
                // A large clod must start clear of the surface or the flight
                // solver immediately deposits it back into the cut.
                const double radius=std::cbrt(volume*.23873241464);
                if(earth.Launch(top+up*std::max(.035,radius+.005),eject,volume,cut.history,true)){
                    moved+=volume;
                    if(scatterWait<=0.){
                        earth.Scatter(top,up,horizontal*(1./std::max(1.,horizontal.Length())),cut.history,speed*.64);
                        if(liquid>0.)earth.Ring(*region,at,.28+.055*speed);
                        scatterWait=.06;
                    }
                }else patch.Deposit(key,cut);
            }
        }
        return moved;
    }
};
}
