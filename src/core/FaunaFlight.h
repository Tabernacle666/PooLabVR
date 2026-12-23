#pragma once
#include "EarthAtlas.h"

namespace OASIS {
// Shared by the XR pose and the terrain catalogue. Station zero uses normal
// local streaming, including both vertical legs. Never integrate speed in km/s.
struct FaunaFlight {
    static constexpr double lift=1.1, approach=4.5, duration=6., height=100., eye=1.72;
    static constexpr unsigned count=408; // 120 samples/s on the intercontinental leg
    struct Frame { WorldPoint up,forward,right; };
    static WorldPoint Unit(WorldPoint v){return v*(1./v.Length());}
    static Frame Level(WorldPoint up,WorldPoint facing){
        const auto f=Unit(facing-up*EarthGeo::Dot(up,facing));
        return {up,f,{up.y*f.z-up.z*f.y,up.z*f.x-up.x*f.z,up.x*f.y-up.y*f.x}};
    }
    static WorldPoint Hill(){return LamarValley{}.Relative(0.,Lamar::hillZ);}
    static Frame Arrival(){
        const LamarValley v;
        return Level(Unit(Hill()),v.across-v.along*.31);
    }
    // Parallel transport the final bearing backwards along the great circle.
    // This keeps the downward view continuous across meridians and avoids a
    // roll or a yaw correction when the camera rises to face the herd.
    static Frame Course(unsigned station){
        return Course(station,Unit(SweniFrame().at(Sweni::lookout)),Arrival());
    }
    static Frame Course(unsigned station,WorldPoint a,Frame end){
        if(EarthGeo::Dot(a,end.up)>.999999999999)return end;
        const auto start=Level(a,end.up);
        const double t=double(station)/(count+1);
        const double angle=std::acos(std::clamp(EarthGeo::Dot(a,end.up),-1.,1.));
        const double arc=angle*t*(.4+.6*t*(3.-2.*t));
        const auto up=a*std::cos(arc)+start.forward*std::sin(arc);
        const auto along=start.forward*std::cos(arc)-a*std::sin(arc);
        const auto last=start.forward*std::cos(angle)-a*std::sin(angle);
        return Level(up,along*EarthGeo::Dot(last,end.forward)+start.right*EarthGeo::Dot(start.right,end.forward));
    }
    template<class Surface> static WorldPoint Sample(const Surface& surface,unsigned station){
        return Sample(surface,Course(station).up);
    }
    template<class Surface> static WorldPoint Sample(const Surface& surface,WorldPoint up){
        const auto p=surface.body.center+up*Planet::Radius;
        const auto ground=surface.RadialContact(p);
        const auto floor=ground?*ground:surface.Warp(p);
        // Follow the free surface over water. The seabed may lie kilometres
        // below the previous atlas datum used by both the eye and terrain.
        if(ActiveEarthAtlas){
            const auto geo=ActiveEarthAtlas->At(p-surface.body.center);
            if(geo.Lake()||MarineSurvey::seabed(geo))
                return p+up*(height+std::max(surface.body.Altitude(floor),geo.WaterLevel()));
        }
        return floor+up*height;
    }
    static double Ease(double t){
        t=std::clamp(t,0.,1.);
        return t*t*(3.-2.*t);
    }
    bool active{},continuous{},returning{};
    double elapsed{};
    int64_t last{},ticks{};
    void Start(int64_t now){active=continuous=true;returning=false;elapsed=0.;ticks=0;last=now;}
    void Advance(int64_t now,bool live){
        if(live&&continuous&&now>last){
            const auto step=(now-last)*3/4;
            ticks=returning?std::max<int64_t>(0,ticks-step):ticks+step;
        }
        continuous=live;last=now;
        elapsed=std::min(duration,double(ticks)/1.e9);
        if(elapsed>=duration||(returning&&ticks==0))active=false;
    }
    unsigned Station()const{
        if(elapsed<lift||elapsed>=approach)return 0;
        // The runtime may round a 120 Hz boundary down to the prior ns.
        const auto offset=ticks-int64_t(lift*1.e9);
        return std::min(count,1u+unsigned((offset+1)*count/int64_t((approach-lift)*1.e9)));
    }
    double Rise()const{return Ease(elapsed/lift);}
    double Descent()const{return Ease((elapsed-approach)/(duration-approach));}
    double Release()const{return Ease((elapsed-approach-.3)/(duration-approach-.3));}
};
}
