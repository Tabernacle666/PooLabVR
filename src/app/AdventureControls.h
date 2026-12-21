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
    bool transmitting{},awaitNeutral{};
    // Grip owns the trigger through key-up, even if the hand loses tracking.
    double Pedal(double trigger,double forward=0.){
        const bool radio=held[1]==Handset;
        transmitting=radio&&trigger>(transmitting?.13:.31);
        awaitNeutral=radio||(awaitNeutral&&trigger>.08);
        if(radio&&held[0]==Wheel)return std::clamp((forward-.24)/.76,0.,1.);
        return awaitNeutral?0.:trigger;
    }
    void Suspend(){
        const bool guard=awaitNeutral;
        *this={};
        awaitNeutral=guard;
    }
};
}
