#pragma once
#include "SoilPatch.h"
#include "../core/EarthAtlas.h"

namespace OASIS::MarineContact {
inline double Dot(WorldPoint a,WorldPoint b){return EarthGeo::Dot(a,b);}
inline WorldPoint Limit(WorldPoint a,double cap){return a*(cap/std::max(cap,a.Length()));}
inline double Smooth(double x){x=std::clamp(x,0.,1.);return x*x*(3.-2.*x);}
inline WorldPoint FreeFlight(WorldPoint stick){
    const double length=stick.Length();
    if(length<=.12)return {};
    const double u=std::min(1.,(length-.12)/.88);
    // Same 10 to 100 km/h range as Earth free flight, on one stick.
    return stick*((10./3.6)*u*(1.+9.*u*u*u)/length);
}
inline double ShoreClearance(double bed){
    return .33+1.32*Smooth((bed+.62)/.50);
}
inline WorldPoint ExitArc(WorldPoint start,WorldPoint side,WorldPoint up,double height,double fraction){
    const double u=Smooth(fraction);
    return start+side*(1.32*u)+up*(1.32*u*(1.-u)-(height+.44)*u*u);
}
inline WorldPoint Nearest(WorldPoint p,WorldPoint a,WorldPoint b){
    const auto axis=b-a;
    return a+axis*std::clamp(Dot(p-a,axis)/std::max(1.e-12,Dot(axis,axis)),0.,1.);
}
// A palm pushes a fan of real columns outwards. Keep parcel composition,
// never delete a parcel at a patch edge. NotifyChange drives native mesh edits.
inline double Rake(Matter::SoilPatch& patch,Matter::SoilCellKey centre,double dt){
    double moved=0.;
    for(int y=-2;y<=2;++y)for(int x=-2;x<=2;++x){
        const int r=x*x+y*y;
        if(r>5)continue;
        Matter::SoilCellKey a{centre.x+x,centre.y+y};
        const int sign=x<0?-1:1;
        Matter::SoilCellKey b{a.x+sign*4,a.y+y};
        if(!patch.InMatterDomain(a)||!patch.InMatterDomain(b))continue;
        const auto m=patch.FieldAt(a);
        if(m!=Matter::FieldMaterial::PlanetSand&&m!=Matter::FieldMaterial::Scree&&m!=Matter::FieldMaterial::PlanetMud)continue;
        auto part=patch.Extract(a,std::max(0.,dt)*.21*(1.-r/6.));
        moved+=part.thicknessM;
        patch.Deposit(b,part);
    }
    return moved;
}
}
