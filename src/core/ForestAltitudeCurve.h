#pragma once
#include <algorithm>
#include <array>
#include <cmath>
namespace OASIS {
struct ForestAltitudeCurve {
    static constexpr float MaxRadius=10000.f,MaxAltitude=120.f;
    static constexpr unsigned Fields=6;
    // Written creator brief: 112 through 30 m, 500 at 60 m.
    std::array<float,Fields> values{112.f,30.f,112.f,60.f,500.f,500.f};
    static constexpr bool IsAltitude(unsigned i){return i==1u||i==3u;}
    static float Encode(float r){
        r=std::clamp(r,10.f,MaxRadius);
        return r<=140.f?.4f*(r-10.f)/130.f:.4f+.6f*std::log(r/140.f)/std::log(MaxRadius/140.f);
    }
    static float Decode(float t){
        t=std::clamp(t,0.f,1.f);
        return t<=.4f?10.f+130.f*t/.4f:140.f*std::pow(MaxRadius/140.f,(t-.4f)/.6f);
    }
    void Set(unsigned i,float value){
        if(i>=Fields||!std::isfinite(value))return;
        values[i]=IsAltitude(i)?std::clamp(value,i==1u?1.f:values[1]+1.f,i==1u?values[3]-1.f:119.f):std::clamp(value,10.f,MaxRadius);
    }
    float X(unsigned p)const{return p==0u?0.f:p==3u?MaxAltitude:values[p==1u?1u:3u];}
    float Y(unsigned p)const{return values[p==0u?0u:p==1u?2u:p==2u?4u:5u];}
    float Radius(float altitude)const{
        altitude=std::clamp(altitude,0.f,MaxAltitude);
        for(unsigned i=0;i<3;++i)if(altitude<=X(i+1))return std::lerp(Y(i),Y(i+1),(altitude-X(i))/(X(i+1)-X(i)));
        return Y(3);
    }
};
}
