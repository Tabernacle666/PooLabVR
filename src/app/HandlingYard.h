#pragma once
#include "SoilPatch.h"
#include "../core/EarthAtlas.h"
#include <string_view>

namespace OASIS::Yard {
using namespace Matter;
// Merge exactly four by four ownership tiles on the +Y face. The surrounding
// 14 m of island soil keep the working area clear of all transport boundaries.
// The prepared yard now occupies 120 groups. Keep 17 more for edits
// and reserve a successor page for each additional visible group.
inline constexpr unsigned ExtraGroups=57;
inline constexpr double FireX=-13.,FireZ=-22.,SandHeight=.14;
inline constexpr double SandX=-10.,SandZ=-26.,SandHalf=6.;
constexpr double Span=128.,Mid=Span/2.,HalfPad=50.;
// Trois-Rivieres, Sable des Forges, lots 11-15. Quebec register
// 90551128 (9730_fiche.pdf, p. 44). Snap only the shared physical chart.
inline WorldPoint Centre(){
    static const WorldPoint centre=[]{
        const auto d=EarthGeo::Direction(46.396292,-72.692589);
        const auto snap=[&](double v){
            return std::round((Planet::Radius*v/d.y+Planet::Radius)/32.)*32.-Planet::Radius;
        };
        const WorldPoint p{snap(d.x),Planet::Radius,snap(d.z)};
        return p*(Planet::Radius/p.Length());
    }();
    return centre;
}
inline WorldPoint Up(){return Centre()*(1./Planet::Radius);}
inline WorldPoint East(){
    const auto d=Up();const WorldPoint v{d.y,-d.x,0.};
    return v*(1./v.Length());
}
inline WorldPoint North(){
    const auto e=East(),u=Up();
    return {e.y*u.z-e.z*u.y,e.z*u.x-e.x*u.z,e.x*u.y-e.y*u.x};
}
inline WorldPoint Point(double x,double z){
    const auto p=Centre()+East()*x+North()*z;
    return p*(Planet::Radius/p.Length());
}
// Planet-centred position, projected into the same tangent frame as the pad.
inline bool Overlaps(WorldPoint p,double halfSize){
    static const WorldPoint up=Up(),east=East(),north=North();
    const double h=EarthGeo::Dot(p,up);
    if(h<=0.)return false;
    const double limit=h*(halfSize/Planet::Radius);
    return std::abs(EarthGeo::Dot(p,east))<=limit&&std::abs(EarthGeo::Dot(p,north))<=limit;
}
inline bool Paved(double x,double z){return std::max(std::abs(x-Mid),std::abs(z-Mid))<HalfPad;}
struct Stock {
    double x,z,radius,height;
    std::string_view label;
    Bed bed;
    SoilCover cover=SoilCover::Bare;
    double snow{};
};
inline constexpr Stock Stocks[]{
    {-36, 36,3.4,1.55,"SABLE",Bed::Sand},
    {-12, 36,3.6,1.35,"NEIGE",Bed::Asphalt,SoilCover::Bare,1.35},
    { 12, 36,3.4,1.20,"BOUE AMUSANTE",Bed::Forgiving},
    { 36, 36,3.6,1.00,"BOUE FATALE",Bed::Fatal},
    {-36, 12,3.0,1.60,"GRAVELLE",Bed::Gravel},
    {-36,-12,3.0,1.45,"TERRE SECHE",Bed::Dry},
    { 36, 12,3.0,1.05,"PELOUSE",Bed::Dry,SoilCover::Grass},
    { 36,-12,3.0,1.05,"MOUSSE",Bed::Forgiving,SoilCover::Moss},
    {-36,-36,3.0,1.10,"HERBE + NEIGE",Bed::Dry,SoilCover::Grass,.25},
    {-12,-36,3.0,1.10,"HERBE + BOUE",Bed::Forgiving,SoilCover::Grass},
    { 12,-36,3.0,1.10,"HERBE + MARAIS",Bed::Fatal,SoilCover::Grass},
    { 36,-36,3.0,1.10,"HERBE + SABLE",Bed::Sand,SoilCover::Grass}
};
inline constexpr Stock Quarry{6.,-16.,5.3,3.65,"CHANTIER",Bed::Gravel};
// Approach from the west with either blade. Leave both ramps clear.
inline constexpr Stock Backfill{-28.5,0.,4.8,3.,"SABLE",Bed::Sand};
// Centre of a four-metre detail group. Include groups along the sloped
// skirt and the excavation zone, even when the camera is with player two.
inline bool StockGroup(double x,double z){
    const auto covers=[&](const Stock& pile){
        const double dx=std::max(0.,std::abs(x-pile.x)-2.);
        const double dz=std::max(0.,std::abs(z-pile.z)-2.);
        return dx*dx+dz*dz<pile.radius*pile.radius;
    };
    if(std::max(std::abs(x-SandX),std::abs(z-SandZ))<SandHalf)return true;
    if(YardTrench::Apron(x+Mid,z+Mid)<3.5)return true;
    if(covers(Backfill)||covers(Quarry)||(std::abs(x-6.)<=4.5&&std::abs(z+30.6)<=4.4))return true;
    for(const auto& pile:Stocks)if(covers(pile))return true;
    return std::max(std::abs(x),std::abs(z))<=6.;
}
inline void Install(SoilPatch& patch){
    patch.EnableHandlingYard();
    const double step=patch.CellSize();
    // A removable sand layer on the apron, with a stable sloping lip.
    const auto lo=patch.Key({Mid+SandX-SandHalf,Mid+SandZ-SandHalf});
    const auto hi=patch.Key({Mid+SandX+SandHalf,Mid+SandZ+SandHalf});
    for(auto y=lo.y;y<hi.y;++y)for(auto x=lo.x;x<hi.x;++x){
        const double edge=SandHalf-std::max(std::abs((x+.5)*step-Mid-SandX),std::abs((y+.5)*step-Mid-SandZ));
        SoilColumn sand{};
        sand.thicknessM=std::min(SandHeight,edge*.65);
        sand.history=BedHistory(Bed::Sand);
        sand.layered=true;
        patch.PlaceStock({x,y},sand);
    }
    // Leave the twelve labelled ATV specimens unchanged.
    for(int y=310;y<358;++y)for(int x=675;x<725;++x){
        SoilColumn earth=patch.Read({x,y});
        const double rim=std::min(2.5-std::abs((x+.5)*step-70.),2.4-std::abs((y+.5)*step-33.4));
        earth.thicknessM-=std::min(1.65,rim*.93);
        patch.PlaceStock({x,y},earth);
    }
    for(size_t index=0;index<std::size(Stocks)+2;++index){
        const auto& pile=index<std::size(Stocks)?Stocks[index]:index==std::size(Stocks)?Quarry:Backfill;
        const auto a=patch.Key({Mid+pile.x-pile.radius,Mid+pile.z-pile.radius});
        const auto b=patch.Key({Mid+pile.x+pile.radius,Mid+pile.z+pile.radius});
        for(auto y=a.y;y<=b.y;++y)for(auto x=a.x;x<=b.x;++x){
            const double r=std::hypot((x+.5)*step-Mid-pile.x,(y+.5)*step-Mid-pile.z)/pile.radius;
            if(r>=1.)continue;
            SoilColumn c{};
            c.thicknessM=pile.height*(1.-r);
            c.history=BedHistory(pile.bed);
            c.layered=true;
            c.looseM=c.overburdenM=pile.snow*(1.-r);
            if(c.looseM>0.)c.looseHistory.snowFraction=1.;
            c.cover=pile.cover;
            c.coverM=std::min(RootRecipe(c.cover).depthM,c.thicknessM-c.looseM);
            c.rooted=c.coverM>0.;
            // Gravel in a heap is loose, unlike a compacted road bed.
            if(pile.bed==Bed::Gravel){c.looseM=c.overburdenM=c.thicknessM;c.looseHistory=c.history;}
            patch.PlaceStock({x,y},c);
        }
    }
}
}
