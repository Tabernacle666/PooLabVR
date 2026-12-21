#pragma once
#include "VehicleManualControls.h"
#include "G27Controls.h"
#include <numbers>

namespace OASIS::VehicleLab {
struct GtCab : ManualVrGrip {
    static constexpr Hand wheel{-.385,.634,.061,1,true};
    static constexpr Hand radio{-.117,.638,.222,1,true};
    static constexpr double verticalY=.955,verticalZ=.296,brakeExtension=.24;
    static constexpr int topGear=6;
    static constexpr bool noTransfer=true;
    static bool AtRim(Hand h){
        const double dy=h.y-wheel.y,dz=h.z-wheel.z;
        return std::abs(verticalY*dz-verticalZ*dy)<.06&&
            std::abs(std::hypot(h.x-wheel.x,verticalY*dy+verticalZ*dz)-.168)<.048;
    }
    static Hand Contact(Target t,int lane,int row,int,bool,bool park){
        if(t==Main)return {-.058+lane*.044,.538,.012+.076*row,1,true};
        if(t==Brake)return {.068,park?.551:.456,park?-.233:-.138,1,true};
        return radio;
    }
};
struct GtLinkage {
    static constexpr double pi=std::numbers::pi;
    int gear=1,range=1;
    bool locked{},park{};
    double speed{},shaftRpm{};
    G27::Controls clutch;
    static double Follow(double a,double b,double t){return a+(b-a)*(-std::expm1(-t));}
    void Select(int g){
        if(g< -1||g>GtCab::topGear||(g<0&&speed>=.15)||(g>0&&speed<=-.15))return;
        if(g>0&&shaftRpm*ratios[g]>8800.)return;
        if(gear!=g)clutch.coupling=0.;
        gear=g;
    }
    const double* ratios{};
    G27::Controls* Pedals(double gas){
        clutch.manual=true;clutch.gear=gear;
        double engaged=gear&&!park?std::clamp(gas*4.+shaftRpm*ratios[std::max(gear,0)]/1050.,0.,1.):0.;
        clutch.input.clutch=.80-.65*engaged;
        return &clutch;
    }
};
struct GtGesture : ManualVrControls<GtLinkage,GtCab> {
    GtLinkage box;
    bool powered{};
    double dial{},twist{};
    void Release(){static_cast<ManualVrControls<GtLinkage,GtCab>&>(*this)={};twist=0.;}
    // Wrist rotation about the dashboard normal since the previous raw sample.
    // Re-gripping in the same direction cannot toggle the power twice.
    void Sample(Hand left,Hand right,double wristDelta,double stick,double dt){
        const bool turning=held[1]==Radio;
        Update(box,left,right,stick,dt);
        if(!turning||held[1]!=Radio)twist=0.;
        else if(std::abs(wristDelta)<.85){
            twist=std::clamp(twist-wristDelta,-.4,.4);
            if(twist>.225)powered=true;
            if(twist<-.225)powered=false;
        }
        dial=GtLinkage::Follow(dial,powered?-.56:0.,dt*28.);
    }
    void Motion(double dt){
        const double target=box.gear?.044*Lane(box.gear):0.;
        const bool cross=std::abs(target-sx)>.009;
        sz=GtLinkage::Follow(sz,cross?0.:.076*Row(box.gear),dt*33.);
        if(!cross||std::abs(sz)<.016)sx=GtLinkage::Follow(sx,target,dt*35.);
        lift=GtLinkage::Follow(lift,box.park?1.:0.,dt*24.);
    }
};
}
