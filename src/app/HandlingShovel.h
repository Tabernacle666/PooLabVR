#pragma once
#include "EarthSoilAdmission.h"
#include "VehicleInteraction.h"

namespace OASIS {
class HandlingShovel {
    int64_t downAt_{},lastStroke_{},lastSample_{};
    WorldPoint previousTip_{};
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
    // No trigger required for stirring. Use the tracked cutting edge, not
    // the grip, and do not turn a tracking jump into a splash.
    bool Stir(EarthSoilAdmission& earth,WorldPoint grip,WorldPoint forward,int64_t now){
        const auto tip=grip+forward*1.38;
        const double dt=double(now-lastSample_)*1.e-9;
        const double travel=(tip-previousTip_).Length();
        previousTip_=tip;lastSample_=now;
        if(!equipped_||dt<=0.||dt>.12||travel>.65||travel<dt*.08||now-lastStroke_<85000000)return false;
        const auto* r=earth.YardRegion();
        if(!r||(tip-r->anchor).Length()>100.)return false;
        const auto p=r->Local(tip);
        const auto k=r->patch.Key(p);
        if(!r->patch.InTrench(k)||r->patch.WaterDepth(k)<.002)return false;
        const double h=EarthGeo::Dot(tip-r->Position(p,r->trenchDatum+r->patch.Trench().level),r->up);
        if(h>.035||h< -r->patch.WaterDepth(k)-.04)return false;
        earth.Ring(*r,p,std::clamp(.30+.42*travel/dt,.30,1.2)/(1.+std::abs(h)));
        lastStroke_=now;
        return true;
    }
    bool Stroke(Matter::SoilPatch& patch,Matter::SoilCellKey at,bool bed=false){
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
                const double water=bed?0.:patch.TakeWater(key,depth);
                const auto c=patch.Read(key);
                if(water<depth&&patch.RootSupports(c))patch.WorkRootFace(key,patch.ContactRoot(c.cover).fractureJm2);
                auto cut=patch.PackedGravel(c)?Matter::SoilColumn{}:patch.Extract(key,depth-water);
                Matter::SoilHistory liquid{};liquid.waterFraction=1.;
                cut.history=Matter::MixSoilHistory(cut.history,cut.thicknessM,liquid,water);
                cut.thicknessM+=water;load_[i]=cut;
            }
        }
        return unload||Volume()>0.;
    }
    bool Use(EarthSoilAdmission& earth,WorldPoint grip,WorldPoint forward){
        if(!equipped_)return false;
        auto region=earth.Acquire(grip);
        if(!region)return false;
        // Second click throws the entire load. A small upward bias makes a
        // seated wrist gesture sufficient. Aim straight down to empty in place.
        if(Volume()>0.&&EarthGeo::Dot(forward,region->up)>-.92){
            const auto flat=forward-region->up*EarthGeo::Dot(forward,region->up);
            const auto heading=flat.Length()<1.e-5?region->north:flat*(1./flat.Length());
            const double pitch=std::clamp(EarthGeo::Dot(forward,region->up)+.38,.18,.90);
            const auto v=heading*(5.8*std::sqrt(1.-pitch*pitch))+region->up*(5.8*pitch);
            auto at=grip+forward*1.22;
            const auto p=region->Local(at);
            if(!region->Owns(p))return false;
            const auto floor=region->Position(p,region->soil.Height(p)+region->patch.WaterDepth(region->patch.Key(p))+.20);
            if(EarthGeo::Dot(at-floor,region->up)<0.)at=floor;
            if(!earth.Launch(at,v,Volume(),Contents()))return false;
            load_={};return true;
        }
        // Underwater a ray from the grip already starts in water. Work at
        // the blade instead, including the exposed bed below the free surface.
        const auto tip=grip+forward*1.38;
        const auto q=region->Local(tip);
        const auto key=region->patch.Key(q);
        if(region->patch.InTrench(key)&&region->patch.WaterDepth(key)>.001){
            const double gap=EarthGeo::Dot(tip-region->Position(q,region->soil.Height(q)),region->up);
            if(gap<=region->patch.WaterDepth(key)+.14&&gap>-.50&&Stroke(region->patch,key,gap<=.09)){
                earth.Ring(*region,q,.52);return true;
            }
        }
        // Blade lip at 1.38 m. Allow a small reach margin in seated VR,
        // and stop at the first bank even if the controller is inside it.
        const bool unloading=Volume()>0.;
        const auto carried=unloading?Contents():Matter::SoilHistory{};
        for(int i=0;i<=40;++i){
            const auto point=grip+forward*(.05*i);
            const auto p=region->Local(point);
            if(!region->Owns(p))break;
            const auto floor=region->Position(p,region->soil.Height(p)+region->patch.WaterDepth(region->patch.Key(p)));
            const auto gap=EarthGeo::Dot(point-floor,region->up);
            if(gap>.17)continue;
            if(Stroke(region->patch,region->patch.Key(p))){
                const auto h=unloading?carried:Contents();
                const auto drift=forward-region->up*EarthGeo::Dot(forward,region->up);
                earth.Mist(floor,region->up*.57-drift*.23,h,.32,.14);
                if(h.waterFraction>.01)earth.Ring(*region,p,.31);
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
