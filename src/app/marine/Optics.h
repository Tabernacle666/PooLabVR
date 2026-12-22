#pragma once
#include "Anatomy.h"
#include "../../core/MarineLight.inc"

namespace OASIS::Pelagic {
// Tight vertical support for very long skins. A vertex belongs to the
// boxes of both influencing bones. A weighted blend cannot exceed the
// largest transformed support. Only the boxes move on the CPU.
struct SkinBasis {
    V x=X,y=Y,z=Z,offset{};
    V direction(V p)const{return x*p.x+y*p.y+z*p.z;}
    V point(V p)const{return direction(p)+offset;}
};
inline V rotateSkin(V q,V angles){
    auto cs=[](double a,double& x,double& y){
        double old=x;x=x*std::cos(a)-y*std::sin(a);
        y=old*std::sin(a)+y*std::cos(a);
    };
    cs(angles.z,q.x,q.y);cs(angles.x,q.y,q.z);cs(angles.y,q.z,q.x);return q;
}
struct PoseEnvelope {
    struct Box {V lo{1.e6,1.e6,1.e6},hi{-1.e6,-1.e6,-1.e6};};
    std::vector<Box> boxes;
    std::vector<SkinBasis> pose;
    void build(const Form& f){
        boxes.resize(f.skeleton.size());pose.resize(boxes.size());
        for(const auto& [_,s]:f.surfaces)for(const auto& v:s.v){
            auto add=[&](int index){
                auto& b=boxes[index];V p=v.p;
                b.lo={std::min(b.lo.x,p.x),std::min(b.lo.y,p.y),std::min(b.lo.z,p.z)};
                b.hi={std::max(b.hi.x,p.x),std::max(b.hi.y,p.y),std::max(b.hi.z,p.z)};
            };
            if(v.w.t<1.)add(v.w.a);
            if(v.w.t>0.)add(v.w.b);
        }
    }
    void joint(size_t i,const Joint& j,V angle){
        const auto& parent=pose[j.parent];auto& b=pose[i];
        b.x=parent.direction(rotateSkin(X,angle));
        b.y=parent.direction(rotateSkin(Y,angle));
        b.z=parent.direction(rotateSkin(Z,angle));
        b.offset=parent.point(j.pivot)-b.direction(j.pivot);
    }
    double top(V spin)const{
        V up{rotateSkin(X,spin).y,rotateSkin(Y,spin).y,rotateSkin(Z,spin).y};
        double limit=0.;
        for(size_t i=0;i<boxes.size();++i){
            const auto& b=boxes[i];if(b.lo.x>b.hi.x)continue;
            const auto& m=pose[i];
            const V high{dot(up,m.x)>0.?b.hi.x:b.lo.x,dot(up,m.y)>0.?b.hi.y:b.lo.y,
                         dot(up,m.z)>0.?b.hi.z:b.lo.z};
            limit=std::max(limit,dot(up,m.point(high)));
        }
        return limit+.08;
    }
};
// The medium is opaque beyond the zero of the same transmission curves
// supplied to the composite. Conservative sphere, either eye, wave crests,
// hand reach and motion between simulation and late locate. No mesh choices.
inline constexpr double DryOpaque=9.5, WetOpaque=34., TorchReach=18., BlackDepth=OASIS_BLACK_DEPTH;
inline bool transmitted(double eyeHeight,double elevation,double distance,double bound,double vertical){
    constexpr double guard=.65;
    const double top=elevation+vertical;
    if(eyeHeight<-BlackDepth-guard)
        return distance-bound<TorchReach+2.;
    const double closest=std::max(0.,distance-bound-guard);
    if(top>=-.2)return true;
    if(eyeHeight<-.2-guard)return closest<WetOpaque;
    // Rays above the interface can spend most of their path in air.
    // Even at the lowest wave, at least this fraction stays in water.
    const double depth=-top-.2;
    const double air=std::max(0.,eyeHeight+guard+.2);
    return closest*depth/(air+depth)<(eyeHeight>guard+.2?DryOpaque:WetOpaque);
}
}
