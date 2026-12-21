#pragma once
#include "../core/EarthAtlas.h"

namespace OASIS::Objects94 {
inline bool enabled=false;
using V=WorldPoint;
inline double dot(V a,V b){return a.x*b.x+a.y*b.y+a.z*b.z;}
inline V cross(V a,V b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
inline V unit(V a){const double d=a.Length();return d>1.e-9?a*(1./d):V{};}

// A level strip of the real Kénogami strand. Leave the beach, works and
// benchmark launch points intact. Coordinates below are in tangent metres.
struct Site {
    V origin{},x{},y{},z{};
    static V Spawn(){return KenogamiLaunch::Radial(4.,14.);}
    explicit Site(V floor){
        origin=floor;y=unit(Spawn());
        x=unit(cross(y,{0,0,1}));z=cross(x,y);
    }
    V World(V p)const{return origin+x*p.x+y*p.y+z*p.z;}
    V Axis(V p)const{return {dot(p,x),dot(p,y),dot(p,z)};}
    V Local(V p)const{return Axis(p-origin);}
};
struct Box {V c,size;};
inline constexpr Box walls[]{
    {{-2.18,1.4,3},{.38,2.8,.16}},{{-.86,1.4,3},{.28,2.8,.16}},
    {{-1.495,.43,3},{.99,.86,.16}},{{-1.495,2.41,3},{.99,.78,.16}},
    {{0,2.53,3},{1.44,.54,.16}},{{1.56,1.4,3},{1.68,2.8,.16}},
    {{-2.4,1.4,5},{.16,2.8,4.16}},{{2.4,1.4,5},{.16,2.8,4.16}},
    {{0,1.4,7},{4.8,2.8,.16}},{{0,2.85,5},{5.25,.14,4.55}},
};
inline constexpr Box trunk{{-2.25,1.45,.8},{.62,2.9,.62}};
inline constexpr Box drive{{1.94,-.023,.55},{2.2,.09,3.6}};
inline constexpr Box bench{{0,.45,6.53},{4.35,.90,.74}};
inline constexpr Box glass{{-1.495,1.44,3},{.99,1.16,.012}};

inline V Walk(V before,V proposed,const Site& site,double clearance){
    auto p=site.Local(proposed);
    if(std::abs(p.x)>4.||std::abs(p.z)>9.||p.y<0.||p.y>4.7)return proposed;
    const auto was=site.Local(before);
    auto block=[&](Box b){
        if(p.y-1.65>b.c.y+b.size.y*.5||p.y-1.65+clearance<b.c.y-b.size.y*.5)return;
        auto d=p-b.c;
        const double w=b.size.x*.5+.18,t=b.size.z*.5+.18;
        if(std::abs(d.x)>=w||std::abs(d.z)>=t)return;
        if(std::abs(was.x-b.c.x)>=w||(std::abs(was.z-b.c.z)<t&&w-std::abs(d.x)<t-std::abs(d.z)))
            p.x=b.c.x+std::copysign(w,was.x-b.c.x);
        else p.z=b.c.z+std::copysign(t,was.z-b.c.z);
    };
    for(auto b:walls)block(b);
    block(trunk);block(bench);
    return site.World(p);
}
}
