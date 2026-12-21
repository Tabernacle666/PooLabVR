#pragma once
#include <algorithm>
#include <cmath>

namespace OASIS::VehicleLab {
// Controller positions in the calibrated cab frame BEFORE applying free look.
// The wheel tilts back 30 degrees. A clockwise turn lowers the right hand
// and pulls it closer. Differencing the hands cancels common translation.
struct MunicipalControls {
    struct Hand { double x,y,z,grip; bool valid; };
    double steering{},yaw{},pitch{};
    bool held[2]{},paired{};
    double neutral{},lastAngle{},travel{};
    void Reset(){*this={};}
    static double Stick(double s){
        return std::copysign(std::clamp((std::abs(s)-.19)/.81,0.,1.),s);
    }
    void Update(Hand left,Hand right,double x,double y,double dt){
        const auto latch=[](bool prev,Hand h){return h.valid&&h.grip>(prev?.10:.25);};
        held[0]=latch(held[0],left);held[1]=latch(held[1],right);
        const double dx=right.x-left.x;
        const double dy=(left.y-right.y)*.866025403784+(left.z-right.z)*.5;
        const bool pair=held[0]&&held[1]&&std::hypot(dx,dy)>.065;
        if(pair){
            const double a=std::atan2(dy,dx);
            if(!paired){neutral=steering;travel=0.;}
            else travel+=std::remainder(a-lastAngle,6.283185307179586);
            lastAngle=a;
            // 3 degrees of play, full lock after a 35 degree gesture.
            const double intent=std::max(0.,std::abs(travel)-.052)/.559;
            steering=std::clamp(neutral+std::copysign(intent,travel),-1.,1.);
        }else if(!held[0]&&!held[1])steering=0.;
        // One hand holds the angle while the other rests or regrips.
        paired=pair;
        const double blend=1.-std::exp(-dt*12.);
        yaw+=(Stick(x)*1.92-yaw)*blend;
        pitch+=(-Stick(y)*.94-pitch)*blend;
    }
};
}
