#pragma once
#include <algorithm>
#include <cmath>

namespace OASIS::VehicleLab {
struct BigRedTuning {
    float idleRpm{920.f};
    float inertia{0.065f};
    float lowTorque{100.f};
    float clutchNm{29.f};
    float shiftDip{70.f};
    float misfireLow{100.f};
    float misfireHigh{100.f};
    float headlampPower{360.f};
    float headlampLensGain{400.f};
    float tailGain{100.f};
    float brakeGain{100.f};
    float volumeX1{920.f};
    float volumeY1{300.f};
    float volumeX2{3500.f};
    float volumeY2{200.f};
    float volumeX3{7800.f};
    float volumeY3{150.f};
    float wheelieCgHeight{.90f}; // bike only: loaded centre of mass above the rear contact
    // Three ordered control points, monotone cubic Hermite interpolation.
    // Endpoint tangents extend outside the control interval, bounded only
    // by the non-negative mixer gain range (0..500%).
    float Volume(float rpm) const noexcept {
        const float x0=volumeX1,x1=volumeX2,x2=volumeX3;
        const float y0=volumeY1*.01f,y1=volumeY2*.01f,y2=volumeY3*.01f;
        const float h0=std::max(1.f,x1-x0),h1=std::max(1.f,x2-x1);
        const float d0=(y1-y0)/h0,d1=(y2-y1)/h1;
        const float w0=2.f*h1+h0,w1=h1+2.f*h0;
        const float m1=d0*d1>0.f?(w0+w1)/(w0/d0+w1/d1):0.f;
        const auto endpoint=[](float h,float other,float d,float next){
            float m=((2.f*h+other)*d-h*next)/(h+other);
            if(m*d<=0.f)return 0.f;
            if(d*next<=0.f&&std::abs(m)>3.f*std::abs(d))m=3.f*d;
            return m;
        };
        const float m0=endpoint(h0,h1,d0,d1),m2=endpoint(h1,h0,d1,d0);
        const auto cubic=[](float y,float z,float a,float b,float h,float t){
            const float t2=t*t,t3=t2*t;
            return (2.f*t3-3.f*t2+1.f)*y+(t3-2.f*t2+t)*h*a+
                (-2.f*t3+3.f*t2)*z+(t3-t2)*h*b;
        };
        const float gain=rpm<=x0?y0+(rpm-x0)*m0:
            rpm>=x2?y2+(rpm-x2)*m2:
            rpm<=x1?cubic(y0,y1,m0,m1,h0,(rpm-x0)/h0):
                cubic(y1,y2,m1,m2,h1,(rpm-x1)/h1);
        return std::clamp(gain,0.f,5.f);
    }
};
inline constexpr BigRedTuning FactoryBigRed{};
inline constexpr BigRedTuning FactoryBike=[](){BigRedTuning t{};t.idleRpm=1200.f;t.inertia=.082f;t.clutchNm=46.f;t.volumeX1=1200.f;return t;}();
struct BigRedTelemetry {float rpm{};int gear{};bool running{};float speed{},pitch{},clutch{},brake{};bool light{},seated{},missed{};};
}
