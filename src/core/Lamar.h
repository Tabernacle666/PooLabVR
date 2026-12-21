#pragma once
#include "WorldCoordinates.h"
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace OASIS::Lamar {
// Immutable from the start of atlas construction until the end of the session.
inline unsigned population=0;
inline constexpr double latitude=44.910, longitude=-110.220;
inline constexpr unsigned lanes=512, block=8;
inline constexpr double speed=12., spacing=6.4, breadth=3.1, width=lanes*breadth;
inline constexpr double start=-118., stride=5.72, stance=.205;
// The native 50 m terrain lattice places the visible crest 28 m forward
// of the analytic summit. Keep the observer on the valley side of this crest.
inline constexpr double knollZ=-88.,hillZ=-60.;
inline double PrairieHeight(double x,double z,double random){
    const double tall=1.05+.48*random;
    const double t=std::clamp(std::max(std::abs(x)/136.,(z-hillZ-17.)/46.),0.,1.);
    return std::lerp(.16+.1*random,tall,t*t*(3.-2.*t));
}
inline constexpr double tau=6.283185307179586;
inline double Rate(double distance,double focal){
    return std::clamp(speed*focal/(1.1*std::max(.1,distance)),24.,72.);
}
inline double Front(double seconds){return start+speed*seconds;}
inline double Shift(unsigned strip){
    return 27.*std::sin(.39*strip)+15.*std::sin(1.13*strip)+5.*std::cos(.2*strip);
}
inline unsigned Hash(unsigned k){
    k^=k>>16;k*=0x7feb352du;k^=k>>15;k*=0x846ca68bu;return k^(k>>16);
}
inline double Unit(unsigned k){return (Hash(k)&65535u)/65536.;}
struct Animal {double x,z,scale,phase;};
inline Animal Member(unsigned pattern,unsigned i){
    const unsigned seed=pattern*4951u+i*71u;
    return {-double(i/block)*spacing+(Unit(seed+1)-.5)*1.72,
            (i%block+.5)*breadth+(Unit(seed+2)-.5)*1.34,.89+.20*Unit(seed+3),Unit(seed+4)};
}
inline double Frac(double x){return x-std::floor(x);}
inline double Lead(unsigned leg){return (leg<2?.52:0.)+(leg%2?.14:0.);}
inline double FootX(unsigned leg,double scale,double u){
    const double swing=(u-stance)/(1.-stance);
    const double travel=u<stance?stance*.5-u:stance*(-.5+swing*swing*(3.-2.*swing));
    return (leg<2?.85:-.89)*scale+travel*stride;
}
inline double FootZ(unsigned leg,double scale){return (leg%2?1.:-1.)*(leg<2?.354:.31)*scale;}
inline double Lift(double u){
    if(u<=stance)return 0.;
    const double s=std::sin(.5*tau*(u-stance)/(1.-stance));
    return .39*s*s;
}
inline double Bounce(double phase){return .069*std::cos(tau*(phase-.92));}
struct Clock {
    double seconds{},last=-1.;
    bool paused{};
    void Advance(double now,bool live,bool toggle){
        if(toggle&&live)paused=!paused;
        if(live&&!paused&&!toggle&&last>=0.&&now>=last)seconds+=std::min(.1,now-last);
        last=live?now:-1.;
    }
};
// Distant herds use contiguous strips. The incomplete group has no phantom members.
template<class Visit> inline void VisitStrip(unsigned count,double lead,unsigned s,unsigned row,Visit visit){
    const unsigned id=row*lanes+s*block;
    const unsigned n=std::min(block,(count-id)/lanes)*block;
    const unsigned extra=n<block*block?std::min(block,(count-id)%lanes):0u;
    const auto key=Hash(id+33u);
    visit(id,lead-row*spacing,s*block*breadth,key%4u,Unit(key+177u),n+extra);
}
template<class Visit> inline void LocalBlocks(unsigned count,double seconds,double x,double z,Visit visit){
    if(z< -96.||z>width+96.)return;
    const int strip=int(std::floor(z/(block*breadth)));
    for(int s=std::max(0,strip-4);s<std::min(int(lanes/block),strip+5);++s){
        const double lead=Front(seconds)+Shift(unsigned(s));
        if(x>lead+96.||x<lead-(double(count)/lanes+block)*spacing-96.)continue;
        const int first=std::max(0,int(std::floor((lead-x-96.)/(block*spacing))));
        for(unsigned row=unsigned(first)*block;row*lanes+s*block<count&&lead-row*spacing>=x-96.;row+=block)
            VisitStrip(count,lead,unsigned(s),row,visit);
    }
}
template<class Visit> inline void Blocks(unsigned count,double seconds,Visit visit){
    const double front=Front(seconds);
    for(unsigned s=0;s<lanes/block;++s){
        const double lead=front+Shift(s);
        for(unsigned row=0;row*lanes+s*block<count;row+=block){
            VisitStrip(count,lead,s,row,visit);
        }
    }
}
inline double Dry(double x,double z){
    return std::clamp(.48+.38*std::sin(.037*x+.021*z)+.28*std::cos(.067*z-.019*x),0.,1.);
}
inline double Knoll(double x,double z){
    const double r=x*x/(110.*110.)+(z-knollZ)*(z-knollZ)/(74.*74.);
    const double t=std::max(0.,1.-r);
    return 24.*t*t;
}
}
