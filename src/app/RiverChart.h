#pragma once
#include "RiverReach.h"
#include "SoilPatch.h"
#include "../core/KenogamiSurvey.h"

namespace OASIS {
// Maps a single, permanent soil chart to stream coordinates. The field never
// follows a hand, a wheel or a camera. It is created only at ground contact.
struct RiverChart {
    using XY=Matter::Tangent2;
    using Point=RiverReach::Point;
    static constexpr double Apron=1.;
    XY center,along;
    double datum;
    RiverReach flow;
    RiverChart(XY origin,XY tangent,double altitude,double width,double slope)
        :center(origin),along(tangent),datum(altitude),flow(width,slope){}
    XY Local(Point p)const{
        return {center.x+p.s*along.x-p.n*along.y,center.y+p.s*along.y+p.n*along.x};
    }
    Point Coordinates(XY v)const{
        const double x=v.x-center.x,y=v.y-center.y;
        return {x*along.x+y*along.y,y*along.x-x*along.y};
    }
    bool Touches(XY v,double pad)const{
        const auto p=Coordinates(v);
        return std::abs(p.s)<=RiverReach::Half+pad&&std::abs(p.n)<=RiverReach::Bank+pad;
    }
    double Ground(XY v,double native)const{
        const auto p=Coordinates(v);
        const double d=std::max(std::abs(p.s)-RiverReach::Half,std::abs(p.n)-RiverReach::Bank);
        if(d>=Apron)return native;
        const double t=std::max(0.,d/Apron);
        return std::lerp(datum+flow.Bed(p),native,t*t*(3.-2.*t));
    }
    double Sample(XY v,bool moisture)const{
        const auto p=Coordinates(v);
        if(!RiverReach::Inside(p))return -1.;
        const auto& c=flow.At(p);
        if(!moisture)return c.water;
        return std::abs(p.n)<=flow.radius+.45?c.moisture:-1.;
    }
    void Tick(double dt,const Matter::SoilPatch& patch,double dryingRate){
        const double dx=patch.CellSize();
        if(flow.Due(dt))flow.ReadBed(patch.SurfaceRevision(),[&](auto add){
            for(const auto& [k,c]:patch.Edits()){
                const auto p=Coordinates({(k.x+.5)*dx,(k.y+.5)*dx});
                if(RiverReach::Inside(p))add(p,patch.SurfaceRelief(k)*dx*dx);
            }
        });
        flow.Advance(dt,dryingRate);
    }
};
}
