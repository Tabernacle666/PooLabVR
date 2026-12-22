#pragma once
#include "WorldCoordinates.h"
#include "PrairieWear.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace OASIS::Lamar {
// Immutable from the start of atlas construction until the end of the session.
inline unsigned population=0;
inline bool startHere=false;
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
inline double Rate(double distance,double focal,double error=1.1){
    return std::max(24.,speed*focal/(error*std::max(.1,distance)));
}
inline double Front(double seconds){return start+speed*seconds;}
inline double Shift(unsigned strip){
    return PrairieLead(float(strip));
}
inline unsigned Hash(unsigned k){
    k^=k>>16;k*=0x7feb352du;k^=k>>15;k*=0x846ca68bu;return k^(k>>16);
}
inline double Unit(unsigned k){return (Hash(k)&65535u)/65536.;}
struct Animal {double x,z,scale,phase;};
inline constexpr unsigned patterns=4;
inline Animal Member(unsigned pattern,unsigned i){
    // Offline-style packing of the shared formations. Resolve the borders
    // against every possible neighbour, including the maximum surge between
    // adjacent blocks. No pair search at simulation or rendering time.
    static const auto packs=[]{
        std::array<std::array<Animal,block*block>,patterns> all{};
        for(unsigned p=0;p<patterns;++p)for(unsigned k=0;k<block*block;++k){
            const unsigned seed=p*4951u+k*71u;
            all[p][k]={PrairieStagger(float(k%block))-double(k/block)*spacing,
                (k%block+.5)*breadth,.89+.20*Unit(seed+3),Unit(seed+4)};
        }
        for(unsigned p=0;p<patterns;++p)for(unsigned j=0;j<block*block;++j){
            const unsigned k=(j*37+p*11)%(block*block),seed=Hash(p*1439u+k);
            auto& m=all[p][k];
            const auto clear=[&](double x,double z){
                if(z<1.1||z>block*breadth-1.1)return false;
                for(unsigned q=0;q<patterns;++q)for(const auto& other:all[q]){
                    const double dz=std::abs(other.z-z)/2.2;
                    if(dz>=1.)continue;
                    const double gap=4.55*std::sqrt(1.-dz*dz);
                    const double dx=std::abs(x-other.x);
                    if(q==p && &m!=&other && dx<gap)return false;
                    if(std::abs(dx-block*spacing)<gap+.8)return false;
                }
                return true;
            };
            for(unsigned n=0;n<32;++n){
                const double x=m.x+(Unit(seed+2*n)-.5)*9.;
                const double z=m.z+(Unit(seed+2*n+1)-.5)*5.4;
                if(clear(x,z)){m.x=x;m.z=z;break;}
            }
        }
        return all;
    }();
    return packs[pattern][i];
}
// A common curved migration path with an individual lateral meander.
// Use the same position at the instant of a hoof strike, even on replay.
inline double Across(double x,double z,double phase){
    return z+PrairieWave(float(x))+.26*std::sin(.23*x+phase*tau);
}
inline double Slope(double x,double phase){
    return PrairieSlope(float(x))+.0598*std::cos(.23*x+phase*tau);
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
    visit(id,lead-row*spacing+PrairieSurge(float(s),float(row)),s*block*breadth,key%patterns,Unit(key+177u),n+extra);
}
template<class Visit> inline void LocalBlocks(unsigned count,double seconds,double x,double z,Visit visit){
    if(z< -110.||z>width+110.)return;
    const int strip=int(std::floor((z-PrairieWave(float(x)))/(block*breadth)));
    for(int s=std::max(0,strip-5);s<std::min(int(lanes/block),strip+6);++s){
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
    return PrairieDry(float(x),float(z));
}
inline double Knoll(double x,double z){
    const double r=x*x/(110.*110.)+(z-knollZ)*(z-knollZ)/(74.*74.);
    const double t=std::max(0.,1.-r);
    return 24.*t*t;
}
}
