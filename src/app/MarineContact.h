#pragma once
#include "SoilPatch.h"
#include "../core/EarthAtlas.h"

namespace OASIS::MarineContact {
inline double Dot(WorldPoint a,WorldPoint b){return EarthGeo::Dot(a,b);}
inline WorldPoint Limit(WorldPoint a,double cap){return a*(cap/std::max(cap,a.Length()));}
inline double Smooth(double x){x=std::clamp(x,0.,1.);return x*x*(3.-2.*x);}
inline WorldPoint Stroke(WorldPoint handVelocity,double clearance){
    // Slow recovery and small tracking jitter cost no momentum. No minimum span.
    const double gain=1.+11.*Smooth((clearance-.38)/1.65);
    return Limit(handVelocity,2.2)*(-gain*1.25*Smooth((handVelocity.Length()-.14)/.65));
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
        if(m!=Matter::FieldMaterial::PlanetSand&&m!=Matter::FieldMaterial::Scree)continue;
        auto part=patch.Extract(a,std::max(0.,dt)*.21*(1.-r/6.));
        moved+=part.thicknessM;
        patch.Deposit(b,part);
    }
    return moved;
}
}
