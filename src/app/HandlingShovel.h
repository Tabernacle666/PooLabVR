#pragma once
#include "EarthSoilAdmission.h"
#include "VehicleInteraction.h"

namespace OASIS {
class HandlingShovel {
    int64_t downAt_{};
    bool equipped_{},triggerReady_{};

    // Carry the actual nine samples. Retain their composition and shear
    // histories across unequip, boarding and parking until the next drop.
    std::array<Matter::SoilColumn,9> load_{};
public:
    bool Equipped()const{return equipped_;}
    double Volume()const{
        double sum=0.;
        for(const auto& c:load_)sum+=c.thicknessM;
        return sum*EarthSoilAdmission::Cell*EarthSoilAdmission::Cell;
    }
    Matter::SoilHistory Contents()const{
        Matter::SoilHistory h{};
        double depth=0.;
        for(const auto& c:load_){
            h=Matter::MixSoilHistory(h,depth,c.history,c.thicknessM);
            depth+=c.thicknessM;
        }
        return h;
    }
    bool Pull(double trigger){
        if(trigger<.10)triggerReady_=true;
        if(!triggerReady_||trigger<.30)return false;
        triggerReady_=false;return true;
    }
    void Input(bool available,bool pressed,bool down,int64_t now){
        if(!available){downAt_=0;triggerReady_=false;return;}
        if(pressed&&down)downAt_=now;
        if(!down&&downAt_){
            const auto dt=now-std::exchange(downAt_,0);
            if(dt>=0&&dt<VehicleInteraction::ExitHoldNs()){equipped_=!equipped_;triggerReady_=false;}
        }
    }
    bool Stroke(Matter::SoilPatch& patch,Matter::SoilCellKey at){
        if(!equipped_)return false;
        std::array<Matter::SoilCellKey,9> keys{};
        for(int i=0;i<9;++i){
            keys[i]={at.x+i%3-1,at.y+i/3-1};
            if(!patch.InMatterDomain(keys[i]))return false;
        }
        const bool unload=Volume()>0.;
        for(int i=0;i<9;++i){
            if(unload)patch.Deposit(keys[i],std::exchange(load_[i],Matter::SoilColumn{}));
            else{
                const auto key=keys[i];
                const double depth=.012/(9.*patch.CellSize()*patch.CellSize());

                const auto c=patch.Read(key);
                if(patch.RootSupports(c))patch.WorkRootFace(key,patch.ContactRoot(c.cover).fractureJm2);
                load_[i]=patch.PackedGravel(c)?Matter::SoilColumn{}:patch.Extract(key,depth);
            }
        }
        return unload||Volume()>0.;
    }
    bool Use(EarthSoilAdmission& earth,WorldPoint grip,WorldPoint forward){
        if(!equipped_)return false;
        auto region=earth.Acquire(grip);
        if(!region)return false;
        for(int i=0;i<=40;++i){
            const auto point=grip+forward*(.05*i);
            const auto p=region->Local(point);
            if(!region->Owns(p))break;
            const auto floor=region->Position(p,region->soil.Height(p)+region->patch.WaterDepth(region->patch.Key(p)));
            const auto gap=EarthGeo::Dot(point-floor,region->up);
            if(gap>.17)continue;
            if(Stroke(region->patch,region->patch.Key(p))){
                if(region->patch.WaterDepth(region->patch.Key(p))>0.)earth.Ring(*region,p,.31);
                return true;
            }
            // Empty asphalt in the reach margin must not hide a bank just
            // beyond it. Never tunnel through a solid floor.
            if(gap<=0.)break;
        }
        return false;
    }
};
}
