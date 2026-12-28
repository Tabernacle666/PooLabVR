#pragma once
#include "ForestData.h"
#include "../core/WorldCoordinates.h"
#include <algorithm>
#include <limits>

namespace OASIS::Forest::Grass {
inline double Inner(WorldPoint a,WorldPoint b){return a.x*b.x+a.y*b.y+a.z*b.z;}
struct Chart {
    Planet body{};
    WorldPoint x{1,0,0},up{0,1,0},z{0,0,1};
    Chart()=default;
    template<class Stock> Chart(const Stock& stock,int face):body(stock.body),
        x(stock.Global({1,0,0},face)),up(stock.Global({0,1,0},face)),z(stock.Global({0,0,1},face)){}
};
struct Footprint {
    WorldPoint x,z;
    double MaxScale()const{
        const double a=Inner(x,x),b=Inner(z,z);
        return std::sqrt((a+b+std::hypot(a-b,2*Inner(x,z)))*.5);
    }
    // Only the GPU copy changes. Two signed 15-bit components per row
    // leave two spare bits. Keep the float finite and normal even when
    // either component is zero. See ForestRotation.
    void Encode(Instance& i)const{
        i.scale=float(MaxScale());
        const auto component=[&](double v){
            return uint32_t(int32_t(std::round(std::clamp(v/i.scale,-1.,1.)*16383.)))&0x7fffu;
        };
        const auto row=[&](double a,double b){
            const auto bits=component(a)|(component(b)<<15);
            return std::bit_cast<float>(bits|((bits&(1u<<29))?0u:1u<<30));
        };
        i.yaw=row(x.x,z.x);i.pitch=row(x.y,z.y);i.roll=row(x.z,z.z);
    }
};
// Differentiate the recipe grid's inverse orthographic projection, then
// follow the radial planting ray to the plane supporting this stand.
inline Footprint Project(const Chart& chart,WorldPoint root,Orientation pose,float scale){
    const auto radial=root-chart.body.center;
    const double radius=radial.Length();
    const auto n=radius>0?radial*(1./radius):chart.up;
    const double cp=std::cos(double(pose.pitch));
    const WorldPoint normal{-std::sin(double(pose.roll))*cp,std::cos(double(pose.roll))*cp,std::sin(double(pose.pitch))};
    const double face=Inner(n,chart.up),slope=Inner(normal,n);
    const auto tangent=[&](WorldPoint axis){
        if(face<=std::numeric_limits<double>::epsilon()||radius==0)return axis*scale;
        auto d=axis-chart.up*(Inner(axis,n)/face);
        if(slope>std::numeric_limits<float>::epsilon())d=d-n*(Inner(normal,d)/slope);
        return d*(scale*radius/Planet::Radius);
    };
    const auto u=tangent(chart.x),v=tangent(chart.z);
    const double c=std::cos(double(pose.yaw)),s=std::sin(double(pose.yaw));
    return {u*c-v*s,u*s+v*c};
}
}
