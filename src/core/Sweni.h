#pragma once
#include "WorldCoordinates.h"
#include <vector>
#include <cmath>
#include <algorithm>
#include <numbers>
namespace OASIS::Sweni {
// Public observation point on the lower Sweni. Local distances are in metres,
// east and north in the tangent plane, on the existing Earth reference frame.
inline bool visit=false;
constexpr double latitude=-(24.+28./60.+25./3600.),longitude=31.+58./60.+23./3600.;
constexpr double stage=193.87;
struct P {
    double x{},z{};
    P operator+(P b)const{return {x+b.x,z+b.z};}
    P operator-(P b)const{return {x-b.x,z-b.z};}
    P operator*(double k)const{return {x*k,z*k};}
    double norm()const{return std::hypot(x,z);}
    P unit()const{return *this*(1./std::max(.00001,norm()));}
    P side()const{return {-z,x};}
};
constexpr P tree{-40.,-76.}, lookout{-31.,-83.}, clearing{-18.,-72.};
inline P LionRest(){return tree+P{.51,-2.45};}
inline double smooth(double t){t=std::clamp(t,0.,1.);return t*t*(3.-2.*t);}
inline double mix(double a,double b,double t){return a+(b-a)*t;}
inline double centre(double x){return 3.8*std::sin(.059*x)+.91*std::sin(.16*x);}
// Local morphology is reconstructed. A sinuous, contiguous pool remains
// after drawdown, widening around the muddy eastern backwater.
inline double bank(P p){
    const double u=p.x/52.,v=(p.z-centre(p.x))/(16.+1.65*std::cos(p.x*.17));
    return (1.-std::hypot(u,v))*16.;
}
inline double marsh(P p){return smooth((p.x-9.)/12.);}
inline double depth(P p){return smooth(bank(p)/8.8)*mix(1.48,.25,smooth((p.x+23.)/22.));}
inline double mud(P p){return .18+1.68*smooth((bank(p)+1.)/7.7)*marsh(p);}
inline double elevation(P p,double base){
    const double d=bank(p);
    if(d<=-9.)return base;
    if(d>0.)return stage-depth(p);
    return mix(stage,base,smooth(-d/9.));
}
inline double clearingDistance(P p){
    const auto q=p-clearing;
    // Area-equivalent radius of the former square. Carry local variation
    // around the boundary using the existing Sweni meander and ripple.
    return std::hypot(q.x,q.z-centre(q.x))-
        (52.+1.6*std::sin(.15*q.x+.24*q.z))*2./std::sqrt(std::numbers::pi);
}
inline bool clearingAt(P p){return clearingDistance(p)<0.;}
inline bool edge(P p){
    const double d=std::hypot(p.x*.87,(p.z+35.)*.90);
    return d<205.&&d>54.&&bank(p)<-11.&&!clearingAt(p);
}
inline unsigned hash(unsigned k){
    k^=k>>16;k*=0x7feb352du;k^=k>>15;k*=0x846ca68bu;return k^(k>>16);
}
inline double unit(unsigned k){return double(hash(k)>>8)/16777216.;}
struct Grove {P p;unsigned model;float size;};
// The game, the forest recipe and avoidance queries use the same anchors.
inline const auto& trees(){
    static const auto data=[]{
        std::vector<Grove> v{{tree,5u,1.32f}};
        for(unsigned i=1;i<620;++i){
            const P q{-239.+478.*unit(i*21),-258.+442.*unit(i*21+1)};
            if(!edge(q)||std::hypot(q.x,q.z+35.)>245.)continue;
            if(std::abs(q.x)<40.&&q.z>14.&&q.z<93.)continue;
            const float scale=float(.62+.54*unit(i*21+3));
            const auto model=unit(i*21+2)<.35?4u:unit(i*21+4)<.76?2u:3u;
            bool ok=true;
            for(auto& t:v)if((t.p-q).norm()<8.+3.*scale){ok=false;break;}
            if(ok)v.push_back({q,model,scale});
        }
        return v;
    }();
    return data;
}
// Positive inside the wooded edge. The same contours as edge(), with
// the existing bank transition width on either side of the interface.
inline double dryWeight(P p){
    const double d=std::hypot(p.x*.87,(p.z+35.)*.90);
    const double inside=std::min({205.-d,d-54.,-11.-bank(p),clearingDistance(p)});
    return smooth(.5-inside/10.);
}
inline double grass(P p,double random){
    const double a=smooth(((p-tree).norm()-4.)/8.)*smooth((-bank(p)-2.)/10.);
    const double field=.86+.115*std::sin(.18*p.x+.11*p.z)+.08*std::cos(.28*p.z-.07*p.x)+.11*random;
    return mix(.13,mix(field,.33+.39*random,smooth(.5+clearingDistance(p)/10.)),a);
}
inline bool NearSweni(double lat,double lon){
    return std::abs(lat-latitude)<.004&&std::abs(lon-longitude)<.0045;
}
struct Frame {
    WorldPoint up,east,north;
    WorldPoint at(P p)const{
        const auto r=up*Planet::Radius+east*p.x+north*p.z;
        return r*(Planet::Radius/r.Length());
    }
    WorldPoint direction(P p)const{return east*p.x+north*p.z;}
    static double dot(WorldPoint a,WorldPoint b){return a.x*b.x+a.y*b.y+a.z*b.z;}
    P local(WorldPoint r)const{
        const double k=Planet::Radius/std::max(1.,dot(up,r));
        return {k*dot(east,r),k*dot(north,r)};
    }
    bool contains(WorldPoint r,double radius=0.)const{
        const auto d=r-up*Planet::Radius;return dot(d,d)<(490.+radius)*(490.+radius);
    }
};
}
