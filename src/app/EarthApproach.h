#pragma once
#include "../core/PlanetSurface.h"

namespace OASIS {
// Current world-space head basis (+Z forward) and the last valid stereo
// envelope in tangent space. The viewer is still supplied in double precision.
struct EarthApproach {
    WorldPoint forward{},right{},up{};
    double left{},rightEdge{},bottom{},top{};
    bool Valid()const{return left<rightEdge&&bottom<top&&forward.Length()>.5;}
    // One probe per frame. A level gaze usually misses the sphere, so probe
    // the lower field as well as the centre and both lateral approaches.
    enum Probe : size_t { Centre,Track,Lower,Left,Right,Count };
    WorldPoint Ray(size_t slot)const{
        const double x=slot==Left?left*.75:slot==Right?rightEdge*.75:0.;
        const double y=slot==Centre?0.:slot==Lower?bottom*.92:bottom*.55;
        return forward+right*std::clamp(x,left,rightEdge)+up*std::clamp(y,bottom,top);
    }
    // Speculative only. Bracket a terrain crossing along the ray, then
    // refine against the same native triangles used for tyre contact.
    // The 5 km threshold is vertical clearance, never a ray length.
    static std::optional<WorldPoint> Ground(const PlanetSurface& s,WorldPoint eye,WorldPoint ray,double clearance){
        const double n=ray.Length();
        if(!(n>0.)||clearance<=0.)return {};
        const auto d=ray*(1./n);
        const double down=-EarthGeo::Dot(s.body.Up(eye),d);
        const double horizon=std::sqrt(clearance*(2.*Planet::Radius+clearance));
        // Stop at the local tangent distance. Include rising terrain ahead
        // even for a horizontal line of sight.
        double lo=0.,hi=0.;
        double step=std::min(PlanetSurface::Step,clearance/std::max(.1,down));
        while(hi<horizon){
            hi=std::min(horizon,lo+step);
            const auto p=eye+d*hi;
            const auto approx=s.Warp(s.body.Surface(p));
            if(s.body.Altitude(p)<=s.body.Altitude(approx)+PlanetSurface::Step||hi==horizon){
                const auto floor=s.RadialContact(p);
                if(!floor)return {};
                if(s.body.Altitude(p)<=s.body.Altitude(*floor)){
                    auto hit=*floor;
                    while(hi-lo>.25){
                        const auto mid=(lo+hi)*.5;
                        const auto q=eye+d*mid;
                        const auto ground=s.RadialContact(q);
                        if(!ground)return {};
                        if(s.body.Altitude(q)>s.body.Altitude(*ground))lo=mid;
                        else {hi=mid;hit=*ground;}
                    }
                    return hit;
                }
            }
            lo=hi;
            step=std::min(step*1.6,PlanetSurface::Page);
        }
        return {};
    }
};
}
