#pragma once
#include "EarthAtlas.h"
#include "MontrealParking.h"
#include "CanadaRoute.h"
#include "KenogamiSurvey.h"
#include "ForgesSite.h"
#include "PlanetReception.h"

namespace OASIS {
// Shared by the XR pose and the terrain catalogue. Station zero uses normal
// local streaming, including both vertical legs. Never integrate speed in km/s.
struct FaunaFlight {
    // Time and spatial sampling are independent. Both directions use the
    // same catalogue, even when the creator retimes the tour at launch.
    static constexpr double defaultSpeed=.75, duration=6./defaultSpeed, height=100., eye=1.72;
    static constexpr double lift=duration*11./60.,approach=duration*.75;
    static inline double speed=defaultSpeed;
    static constexpr unsigned count=408; // 90 distinct samples/s at default speed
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
    enum Stop : unsigned { SweniBank,LamarHill,Fiji,Boulevard,MacMacFalls,Garage,Beach,Works,Forges,Quay,NoStop };
    // This list alone defines the edges and their inverse. Mac-Mac stays
    // playable in the world while its Defender is under performance review.
    static constexpr std::array order{Beach,SweniBank,LamarHill,Fiji,Quay,Garage,Works,Boulevard,Forges};
    static constexpr unsigned Stops=unsigned(order.size());
    static constexpr unsigned Index(unsigned stop){
        for(unsigned i=0;i<Stops;++i)if(order[i]==stop)return i;
        return Stops;
    }
    static constexpr unsigned Next(unsigned s){return order[(Index(s)+1)%Stops];}
    static constexpr unsigned Previous(unsigned s){return order[(Index(s)+Stops-1)%Stops];}
    static constexpr unsigned Leg(unsigned encoded){return order[(encoded-1)/count];}
    static constexpr unsigned Encode(unsigned leg,unsigned j){return j?Index(leg)*count+j:0u;}
    static WorldPoint Pier(){
        const auto& road=Canada::Spine();
        const auto axis=Unit(road.back().p-road[road.size()-2].p);
        return Unit(road.back().p-axis*8.)*Planet::Radius;
    }
    static bool DryDeck(unsigned stop,WorldPoint radial,double level){
        if(stop!=Quay)return false;
        const auto s=Canada::At(radial);
        return Canada::Deck(s)&&s.height>level;
    }
    static WorldPoint Point(unsigned stop,const Planet& body){
        switch(stop){
        case Quay:return Pier();
        case Works:return KenogamiSurvey::Works().Driver();
        case Forges:return Yard::Foot();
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
        case Quay:return Level(up,Canada::Dock()-Pier());
        case Works:return Level(up,KenogamiSurvey::Works().Machine()-Point(Works,body));
        case Forges:return Level(up,Yard::North());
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
        unsigned stop=NoStop;
        for(unsigned i:order){
            const double d=(Point(i,body)-relative).Length();
            if(d<distance){distance=d;stop=i;}
        }
        return stop;
    }
    // Adjacent neighbourhoods stay on the normal streaming path.
    static bool Local(unsigned edge,const Planet& body){
        return (Point(edge,body)-Point(Next(edge),body)).Length()<2000.;
    }
    enum class Direction : int { Previous=-1,None=0,Next=1 };
    static Direction Command(bool flying,bool modifier,bool next,bool previous){
        if((!flying&&!modifier)||next==previous)return Direction::None;
        return next?Direction::Next:Direction::Previous;
    }
    unsigned leg=SweniBank;
    bool backwards{},returning{};
    unsigned Origin()const{return backwards?Next(leg):leg;}
    unsigned End()const{return backwards?leg:Next(leg);}
    unsigned Target()const{return returning?Origin():End();}
    unsigned First()const{return backwards?count+1:0;}
    unsigned Last()const{return backwards?0:count+1;}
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
    int64_t last{},ticks{},span{};
    bool Begin(unsigned from,Direction direction,int64_t now){
        if(active||Index(from)==Stops||direction==Direction::None)return false;
        backwards=direction==Direction::Previous;
        leg=backwards?Previous(from):from;
        Start(now);
        return true;
    }
    void Start(int64_t now){
        active=continuous=true;returning=false;elapsed=0.;ticks=0;last=now;
        span=std::llround(6.e9/speed);
    }
    void Advance(int64_t now,bool live,Direction command=Direction::None){
        if(!active)return;
        if(live&&continuous&&now>last){
            const auto step=std::min(now-last,span);
            ticks=returning?std::max<int64_t>(0,ticks-step):std::min(span,ticks+step);
        }
        if(live&&continuous&&command!=Direction::None)
            returning=(command==Direction::Previous)!=backwards;
        continuous=live;last=now;
        elapsed=duration*(double(ticks)/double(span));
        if(returning?ticks==0:ticks==span)active=false;
    }
    unsigned Station()const{
        if(elapsed<lift||elapsed>=approach)return 0;
        const unsigned j=1+std::min(count-1,unsigned((elapsed-lift)*count/(approach-lift)));
        return backwards?count+1-j:j;
    }
    double Rise()const{return Ease(elapsed/lift);}
    double Descent()const{return Ease((elapsed-approach)/(duration-approach));}
    double Release()const{return Ease((elapsed-approach-.4)/(duration-approach-.4));}
};
}
