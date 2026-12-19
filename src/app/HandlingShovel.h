#pragma once
#include "EarthSoilAdmission.h"
#include "VehicleInteraction.h"

namespace OASIS {
class HandlingShovel {
    int64_t downAt_{};
    bool equipped_{};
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
    void Input(bool available,bool pressed,bool down,int64_t now){
        if(!available){downAt_=0;return;}
        if(pressed&&down)downAt_=now;
        if(!down&&downAt_){
            const auto dt=now-std::exchange(downAt_,0);
            if(dt>=0&&dt<VehicleInteraction::ExitHoldNs())equipped_=!equipped_;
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
            else load_[i]=patch.Extract(keys[i],.012/(9.*patch.CellSize()*patch.CellSize()));
        }
        return unload||Volume()>0.;
    }
    bool Use(EarthSoilAdmission& earth,WorldPoint grip,WorldPoint forward){
        auto region=earth.Acquire(grip);
        if(!region)return false;
        // Blade lip at 1.38 m. Allow a small reach margin in seated VR,
        // and stop at the first bank even if the controller is inside it.
        for(int i=0;i<=32;++i){
            const auto point=grip+forward*(.05*i);
            const auto p=region->Local(point);
            if(!region->Owns(p))break;
            const auto floor=region->Position(p,region->soil.Height(p));
            if(EarthGeo::Dot(point-floor,region->up)<=.09)
                return Stroke(region->patch,region->patch.Key(p));
        }
        return false;
    }
};
}
