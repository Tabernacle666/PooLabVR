#pragma once
#include "RiverReach.h"
#include <memory>
#include "SoilPatch.h"
#include "../core/KenogamiSurvey.h"

namespace OASIS {
// Persistent, planet-relative anchor. A reach can cross several soil pages,
// but its water inventory and inlet/outlet are integrated exactly once.
struct RiverSite {
    WorldPoint center,along;
    double datum;
    std::shared_ptr<RiverReach> state;
    bool stocked{};
    Kenogami::Axis axis{};
    // A surveyed vector has priority. Else infer a tangent from the principal
    // direction of neighbouring occupied 1/480 degree river-mask samples.
    // A wet pixel alone (lake, marsh, ocean) is never a river source.
    static Kenogami::Axis Axis(const EarthAtlas& atlas,EarthGeo::Coord c){
        const auto sample=atlas.At(c);
        if(sample.Regional()&&!sample.estuary){
            const auto& map=atlas.Hydrography();
            if(map.Query(c.lat,c.lon).bank>0.)return {};
            return map.Reach(c.lat,c.lon);
        }
        if(!sample.riverAxis)return {};
        const double scale=std::cos(c.lat*EarthGeo::Rad);
        double xx=0.,xy=0.,yy=0.;
        const auto neighbour=[&](int x,int y){
            return EarthGeo::Coord{std::clamp(c.lat+y/480.,-90.,90.),std::remainder(c.lon+x/480.,360.)};
        };
        for(int y=-2;y<=2;++y)for(int x=-2;x<=2;++x){
            if((x||y)&&atlas.At(neighbour(x,y)).riverAxis){
                xx+=x*x*scale*scale;xy+=x*y*scale;yy+=y*y;
            }
        }
        const double dx=atlas.At(neighbour(-1,0),false).height-atlas.At(neighbour(1,0),false).height;
        const double dy=atlas.At(neighbour(0,-1),false).height-atlas.At(neighbour(0,1),false).height;
        const double angle=std::hypot(xx-yy,2.*xy)>1.e-6?.5*std::atan2(2.*xy,xx-yy):std::atan2(dy*scale,dx);
        const double e=std::cos(angle),n=std::sin(angle);
        const double sign=e*dx+n*dy*scale<0.?-1.:1.;
        return {c.lat,c.lon,e*sign,n*sign,1.5};
    }
};

// Local metric projection of the same reach on each intersected chart.
struct RiverChart {
    using XY=Matter::Tangent2;
    using Point=RiverReach::Point;
    static constexpr double Apron=1.;
    XY center,along;
    double datum;
    std::shared_ptr<RiverReach> state;
    RiverReach& flow;
    RiverChart(XY origin,XY tangent,const RiverSite& site)
        :center(origin),along(tangent),datum(site.datum),state(site.state),flow(*state){}
    XY Local(Point p)const{
        return {center.x+p.s*along.x-p.n*along.y,center.y+p.s*along.y+p.n*along.x};
    }
    Point Coordinates(XY v)const{
        const double x=v.x-center.x,y=v.y-center.y;
        return {x*along.x+y*along.y,y*along.x-x*along.y};
    }
    bool Touches(XY v,double pad)const{
        const auto p=Coordinates(v);
        return std::abs(p.s)<=flow.extent+pad&&std::abs(p.n)<=flow.bank+pad;
    }
    // Continue the existing working slope underneath both axles. Otherwise
    // the native bank can put a step between the parking point and the pile.
    static double Footprint(Point p){
        const double bed=std::max(std::abs(p.s)-RiverReach::Half,std::abs(p.n)-RiverReach::Bank);
        const double lane=std::max(std::abs(p.s)-3.,std::abs(p.n+5.)-2.25);
        return std::min(bed,lane);
    }
    static double Lot(Point p){return std::max(std::abs(p.s)-21.,std::abs(p.n+26.)-16.);}
    double Margin(Point p)const{
        if(!flow.Works())return Footprint(p)-Apron;
        const double bed=std::max(std::abs(p.s)-flow.extent,std::abs(p.n)-flow.bank);
        return std::min(bed,Lot(p))-6.;
    }
    double Ground(XY v,double native)const{
        const auto p=Coordinates(v);
        if(flow.Works()){
            const double d=Margin(p);
            if(d>=0.)return native;
            const double t=std::clamp(-d/6.,0.,1.);
            // Continue the wet cross section into the two receiving shorelines.
            const double edge=std::max(0.,std::abs(p.s)-flow.extent);
            const double x=std::clamp(p.s,-flow.extent,flow.extent);
            const auto bed=flow.Bed({x,p.n});
            // Meet the lake plane at the open boundary. Never leave a
            // submerged step, nor a straight artificial wall across the lake.
            const double lip=std::clamp((std::abs(p.s)-flow.extent+2.)*.5,0.,1.);
            const double bank=std::clamp((std::abs(p.n)-flow.radius)/3.,0.,1.);
            const double join=std::lerp(bed,-flow.grade*x,lip*bank);
            const double fade=std::min(std::clamp(1.-edge/2.,0.,1.),t);
            return std::lerp(native,datum+join,fade*fade*(3.-2.*fade));
        }
        const double d=Footprint(p);
        if(d>=Apron)return native;
        const double t=std::max(0.,d/Apron);
        return std::lerp(datum+flow.Bed(p),native,t*t*(3.-2.*t));
    }
    // A coarse global river pixel includes both banks. Reserve the dry
    // approach beyond the wet solver's edge for the rider and the ATV.
    static bool Approach(Point p){
        return std::abs(p.s)<3.&&p.n<=-RiverReach::Bank&&p.n> -7.25;
    }
    double Sample(XY v,bool moisture)const{
        const auto p=Coordinates(v);
        if(flow.Works()&&!moisture&&Lot(p)<=0.)return 0.;
        if(!flow.Contains(p))return !moisture&&Approach(p)?0.:-1.;
        const auto& c=flow.At(p);
        if(!moisture)return c.water;
        return std::abs(p.n-flow.Centre(p.s))<=flow.RadiusAt(p.s)+.45?c.moisture:-1.;
    }

};
}
