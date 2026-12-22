#pragma once
#include "EarthAtlas.h"
#include "MontrealParking.h"
#include "PlanetReception.h"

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
    // One directed cycle. The original Sweni to Lamar arc is leg zero.
    enum Stop : unsigned { SweniBank, LamarHill, Fiji, Boulevard, MacMacFalls, Garage, Beach, Stops };
    static constexpr unsigned Next(unsigned leg){return (leg+1)%Stops;}
    static constexpr unsigned Leg(unsigned encoded){return (encoded-1)/count;}
    static constexpr unsigned Encode(unsigned leg,unsigned j){return j?leg*count+j:0u;}
    static WorldPoint Point(unsigned stop,const Planet& body){
        switch(stop){
        case SweniBank:return SweniFrame().at(Sweni::lookout);
        case LamarHill:return Hill();
        case Fiji:return MarineSurvey::Chart({-17.3499010746,178.07471}).Radial(0.,-24.);
        case MacMacFalls:return MacMac::Player();
        case Boulevard:{
            const auto x=ReceptionGrid::Anchor(body.center.x),z=ReceptionGrid::Anchor(body.center.z)+20.;
            return WorldPoint{x,body.TangentHeight(x,z),z}-body.center;
        }
        case Garage:return MontrealParking::Point(0.,-43.);
        default:return KenogamiLaunch::Beach();
        }
    }
    static Frame Facing(unsigned stop,const Planet& body){
        const auto up=Unit(Point(stop,body));
        switch(stop){
        case SweniBank:return Level(up,SweniFrame().direction(Sweni::LionRest()-Sweni::lookout));
        case LamarHill:return Arrival();
        case Fiji:return Level(up,MarineSurvey::Chart({-17.3499010746,178.07471}).north);
        case MacMacFalls:return Level(up,MacMac::Park()-MacMac::Player());
        case Boulevard:return Level(up,{0.,0.,-1.});
        case Garage:return Level(up,MontrealParking::Point(-3.,-38.)-Point(Garage,body));
        default:return Level(up,KenogamiLaunch::Berth()-KenogamiLaunch::Beach());
        }
    }
    static unsigned Nearest(WorldPoint relative,const Planet& body){
        double distance=5000.;
        unsigned stop=Stops;
        for(unsigned i=0;i<Stops;++i){
            const double d=(Point(i,body)-relative).Length();
            if(d<distance){distance=d;stop=i;}
        }
        return stop;
    }
    unsigned leg{};
    // Parallel transport the final bearing backwards along the great circle.
    // This keeps the downward view continuous across meridians and avoids a
    // roll or a yaw correction when the camera rises to face the herd.
    static Frame Course(unsigned station,unsigned leg=SweniBank,const Planet& body={}){
        const auto a=Unit(Point(leg,body));
        const auto end=Facing(Next(leg),body);
        const auto start=Level(a,end.up);
        const double t=double(station)/(count+1);
        const double angle=std::acos(std::clamp(EarthGeo::Dot(a,end.up),-1.,1.));
        const double arc=angle*t*(.4+.6*t*(3.-2.*t));
        const auto up=a*std::cos(arc)+start.forward*std::sin(arc);
        const auto along=start.forward*std::cos(arc)-a*std::sin(arc);
        const auto last=start.forward*std::cos(angle)-a*std::sin(angle);
        return Level(up,along*EarthGeo::Dot(last,end.forward)+start.right*EarthGeo::Dot(start.right,end.forward));
    }
    template<class Surface> static WorldPoint Sample(const Surface& surface,unsigned station,unsigned leg=SweniBank){
        const auto up=Course(station,leg,surface.body).up;
        const auto p=surface.body.center+up*Planet::Radius;
        // Same physical reference as EarthFloor in free flight. The ocean
        // triangles carry the bottom. Their waterline is a separate surface.
        if(EarthFreeRoam()){
            const auto geo=ActiveEarthAtlas->At(p-surface.body.center);
            if(geo.NativeWater())return p+up*(double(geo.height)+height);
        }
        const auto ground=surface.RadialContact(p);
        return (ground?*ground:surface.Warp(p))+up*height;
    }
    static double Ease(double t){
        t=std::clamp(t,0.,1.);
        return t*t*(3.-2.*t);
    }
    bool active{},continuous{};
    double elapsed{};
    int64_t last{},ticks{};
    void Start(int64_t now){active=continuous=true;elapsed=0.;ticks=0;last=now;}
    void Advance(int64_t now,bool live){
        if(live&&continuous&&now>last)ticks+=now-last;
        continuous=live;last=now;
        elapsed=std::min(duration,double(ticks)/1.e9);
        if(elapsed>=duration)active=false;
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
