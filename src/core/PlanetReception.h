#pragma once
#include "WorldCoordinates.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
namespace OASIS {
// Composition of the first creator reception, not an engine capacity policy.
// Set once by session startup, before any recipe worker is started.
inline bool FirstPlanetReception=false;
inline double PlanetBenchmarkKm=0.;
inline bool PlanetBakeOnly=false;
inline bool PlanetBenchmarkEmpty=false;
enum class ReceptionComposition {Full,Empty,Ground,Grass,Trees,Lightpole,Offices};
inline ReceptionComposition PlanetComposition=ReceptionComposition::Full;
inline bool PlanetShortBenchmark=false;
inline bool PlanetVegetationCampaign=false;
inline unsigned ReceptionLeafPercentOverride=0u;
inline bool ReceptionIntelligentLeaves=false;
inline double PlanetBenchmarkLegMeters(){return PlanetVegetationCampaign?1000.:2000.;}
inline double PlanetBenchmarkWarmupSeconds(){return PlanetVegetationCampaign?20.:12.;}
inline bool ReceptionHasSurface(){return PlanetComposition==ReceptionComposition::Full||PlanetComposition==ReceptionComposition::Ground;}
inline bool ReceptionHasGrass(){return PlanetComposition==ReceptionComposition::Full||PlanetComposition==ReceptionComposition::Grass;}
inline bool ReceptionHasTrees(){return PlanetComposition==ReceptionComposition::Full||PlanetComposition==ReceptionComposition::Trees;}
inline bool ReceptionHasPlants(){return ReceptionHasGrass()||ReceptionHasTrees();}
inline bool ReceptionHasLamps(){return PlanetComposition==ReceptionComposition::Full||PlanetComposition==ReceptionComposition::Lightpole;}
inline bool ReceptionHasOffices(){return PlanetComposition==ReceptionComposition::Full||PlanetComposition==ReceptionComposition::Offices;}
inline const char* ReceptionCompositionName(){
    switch(PlanetComposition){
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
// Experiments are opt-in; all original MOTEUR compositions remain unchanged.
enum class VegetationExperiment {Reference,Border,BorderLeaves30};
inline VegetationExperiment ReceptionVegetation=VegetationExperiment::Reference;
inline bool ReceptionHasVegetationBorder(){return ReceptionVegetation!=VegetationExperiment::Reference;}
inline unsigned ReceptionLeafPercent(){return ReceptionLeafPercentOverride?ReceptionLeafPercentOverride:ReceptionVegetation==VegetationExperiment::BorderLeaves30?130u:100u;}
inline bool ReceptionExtraLeaves(){return ReceptionLeafPercent()>100u;}
inline const char* ReceptionVegetationName(){
    if(PlanetVegetationCampaign){
        switch(ReceptionLeafPercent()){
        case 130u:return ReceptionIntelligentLeaves?"med-130-intelligent":"med-130-baseline";
        case 150u:return "med-150-intelligent";
        case 200u:return "med-200-branches";
        case 500u:return "med-500-branches";
        default:return "med-100-baseline";
        }
    }
    return ReceptionExtraLeaves()?"border30":ReceptionHasVegetationBorder()?"border":"reference";
}
inline const char* ReceptionTreeName(){
    switch(ReceptionTreeProfile){
    case ReceptionTrees::None:return "none";
    case ReceptionTrees::Med:return "med";
    case ReceptionTrees::High:return "high";
    case ReceptionTrees::Max:return "max";
    default:return "low";
    }
}
struct ReceptionGrid {
    static constexpr double Spacing=1000.,RoadHalf=5.;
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
