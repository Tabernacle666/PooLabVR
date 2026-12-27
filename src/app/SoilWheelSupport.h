#pragma once
#include "SoilSurface.h"

namespace OASIS::Matter {
struct SoilWheelSupport {
    double heightM{}, longitudinalSlope{}, lateralSlope{}, contactForeM{};
};
struct CircleSupport {
    double heightM{}, foreM{}, slope{};
};
// A circular tire section must clear the actual terrain, not just the
// height under its hub. The maximum on a linear segment is analytic.
template<class Height>
inline CircleSupport CircleEnvelope(Height&& height,double radius,const std::vector<double>& cuts) {
    double best=height(0.),fore=0.,slope=0.;
    unsigned ties=1;
    double a=cuts.front(),ha=height(a);
    for(size_t j=1;j<cuts.size();++j){
        const double b=cuts[j],hb=height(b);
        if(b<=a)continue;
        const double s=(hb-ha)/(b-a);
        const double t=std::clamp(radius*s/std::hypot(1.,s),a,b);
        const double arc=std::sqrt(std::max(0.,radius*radius-t*t));
        const double h=ha+s*(t-a)+arc-radius;
        const double derivative=arc>0.?t/arc:s;
        if(h>best+1.e-12){best=h;fore=t;slope=derivative;ties=1;}
        else if(std::abs(h-best)<=1.e-12){++ties;fore+=(t-fore)/ties;slope+=(derivative-slope)/ties;}
        a=b;ha=hb;
    }
    return {best,fore,slope};
}
// Exact breakpoints of the same piecewise-linear triangular surface that
// is rendered. Along a line, the possible breaks are lattice x, y, x-y.
inline std::vector<double> WheelProfileCuts(Tangent2 center,Tangent2 direction,double radius,double cell){
    std::vector<double> cuts{-radius,radius};
    const auto add=[&](double p,double d){
        if(std::abs(d)<1.e-12)return;
        const double a=(p-radius*std::abs(d))/cell,b=(p+radius*std::abs(d))/cell;
        for(auto k=std::int64_t(std::ceil(a));k<=std::int64_t(std::floor(b));++k){
            const double t=(double(k)*cell-p)/d;
            if(t>-radius&&t<radius)cuts.push_back(t);
        }
    };
    add(center.x,direction.x);add(center.y,direction.y);
    add(center.x-center.y,direction.x-direction.y);
    std::sort(cuts.begin(),cuts.end());
    cuts.erase(std::unique(cuts.begin(),cuts.end(),[](double a,double b){return std::abs(a-b)<1.e-10;}),cuts.end());
    return cuts;
}
inline SoilWheelSupport WheelSupport(const SoilSurface& surface,Tangent2 center,
        double heading,double radius,double width,double cell) {
    const Tangent2 forward{std::cos(heading),std::sin(heading)};
    // The three profiles query the same triangle vertices repeatedly.
    // Cache exactly this wheel's bounding grid for the read-only pass.
    // Never retain samples across a contact, edit or physics tick.
    const double sideEps=std::min(cell*.25,width*.25);
    const auto bounds=[&](double p,double a,double b){
        const double extent=radius*std::abs(a)+sideEps*std::abs(b);
        const auto lo=std::int64_t(std::floor((p-extent)/cell));
        const auto hi=std::int64_t(std::floor((p+extent)/cell))+1;
        return std::pair{lo,hi};
    };
    const auto [x0,x1]=bounds(center.x,forward.x,forward.y);
    const auto [y0,y1]=bounds(center.y,forward.y,forward.x);
    const auto stride=x1-x0+1;
    struct Sample {double height{};bool ready{};};
    std::vector<Sample> grid(stride*(y1-y0+1));
    const auto vertex=[&](SoilCellKey k){
        if(k.x<x0||k.x>x1||k.y<y0||k.y>y1)return surface.GridHeight(k);
        auto& value=grid[(k.y-y0)*stride+k.x-x0];
        if(!value.ready)value={surface.GridHeight(k),true};
        return value.height;
    };
    const auto envelope=[&](double side){
        const Tangent2 p{center.x-forward.y*side,center.y+forward.x*side};
        const auto cuts=WheelProfileCuts(p,forward,radius,cell);
        return CircleEnvelope([&](double t){return surface.SampleHeight({p.x+forward.x*t,p.y+forward.y*t},vertex);},radius,cuts);
    };
    const auto h=envelope(0.);
    // The longitudinal derivative is the tire normal at the supporting
    // point, including a sharp rut lip. The transverse derivative uses
    // the same envelope on either side of the tyre centreline.
    return {h.heightM,h.slope,(envelope(sideEps).heightM-envelope(-sideEps).heightM)/(2.*sideEps),h.foreM};
}
} // namespace OASIS::Matter
