#pragma once
#include "../core/PlanetReception.h"

namespace OASIS::BridgeTrial {
// A local metric chart in the existing urban block. All distances in metres.
// Each pair of levels shares its metric frame, but never its soil columns.
enum class Layer : unsigned char { Planet, Cut, Deck, Tunnel, Hill, WestCut, Fill, EastCut, Route };
// The itinerant deck/bore uses the same cube address as the native terrain.
// Only the stationary laboratory has a special local frame.
constexpr bool Geographic(Layer l){return l==Layer::Planet||l==Layer::Route;}
inline bool enabled=false;
constexpr int Module=4,Modules=6;
constexpr double HalfSpan=Module*Modules*.5,HalfWidth=4.,HalfLength=28.,Depth=5.;
constexpr double Apron=4.,QuadZ=-4.,EyeZ=QuadZ-1.45;
constexpr double RoadLength=30.,RoadWidth=6.,Portal=20.,SlopeEnd=30.,Crown=8.6;
constexpr double TunnelOffset=HalfSpan+Apron+RoadLength;
constexpr bool Extension(Layer l){return l==Layer::Tunnel||l==Layer::Hill;}
static_assert(HalfSpan+Apron<=30. && HalfLength<=30. && RoadLength<=30. && SlopeEnd<=30.);
struct UV {double x,z;};
// Stations start at the end of the tunnel approach. These three charts
// share a longitudinal profile, including the two joins at 56 and 112 m.
constexpr Layer RoadCharts[]{Layer::WestCut,Layer::Fill,Layer::EastCut};
constexpr double Start=TunnelOffset+RoadLength,Length=168.,HalfSection=28.,Bank=16.;
constexpr double TruckS=8.,TruckZ=-1.85,LoaderS=84.,LoaderZ=-5.45;
constexpr double DriverS=TruckS-1.413,DriverZ=TruckZ+1.66;
constexpr bool Road(Layer l){return l>=Layer::WestCut&&l<=Layer::EastCut;}
constexpr double Station(Layer l,double x){return x+HalfSection*(1.+2.*(int(l)-int(Layer::WestCut)));}
constexpr double LocalX(Layer l,double station){return station-Station(l,0.);}
constexpr double Offset(Layer l){return Road(l)?Start+Station(l,0.):Extension(l)?TunnelOffset:0.;}
// Half extents of the physical surfaces. All edges coincide with 2 m leaf boundaries.
constexpr UV Bounds(Layer l){
    switch(l){
    case Layer::Cut:return {HalfSpan,HalfLength};
    case Layer::Deck:return {HalfSpan+Apron,HalfWidth};
    case Layer::Tunnel:return {RoadLength,RoadWidth};
    case Layer::Hill:return {Portal,SlopeEnd};
    case Layer::WestCut:case Layer::Fill:case Layer::EastCut:return {HalfSection,Bank};
    default:return {};
    }
}
inline bool Inside(Layer l,UV p){
    const auto b=Bounds(l);
    return std::abs(p.x)<b.x&&std::abs(p.z)<b.z;
}
inline double Ease(double v){
    v=std::clamp(v,0.,1.);
    return v*v*(3.-2.*v);
}
// A level meadow for the shared 10 m grass stands. The outer slopes
// roll down to the original elevation on either side of the road.
inline double Rise(UV p){
    const double x=std::abs(p.x),z=std::abs(p.z);
    const double side=Ease((z-15.)/(SlopeEnd-15.));
    const double shoulder=Ease((x-15.)/(Portal-15.))*Ease((z-RoadWidth)/6.);
    const double relief=side*(1.-side)*(1.7*std::sin(.33*p.x+.2*p.z)+.9*std::sin(.57*p.x-.44*p.z));
    return (Crown*(1.-side)+relief)*(1.-shoulder);
}
inline bool Meadow(UV p){
    // Only whole native 10 m stands on the meadow, never across a portal.
    return std::abs(p.x)<=10.001&&std::abs(p.z)<=10.001;
}
inline constexpr UV Grove[]{
    {-13.,-10.},{-6.,-14.},{7.,-12.},{13.,-7.},{-9.,-4.},{6.,2.},
    {-13.,5.},{-5.,9.},{11.,10.},{4.,15.},{-8.,18.},{8.,-19.}
};
inline bool Sand(UV p){
    return std::sin(.39*p.x+.14*p.z)+.82*std::cos(.38*p.z-.08*p.x)+.31*std::sin(.68*p.z+.54*p.x)>.08;
}
inline Layer TunnelLayer(UV p,double height,Layer previous=Layer::Planet){
    if(!Inside(Layer::Hill,p))return Inside(Layer::Tunnel,p)?Layer::Tunnel:Layer::Planet;
    if(!Inside(Layer::Tunnel,p))return Layer::Hill;
    if(previous==Layer::Hill||previous==Layer::Tunnel)return previous;
    return height>Rise(p)-1.5?Layer::Hill:Layer::Tunnel;
}
// A low-cost elliptical liner. Keep orbit cameras inside its clear
// opening even when the operator looks sideways or steeply down.
constexpr double BoreRadius=5.2,Spring=3.3,ArchRise=3.25;
inline double OrbitRange(UV pivot,UV along,double up,double distance){
    if(std::abs(pivot.x)>Portal+distance+1.||std::abs(pivot.z)>RoadWidth)return distance;
    const auto clear=[&](double t){
        const double z=(pivot.z+t*along.z)/(BoreRadius-.4);
        const double y=std::max(0.,1.45+t*up-Spring)/(ArchRise-.4);
        return y*y+z*z<1.;
    };
    if(clear(distance))return distance;
    double a=0.,b=distance;
    for(int i=0;i<10;++i){
        const double t=(a+b)*.5;
        if(clear(t))a=t;else b=t;
    }
    if(std::abs(pivot.x+a*along.x)>Portal+.8&&pivot.x*along.x>=0.)return distance;
    return std::max(.35,a);
}
inline bool InCut(UV p){return std::abs(p.x)<HalfSpan&&std::abs(p.z)<HalfLength;}
inline bool OnDeck(UV p){return std::abs(p.x)<HalfSpan+Apron&&std::abs(p.z)<HalfWidth;}
inline bool Contains(Layer layer,UV p){
    return layer==Layer::Planet?!InCut(p)&&!OnDeck(p):Inside(layer,p);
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
    explicit Frame(const Planet& body,Layer layer=Layer::Planet){
        const auto c=body.center;
        up=Unit({ReceptionGrid::Anchor(c.x)+84.-c.x,Planet::Radius,ReceptionGrid::Anchor(c.z)+76.-c.z});
        if(Offset(layer)!=0.)up=Unit(up*Planet::Radius+Unit({up.y,-up.x,0.})*Offset(layer));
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
inline Layer RoadAt(UV p){
    const double s=p.x-Start;
    if(s<0.||s>=Length||std::abs(p.z)>=Bank)return Layer::Planet;
    return RoadCharts[int(s/(2.*HalfSection))];
}
// The road is level through two spurs and a saddle. Clip the high side
// against the batter; fill only the deficit below the formation.
struct Section {
    double ground{},fill{},water{};
    bool rock{},paved{};
};
inline double Valley(double s){return 2.35*Ease((25.-std::abs(s-84.))/14.);}
inline double Aggregate(double s,double z){
    const double shoulder=z<0.?5.+2.2*Ease((21.-std::abs(s-84.))/10.):5.;
    return std::max(0.,Valley(s)-.56*std::max(0.,std::abs(z)-shoulder));
}
inline Section Profile(double s,double z){
    const double edge=Ease((Bank-std::abs(z))/4.);
    const auto spur=[&](double center,double width,double height){
        const double axis=(s-center+.26*(z+6.))/width;
        const double side=(z+7.)/13.;
        return height*Ease(1.-axis*axis-side*side);
    };
    const double raw=std::max(spur(33.,21.,10.8),spur(135.,24.,14.6))*edge-Valley(s)*edge;
    const double face=-z-5.65+.27*std::sin(s*.72)+.10*std::sin(s*3.7+z);
    const double limit=std::max(0.,face)*(3.85+.32*std::sin(s*1.41+z*2.3));
    // Left bank and riverbed blend back to the native ground at the boundary.
    const double bed=-4.25*Ease((z-5.4)/5.6)*Ease((Bank-z)/2.4)*
        Ease((s-1.)/12.)*Ease((Length-s-1.)/12.);
    const double ground=std::min({raw,limit,bed<0.?bed:100.});
    const double fill=Aggregate(s,z);
    return {ground,fill,bed< -2.95?std::max(0.,-2.95-ground-fill):0.,
        raw>limit+.01&&z< -4.8,std::abs(z)<3.7&&(s<56.||s>=112.)};
}
inline bool ClearPlant(const Planet& body,WorldPoint relative){
    if(!enabled||relative.y<0.)return false;
    const double x=relative.x+body.center.x-ReceptionGrid::Anchor(body.center.x);
    const double z=relative.z+body.center.z-ReceptionGrid::Anchor(body.center.z);
    return (x>157.&&x<331.&&z>57.&&z<95.)||(x>45.&&x<129.&&z>34.&&z<127.)||(x>99.&&x<162.&&z>41.&&z<111.);
}
}
