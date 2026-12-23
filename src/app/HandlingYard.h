#pragma once
#include "SoilPatch.h"
#include "../core/EarthAtlas.h"
#include <string_view>

namespace OASIS::Yard {
using namespace Matter;
// Merge exactly four by four ownership tiles on the +Y face. The surrounding
// 14 m of island soil keep the working area clear of all transport boundaries.
constexpr double Span=128.,Mid=Span/2.,HalfPad=50.;
inline WorldPoint Centre(){
    static const WorldPoint centre=[]{
        const auto d=EarthGeo::Direction(45.51345,-73.5700);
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
    {-20,-36,3.0,1.10,"HERBE + BOUE",Bed::Forgiving,SoilCover::Grass},
    { 22,-36,3.0,1.10,"HERBE + MARAIS",Bed::Fatal,SoilCover::Grass},
    { 36,-36,3.0,1.10,"HERBE + SABLE",Bed::Sand,SoilCover::Grass}
};
inline constexpr Stock Quarry{6.,-16.,5.3,3.65,"CHANTIER",Bed::Gravel};
// Approach from the west with either blade. Leave both ramps clear.
inline constexpr Stock Backfill{-28.5,23.,4.8,3.,"SABLE",Bed::Sand};
// Keep the F190 bay and the through lane open. All quantities, layering
// and root types are those of the handling yard.
inline SoilColumn Column(const Stock& pile,double r){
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
    return c;
}
}
