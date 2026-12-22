#pragma once
#include "CanadaRoute.h"
#include "PlanetReception.h"

namespace OASIS::MontrealExit {
using P=WorldPoint;
constexpr double block=ReceptionGrid::Spacing,half=ReceptionGrid::RoadHalf;
inline P Origin(const Planet& body){return {ReceptionGrid::Anchor(body.center.x),0.,ReceptionGrid::Anchor(body.center.z)};}
inline bool District(P r,double extra=0.){
    return UrbanReception()&&EarthFreeRoam()&&r.y>0.&&std::abs(r.x)<1200.+extra&&std::abs(r.z)<1200.+extra;
}
// The boulevard ends at the last intersection. No dangling service spans
// or continuations of the test grid across the through lanes.
inline bool Outside(double x,double z){return z< -half||(z<block*.5&&x>block+half);}
struct Ramp {
    // Parallel sections z-x are monotone along this westbound exit. Use
    // the same two edges for polygon clipping and point queries.
    struct Section {double station,lo,hi;};
    std::array<Section,41> sections;
    P start,control;
    P Point(double t)const{
        const double a=1.-t;
        return start*(a*a*a)+control*(3.*t*a*a)+P{0,0,-100.}*(3.*t*t*a);
    }
    explicit Ramp(const Planet& body){
        auto axis=[&](double x){
            auto f=[&](double z){
                auto r=Origin(body)+P{x,0,z}-body.center;
                r.y=std::sqrt(Planet::Radius*Planet::Radius-r.x*r.x-r.z*r.z);
                return Canada::At(r).lateral;
            };
            double a=-600.,b=600.;
            const bool sign=f(a)<0.;
            for(int j=0;j<40;++j){
                const double m=(a+b)*.5;
                if((f(m)<0.)==sign)a=m;else b=m;
            }
            return P{x,0,(a+b)*.5};
        };
        start=axis(330.);
        control=start+(axis(329.)-start)*130.;
        for(size_t i=0;i<sections.size();++i){
            const double t=double(i)/(sections.size()-1);
            auto p=Point(t),v=Point(t+.00001)-Point(t-.00001);
            const double width=std::lerp(2.25,half,t*t*(3.-2.*t));
            const double d=width*std::hypot(v.x,v.z)/(v.z-v.x);
            sections[i]={p.z-p.x,p.x-d,p.x+d};
        }
    }
    static Section Interpolate(Section a,Section b,double station){
        const double t=(station-a.station)/(b.station-a.station);
        return {station,std::lerp(a.lo,b.lo,t),std::lerp(a.hi,b.hi,t)};
    }
    bool Contains(P p,double margin=0.)const{
        const double s=p.z-p.x;
        if(s<sections.front().station-margin*2||s>margin*2)return false;
        auto it=std::lower_bound(sections.begin()+1,sections.end()-1,s,[](auto a,double b){return a.station<b;});
        const auto q=Interpolate(it[-1],*it,s);
        return p.x>=q.lo-margin*2&&p.x<=q.hi+margin*2;
    }
};
inline const Ramp& Exit(const Planet& body){
    struct Cache {P center;Ramp ramp;};
    thread_local Cache c{body.center,Ramp(body)};
    if(c.center.x!=body.center.x||c.center.z!=body.center.z)c={body.center,Ramp(body)};
    return c.ramp;
}
}
