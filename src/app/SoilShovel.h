#pragma once
#include "EarthSoilAdmission.h"

namespace OASIS::Interaction {
// Port of team/capacites 92e4411 HandlingShovel::Stroke onto the planetary
// soil. No yard, fake stockpile or trench-specific liquid reservoir.
class Shovel {
    std::array<Matter::SoilColumn,9> load_{};
public:
    double Volume()const{
        double sum=0.;
        for(const auto& c:load_)sum+=c.thicknessM;
        return sum*EarthSoilAdmission::Cell*EarthSoilAdmission::Cell;
    }
    bool Stroke(Matter::SoilPatch& patch,Matter::SoilCellKey at){
        std::array<Matter::SoilCellKey,9> keys{};
        for(int i=0;i<9;++i){
            keys[i]={at.x+i%3-1,at.y+i/3-1};
            if(!patch.InMatterDomain(keys[i]))return false;
        }
        const bool unload=Volume()>0.;
        for(int i=0;i<9;++i){
            const auto key=keys[i];
            if(unload)patch.Deposit(key,std::exchange(load_[i],Matter::SoilColumn{}));
            else{
                const double depth=.0033/(9.*patch.CellSize()*patch.CellSize());
                const auto c=patch.Read(key);
                if(patch.RootSupports(c))patch.WorkRootFace(key,patch.ContactRoot(c.cover).fractureJm2);
                if(!patch.PackedGravel(c))load_[i]=patch.Extract(key,depth);
            }
        }
        return unload||Volume()>0.;
    }
    bool Use(EarthSoilAdmission& earth,WorldPoint grip,WorldPoint forward,double reach){
        auto region=earth.Acquire(grip);
        if(!region)return false;
        for(int i=0;i<=40&&.05*i<reach;++i){
            const auto point=grip+forward*(.05*i);
            const auto p=region->Local(point);
            if(!region->Owns(p))break;
            const auto floor=region->Position(p,region->soil.Height(p));
            if(EarthGeo::Dot(point-floor,region->up)>.12)continue;
            return Stroke(region->patch,region->patch.Key(p));
        }
        return false;
    }
};
}
