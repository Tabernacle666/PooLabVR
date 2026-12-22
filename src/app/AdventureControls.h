#pragma once
#include "AdventureDrive.h"
#include "CbTarget.h"
#include "VehicleManualControls.h"

namespace OASIS::VehicleLab {
struct AdventureCab : ManualVrGrip {
    static constexpr Hand wheel{-.392,1.213,.085,1,true};
    static constexpr double verticalY=.892,verticalZ=.455,brakeExtension=.24;
    static constexpr Hand dock{.211,1.166,.198,1,true};
    static bool NearHandset(Hand h){
        return h.y>1.075&&h.z>.072&&std::hypot(h.x-dock.x,h.y-dock.y,h.z-dock.z)<.193;
    }
    static Hand Contact(Target t,int lane,int row,int range,bool locked,bool park){
        if(t==Handset)return dock;
        if(t==Main)return {-.107+lane*.044,1.223,.07+.076*row,1,true};
        if(t==Transfer)return {.078+(locked?-.031:.031),1.152,.018-.051*range,1,true};
        return {.139,park?1.123:1.028,park?-.092:.003,1,true};
    }
};
struct AdventureControls : ManualVrControls<AdventureDrive,AdventureCab> {
    bool transmitting{};
    double untracked{};
    static bool AtDash(Hand r){
        // Broad return target, including the instrument side of the dash.
        return Distance(r,AdventureCab::dock)<.30||
               (r.z>.025&&r.y>1.00&&r.y<1.46&&std::abs(r.x)<.78);
    }
    void Update(AdventureDrive& d,Hand l,Hand r,double stick,double dt){
        const bool carried=held[1]==Handset;
        // Separate the physical PTT switch from the palm attachment. Retain
        // the same pickup, wrist reference and cable when switching to RX.
        const bool squeezed=r.grip>(transmitting?.105:.26);
        untracked=carried&&!r.tracked?untracked+dt:0.;
        const bool dropout=carried&&!r.tracked&&untracked<.35;
        const bool listen=carried&&r.tracked&&!squeezed&&!AtDash(r);
        if(dropout||listen){
            // Only the grip latch in the shared manual controls sees this.
            r.tracked=true;r.grip=1.;
        }else if(carried&&!squeezed)r.grip=0.;
        ManualVrControls<AdventureDrive,AdventureCab>::Update(d,l,r,stick,dt);
        transmitting=held[1]==Handset&&squeezed&&!dropout;
    }
    void Suspend(){*this={};}
};
}
