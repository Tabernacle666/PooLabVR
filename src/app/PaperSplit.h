#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace OASIS::Paper {
struct Point {float x{},y{};};
using Triangle=std::array<Point,3>;
using Surface=std::vector<Triangle>;
inline Point operator+(Point a,Point b){return {a.x+b.x,a.y+b.y};}
inline Point operator-(Point a,Point b){return {a.x-b.x,a.y-b.y};}
inline Point operator*(Point a,float s){return {a.x*s,a.y*s};}
inline float Dot(Point a,Point b){return a.x*b.x+a.y*b.y;}
inline float Cross(Point a,Point b){return a.x*b.y-a.y*b.x;}
inline float Area(const Triangle& t){return .5f*std::abs(Cross(t[1]-t[0],t[2]-t[0]));}
inline float Area(const Surface& s){float a=0;for(const auto& t:s)a+=Area(t);return a;}
inline bool Contains(const Surface& s,Point p){
    for(const auto& t:s){
        const float a=Cross(t[1]-t[0],p-t[0]),b=Cross(t[2]-t[1],p-t[1]),c=Cross(t[0]-t[2],p-t[2]);
        if((a>=-1.e-9f&&b>=-1.e-9f&&c>=-1.e-9f)||(a<=1.e-9f&&b<=1.e-9f&&c<=1.e-9f))return true;
    }
    return false;
}
inline void Add(Surface& s,Triangle t){
    if(Area(t)>1.e-11f){
        if(Cross(t[1]-t[0],t[2]-t[0])<0)std::swap(t[1],t[2]);
        s.push_back(t);
    }
}
struct Rupture {std::array<Surface,2> side;};
inline Rupture Divide(const Surface& source,Point grip0,Point grip1,uint32_t seed){
    Rupture result;
    const Point delta=grip1-grip0;
    const float separation=std::hypot(delta.x,delta.y);
    if(separation<.006f)return result; // two distinct gripping points
    const Point axis=delta*(1.f/separation),tangent{-axis.y,axis.x};
    const Point centre=(grip0+grip1)*.5f;
    const float phase=float(seed%8191u)*.731f;
    const float amplitude=std::min(.0018f,separation*.10f);
    auto field=[&](Point p){
        const auto q=p-centre;
        const float u=Dot(q,tangent);
        return Dot(q,axis)+amplitude*(.7f*std::sin(420.f*u+phase)+.3f*std::sin(997.f*u-phase));
    };
    for(const auto& tri:source){
        const std::array<float,3> d{field(tri[0]),field(tri[1]),field(tri[2])};
        for(unsigned side=0;side<2;++side){
            std::array<Point,6> polygon{};unsigned n=0;
            for(unsigned i=0;i<3;++i){
                const unsigned j=(i+1)%3;
                const bool a=side?d[i]>=0.f:d[i]<=0.f,b=side?d[j]>=0.f:d[j]<=0.f;
                if(a)polygon[n++]=tri[i];
                if(a!=b){
                    // The same intersection is used on both sides, in
                    // original printed coordinates. No paper is manufactured.
                    const float f=d[i]/(d[i]-d[j]);
                    polygon[n++]=tri[i]+(tri[j]-tri[i])*f;
                }
            }
            for(unsigned k=1;k+1<n;++k)Add(result.side[side],{polygon[0],polygon[k],polygon[k+1]});
        }
    }
    return result;
}
}
