#pragma once
#include "../core/PlanetReception.h"

namespace OASIS::BridgeTrial {
// A local metric chart in the existing urban block. All distances in metres.
// The two surfaces use the same origin and UV, but never share soil columns.
enum class Layer : unsigned char { Planet, Cut, Deck };
inline bool enabled=false;
constexpr int Module=4,Modules=6;
constexpr double HalfSpan=Module*Modules*.5,HalfWidth=4.,HalfLength=28.,Depth=5.;
constexpr double Apron=4.,QuadZ=-8.,EyeZ=QuadZ-1.45;
static_assert(HalfSpan+Apron<=30. && HalfLength<=30.);
struct UV {double x,z;};
inline bool InCut(UV p){return std::abs(p.x)<HalfSpan&&std::abs(p.z)<HalfLength;}
inline bool OnDeck(UV p){return std::abs(p.x)<HalfSpan+Apron&&std::abs(p.z)<HalfWidth;}
inline bool Contains(Layer layer,UV p){
    return layer==Layer::Cut?InCut(p):layer==Layer::Deck?OnDeck(p):!InCut(p)&&!OnDeck(p);
}
inline double Drop(UV p){
    const double side=std::clamp((HalfSpan-std::abs(p.x))/6.,0.,1.);
    const double end=std::clamp((HalfLength-std::abs(p.z))/19.,0.,1.);
    // Keep the driveable bottom level and ease into each access ramp.
    return Depth*side*end*end*(3.-2.*end);
}
inline Layer Resolve(UV p,double aboveRim,Layer previous=Layer::Planet){
    if(OnDeck(p)){
        if(!InCut(p))return Layer::Deck;
        // Enter the lower passage from the trench, even at a chart boundary.
        if(previous==Layer::Cut)return Layer::Cut;
        if(previous==Layer::Deck||aboveRim>=-.65)return Layer::Deck;
    }
    return InCut(p)?Layer::Cut:Layer::Planet;
}
inline double Dot(WorldPoint a,WorldPoint b){return a.x*b.x+a.y*b.y+a.z*b.z;}
inline WorldPoint Unit(WorldPoint a){return a*(1./a.Length());}
struct Frame {
    WorldPoint up,east,north;
    explicit Frame(const Planet& body){
        const auto c=body.center;
        up=Unit({ReceptionGrid::Anchor(c.x)+84.-c.x,Planet::Radius,ReceptionGrid::Anchor(c.z)+76.-c.z});
        east=Unit({up.y,-up.x,0.});
        north={east.y*up.z,east.z*up.x-east.x*up.z,east.x*up.y-east.y*up.x};
    }
    WorldPoint Point(double x,double z)const{return Unit(up*Planet::Radius+east*x+north*z)*Planet::Radius;}
    UV Local(WorldPoint relative)const{
        const double scale=Planet::Radius/Dot(up,relative);
        return {Dot(relative,east)*scale,Dot(relative,north)*scale};
    }
    bool Nearby(WorldPoint relative)const{
        const auto d=relative-up*Planet::Radius;
        return std::abs(d.x)<45.&&std::abs(d.z)<45.&&d.y>-1000.;
    }
};
inline bool ClearPlant(const Planet& body,WorldPoint relative){
    if(!enabled||relative.y<0.)return false;
    const double x=relative.x+body.center.x-ReceptionGrid::Anchor(body.center.x);
    const double z=relative.z+body.center.z-ReceptionGrid::Anchor(body.center.z);
    return x>45.&&x<129.&&z>34.&&z<127.;
}
}
