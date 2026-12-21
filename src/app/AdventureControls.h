#pragma once
#include "AdventureDrive.h"
#include "VehicleManualControls.h"

namespace OASIS::VehicleLab {
struct AdventureCab : ManualVrGrip {
    static constexpr Hand wheel{-.392,1.213,.085,1,true};
    static constexpr double verticalY=.892,verticalZ=.455,brakeExtension=.24;
    static Hand Contact(Target t,int lane,int row,int range,bool locked,bool park){
        if(t==Main)return {-.107+lane*.044,1.223,.07+.076*row,1,true};
        if(t==Transfer)return {.078+(locked?-.031:.031),1.152,.018-.051*range,1,true};
        return {.139,park?1.123:1.028,park?-.092:.003,1,true};
    }
};
using AdventureControls=ManualVrControls<AdventureDrive,AdventureCab>;
}
