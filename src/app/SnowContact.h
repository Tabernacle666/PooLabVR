#pragma once
#include "SoilContact.h"
#include <array>
#include <utility>

namespace OASIS::VehicleLab {
// Observers only. Accumulate all fixed substeps between independent
// renderer and mixer reads. No feedback into soil, suspension or drivetrain.
struct SnowContact {
    Matter::Tangent2 point{},back{};
    double area{},load{},swept{},crushed{},duration{},travel{},width{},radius{};
    void Add(const SnowContact& s){
        duration+=s.duration;
        if(s.swept+s.crushed<=0.)return;
        point=s.point;back=s.back;area=s.area;load=s.load;
        width=s.width;radius=s.radius;
        swept+=s.swept;crushed+=s.crushed;travel+=s.travel;
    }
};
using SnowWheels=std::array<SnowContact,4>;
inline SnowContact RearPowder(const SnowWheels& wheels){
    SnowContact rear=wheels[1];
    rear.point={(wheels[1].point.x+wheels[2].point.x)*.5,
                (wheels[1].point.y+wheels[2].point.y)*.5};
    rear.swept=0.;rear.travel=0.;
    for(const auto& w:wheels){
        rear.swept+=w.swept;
        if(w.travel>rear.travel){
            rear.travel=w.travel;rear.back=w.back;
            rear.radius=w.radius;rear.width=w.width;rear.duration=w.duration;
        }
    }
    return rear;
}
}
