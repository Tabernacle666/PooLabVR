#pragma once
#include "Shelf.h"
#include "Optics.h"
#include "../../core/EarthAtlas.h"

namespace OASIS::Pelagic {
// Equal-length meridional rows. Longitude count follows the parallel.
// A multiple of PageCount keeps the toroidal cache valid at +/-180 degrees.
struct OceanGrid {
    double step;
    int rows;
    explicit OceanGrid(double metres=PageSize):step(metres),rows(int(std::ceil(pi*Planet::Radius/metres))){}
    int row(double lat)const{return std::clamp(int((lat+90.)/180.*rows),0,rows-1);}
    int columns(int z)const{
        const double width=tau*Planet::Radius*std::sin(pi*(z+.5)/rows);
        return PageCount*std::max(1,int(std::round(width/(step*PageCount))));
    }
    int column(double lon,int z)const{return int(std::floor((lon+180.)/360.*columns(z)));}
    int wrap(int x,int z)const{int n=columns(z);return (x%n+n)%n;}
    EarthGeo::Coord point(int x,int z,double u=.5,double v=.5)const{
        return {-90.+180.*(z+v)/rows,-180.+360.*(wrap(x,z)+u)/columns(z)};
    }
};
// Reserve the same number of logical slots on every visit. The choice
// of habitat never depends on which eye, frame or player loaded it first.
struct Coast {
    double warmth;
    bool estuary=false;
    bool polar=false;
};
inline Coast coastalClimate(const EarthAtlas& atlas,EarthGeo::Coord c){
    double warm=smooth((36.-std::abs(c.lat))/14.);
    const MarineSurvey::Chart chart(c);
    // One classification per geographic page. Prefer the nearest mapped
    // terrestrial zone. A river mouth is a distinct nursery, not a reef.
    for(double distance:{250.,1000.,4000.,12000.}){
        double sum=0.;int land=0;
        bool estuary=false,polar=false;
        for(int j=0;j<8;++j){
            const double a=tau*j/8.;
            auto p=chart.Radial(distance*std::cos(a),distance*std::sin(a));
            const auto g=atlas.At(p);
            if(g.Marine())continue;
            if(g.riverAxis||g.biome==14||g.body==WaterBody::Wetland)estuary=true;
            if(g.Water())continue;
            auto e=atlas.EnvironmentAt(EarthGeo::Geographic(p));
            if(e.fauna==FaunaGuild::Polar||e.flora==FloraGuild::Tundra)polar=true;
            sum+=g.biome<=3||g.biome==14||e.flora==FloraGuild::Tropical?1.:
                e.flora==FloraGuild::Boreal||e.flora==FloraGuild::Tundra||g.Ice()?0.:warm;
            ++land;
        }
        if(land||estuary)return {land?.5*(warm+sum/land):warm,estuary,polar};
    }
    return {warm,false,std::abs(c.lat)>66.};
}
inline double bottomLight(double depth){
    // Daylight potential, not instantaneous sunlight. The canopy persists at night.
    return smooth((BlackDepth-depth)/(BlackDepth-OASIS_LIT_DEPTH))*
        std::exp(-OASIS_WATER_ATTENUATION*std::max(0.,depth));
}
inline bool oceanStock(const Habitat& p,const EarthSample& geo,double latitude,Coast zone){
    if(!geo.Marine())return false;
    const double depth=geo.Depth();
    if(depth<.4)return false;
    const double roll=noise(p.key+427);
    const double warmth=zone.polar?0.:zone.warmth;
    const double patch=sat(.68+.24*std::sin(p.x*.12+p.z*.09)+.17*std::cos(p.z*.29));
    const double light=bottomLight(depth);
    const double growth=light<.01?0.:std::sqrt(light)*smooth((depth-.4)/1.6);
    const bool firm=geo.bottom==WaterBed::Rock||geo.bottom==WaterBed::Gravel;
    const bool soft=geo.bottom==WaterBed::Mud||geo.bottom==WaterBed::Peat;
    const double roots=firm?1.:soft?.06:.53;
    const double reef=zone.estuary||soft?0.:growth*warmth*patch;
    switch(p.kind){
    case Stock::Coral:return roll<reef;
    case Stock::Kelp:return roll<growth*patch*roots*(zone.estuary?.18:1.-.74*warmth);
    case Stock::Reef:return depth>1.5&&roll<reef*.73;
    case Stock::Tuna:return depth>6.&&!zone.polar&&roll<(.14+.26*light)*smooth((68.-std::abs(latitude))/19.);
    case Stock::Shark:return depth>12.&&!zone.polar&&roll<.046;
    case Stock::Bottom:return depth>55.&&roll<.41*patch;
    case Stock::Bell:return depth>8.&&roll<.21;
    case Stock::Crab:return depth<=55.&&roll<.46*patch;
    case Stock::Octopus:return depth>3.&&depth<150.&&roll<.18*patch*(firm?1.:.52);
    }
    return false;
}
inline bool squidHabitat(EarthGeo::Coord c,const EarthSample& s){
    return s.Marine()&&s.body==WaterBody::Ocean&&c.lat<=-45.&&s.Depth()>550.;
}
// One shared skin, one local migration corridor. The route advances even
// while asleep. All lengths and speeds are metres and metres per second.
inline constexpr double TrackRadius=185., TrackDepth=21.;
inline V migration(double t,double phase){
    const double a=t*(4.6/TrackRadius)+phase;
    return {TrackRadius*std::sin(a),-TrackDepth+3.4*std::sin(a*3.),-TrackRadius*std::cos(a)};
}
inline bool navigable(const MarineSurvey::Chart& chart,const EarthAtlas& atlas){
    // Validate the swept body and avoidance margin, including the spaces
    // between samples. Reject an obstructed corridor as a whole.
    for(int i=0;i<64;++i){
        const double a=tau*i/64.;
        for(double r:{TrackRadius,TrackRadius-30.,TrackRadius+30.}){
            auto s=atlas.At(chart.Radial(r*std::sin(a),-r*std::cos(a)));
            if(!s.Marine()||s.body!=WaterBody::Ocean||s.waterDepth<52.)return false;
        }
    }
    return true;
}
}
