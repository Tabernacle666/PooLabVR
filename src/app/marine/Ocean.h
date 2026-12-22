#pragma once
#include "Shelf.h"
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
inline bool oceanStock(const Habitat& p,double depth,double latitude){
    if(depth<1.1)return false;
    const double roll=noise(p.key+427);
    const double warmth=smooth((36.-std::abs(latitude))/14.);
    const double light=smooth((43.-depth)/17.);
    const double reef=light*smooth((depth-1.)/3.);
    const double patch=.68+.24*std::sin(p.x*.12+p.z*.09)+.17*std::cos(p.z*.29);
    switch(p.kind){
    case Stock::Coral:return roll<reef*warmth*patch;
    case Stock::Kelp:return roll<reef*(.85-.54*warmth)*patch;
    case Stock::Reef:return roll<reef*warmth*.73;
    case Stock::Tuna:return depth>6.&&roll<(.14+.26*light)*smooth((68.-std::abs(latitude))/19.);
    case Stock::Shark:return depth>12.&&roll<.046;
    case Stock::Bottom:return depth>55.&&roll<.41*patch;
    case Stock::Bell:return depth>55.&&roll<.21;
    }
    return false;
}
// One shared skin, one local migration corridor. The route advances even
// while asleep. All lengths and speeds are metres and metres per second.
inline constexpr double BasinZ=850., TrackRadius=185., TrackDepth=21.;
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
            if(!MarineSurvey::seabed(s)||s.waterDepth<52.)return false;
        }
    }
    return true;
}
}
