#pragma once
#include "WorldCoordinates.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
namespace OASIS {
// Composition of the first creator reception, not an engine capacity policy.
// Set once by session startup, before any recipe worker is started.
inline bool FirstPlanetReception=false;
inline double PlanetBenchmarkKm=0.;
inline bool PlanetBakeOnly=false;
inline bool PlanetBenchmarkEmpty=false;
enum class ReceptionComposition {Full,Empty,Ground,Grass,Trees,Lightpole,Offices,Fields,Woods,RoadTrip};
inline ReceptionComposition PlanetComposition=ReceptionComposition::Full;
inline bool PlanetShortBenchmark=false;
inline bool ReceptionHasCrops(){return PlanetComposition==ReceptionComposition::RoadTrip||PlanetComposition==ReceptionComposition::Fields||PlanetComposition==ReceptionComposition::Woods;}
inline bool ReceptionHasSurface(){return PlanetComposition==ReceptionComposition::Full||PlanetComposition==ReceptionComposition::Ground||ReceptionHasCrops();}
inline bool ReceptionHasGrass(){if(PlanetComposition==ReceptionComposition::RoadTrip)return false;return PlanetComposition==ReceptionComposition::Full||PlanetComposition==ReceptionComposition::Grass||ReceptionHasCrops();}
inline bool ReceptionHasTrees(){return PlanetComposition==ReceptionComposition::RoadTrip||PlanetComposition==ReceptionComposition::Full||PlanetComposition==ReceptionComposition::Trees||PlanetComposition==ReceptionComposition::Woods;}
inline bool ReceptionHasPlants(){return ReceptionHasGrass()||ReceptionHasTrees();}
inline bool ReceptionHasLamps(){return PlanetComposition==ReceptionComposition::Full||PlanetComposition==ReceptionComposition::Lightpole||PlanetComposition==ReceptionComposition::Woods;}
inline bool ReceptionHasOffices(){return PlanetComposition==ReceptionComposition::Full||PlanetComposition==ReceptionComposition::Offices||PlanetComposition==ReceptionComposition::Woods;}
inline const char* ReceptionCompositionName(){
    switch(PlanetComposition){
    case ReceptionComposition::RoadTrip:return "nrn";
    case ReceptionComposition::Fields:return "keno_fields";
    case ReceptionComposition::Woods:return "keno_woods";
    case ReceptionComposition::Empty:return "empty";
    case ReceptionComposition::Ground:return "ground";
    case ReceptionComposition::Grass:return "grass";
    case ReceptionComposition::Trees:return "trees";
    case ReceptionComposition::Lightpole:return "lightpole";
    case ReceptionComposition::Offices:return "offices";
    default:return "reception";
    }
}
inline double ReceptionResidentRadius=1000.;
enum class ReceptionTrees {Low,Med,High,Max,None};
inline ReceptionTrees ReceptionTreeProfile=ReceptionTrees::Low;
inline const char* ReceptionTreeName(){
    switch(ReceptionTreeProfile){
    case ReceptionTrees::None:return "none";
    case ReceptionTrees::Med:return "med";
    case ReceptionTrees::High:return "high";
    case ReceptionTrees::Max:return "max";
    default:return "low";
    }
}
inline bool UrbanReception(){return FirstPlanetReception&&PlanetBenchmarkKm<=0.&&!PlanetBakeOnly&&(PlanetComposition==ReceptionComposition::Full||PlanetComposition==ReceptionComposition::Woods);}
struct ReceptionGrid {
    static constexpr double Spacing=402.336,RoadHalf=4.;
    static double Anchor(double p){return Spacing*std::round(p/Spacing);}
    static constexpr double WalkWidth=1.65,WalkCorner=2.15,WalkTop=.155,CurbTop=.175;
    static constexpr double Bevel=.025,Lip=.185;
    inline static const auto Arc=[]{
        std::array<WorldPoint,8> arc{};
        constexpr double step=1.5707963267948966/8.;
        for(size_t i=0;i<arc.size();++i){
            const double t=(i+.5)*step;
            arc[i]={std::cos(t)/std::cos(.5*step),0.,std::sin(t)/std::cos(.5*step)};
        }
        return arc;
    }();
    static double UrbanCurbDistance(WorldPoint p,const Planet& body){
        if(p.y<=body.center.y)return 1.e20;
        const double x=p.x-Anchor(body.center.x),z=p.z-Anchor(body.center.z);
        const double a=RoadHalf+WalkCorner-std::min(x,Spacing-x);
        const double b=RoadHalf+WalkCorner-std::min(z,Spacing-z);
        double d=std::max(a,b);
        if(a>0.&&b>0.)for(auto n:Arc)d=std::max(d,a*n.x+b*n.z);
        return d-WalkCorner;
    }
    static double UrbanWalkLift(WorldPoint p,const Planet& body){
        if(!UrbanReception())return 0.;
        const double d=-UrbanCurbDistance(p,body);
        if(d<=0.||d>=WalkWidth)return 0.;
        if(d<Bevel)return CurbTop*d/Bevel;
        if(d<Lip)return std::lerp(CurbTop,WalkTop,std::max(0.,1.-(Lip-d)/Bevel));
        return WalkTop*std::min(1.,(WalkWidth-d)/Bevel);
    }
    static double AxisDistance(double p){return std::abs(p-Spacing*std::round(p/Spacing));}
    static int Axis(WorldPoint d){
        return std::abs(d.y)>=std::abs(d.x)&&std::abs(d.y)>=std::abs(d.z)?1:
               std::abs(d.x)>=std::abs(d.z)?0:2;
    }
    static double Coordinate(WorldPoint p,int a){return a==0?p.x:a==1?p.y:p.z;}
    static int First(int axis){return axis==0?1:0;}
    static int Second(int axis){return axis==2?1:2;}
    static double RoadDistance(WorldPoint p,const Planet& body){
        const int a=Axis(p-body.center);
        return std::min(AxisDistance(Coordinate(p,First(a))),AxisDistance(Coordinate(p,Second(a))));
    }
    static uint32_t Hash(int64_t x,int64_t z,uint32_t salt){
        uint64_t n=uint64_t(x)*0x9e3779b97f4a7c15ull^uint64_t(z)*0xbf58476d1ce4e5b9ull^salt;
        n=(n^(n>>30))*0xbf58476d1ce4e5b9ull;n=(n^(n>>27))*0x94d049bb133111ebull;
        return uint32_t(n^(n>>31));
    }
    static double Unit(int64_t x,int64_t z,uint32_t salt){
        return (double(Hash(x,z,salt))+.5)/4294967296.;
    }
};
}
