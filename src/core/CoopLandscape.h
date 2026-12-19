#pragma once
#include "EarthAtlas.h"
#include <vector>

namespace OASIS::Playfield {
// Session constant. Set before any terrain, bake or population jobs.
inline bool enabled=false,roadTrees=true;
inline constexpr double road=-86.,halfRoad=4.5,spawnX=74.,spawnZ=2.;
inline constexpr double houseX=93.,houseZ=-102.,shedX=65.,shedZ=-36.;
inline constexpr double parkX=121.,parkZ=-40.;
inline WorldPoint Centre(){
    static const auto centre=[]{
        const auto d=EarthGeo::Direction(45.51345,-73.5700);
        const auto snap=[&](double v){return std::round((Planet::Radius*v/d.y+Planet::Radius)/32.)*32.-Planet::Radius;};
        WorldPoint p{snap(d.x),Planet::Radius,snap(d.z)};
        return p*(Planet::Radius/p.Length());
    }();
    return centre;
}
inline WorldPoint Up(){return Centre()*(1./Planet::Radius);}
inline WorldPoint East(){const auto u=Up();WorldPoint v{u.y,-u.x,0};return v*(1./v.Length());}
inline WorldPoint North(){
    const auto e=East(),u=Up();
    return {e.y*u.z-e.z*u.y,e.z*u.x-e.x*u.z,e.x*u.y-e.y*u.x};
}
struct XY {double x,z;};
inline XY Local(WorldPoint r){return {EarthGeo::Dot(r,East()),EarthGeo::Dot(r,North())};}
inline WorldPoint Point(double x,double z){
    const auto p=Centre()+East()*x+North()*z;
    return p*(Planet::Radius/p.Length());
}
inline bool Near(WorldPoint r,double margin=0.){
    const auto d=r-Centre();
    return std::abs(d.x-56.)<220.+margin&&std::abs(d.z-60.)<218.+margin&&std::abs(d.y)<1000.;
}
inline double Smooth(double v){v=std::clamp(v,0.,1.);return v*v*(3.-2.*v);}
inline double Band(double d,double width,double fade){return Smooth((width+fade-std::abs(d))/fade);}
inline double Segment(double x,double z,double a,double b,double c,double d){
    const double dx=c-a,dz=d-b;
    const auto t=std::clamp(((x-a)*dx+(z-b)*dz)/(dx*dx+dz*dz),0.,1.);
    return std::hypot(x-a-dx*t,z-b-dz*t);
}
struct Tracks {
    double mud=1.e6,sand=1.e6,berm{},jump{},path=1.e6;
    explicit Tracks(XY p){
        const auto [x,z]=p;
        // Two circles joined by their two internal common tangents. The
        // central X stays level, with banking confined to the outside arcs.
        constexpr double h=54.,r=37.;
        const double a=h-r*r/h,b=std::sqrt(r*r-(h-a)*(h-a));
        const double u=std::abs(x+25.),v=std::abs(z-134.);
        const double radial=std::hypot(u-h,v)-r;
        const bool arc=(u-h)*b+v*(h-a)>=0.;
        mud=arc?std::abs(radial):Segment(u,v,0.,0.,a,b);
        if(arc)berm=1.65*Smooth((u-a+4.)/16.)*Smooth((radial+3.)/11.)*Band(radial,8.,7.);
        // An invertible bend of a closed oval. Each jump spans its lane.
        const double dz=z-135.,dx=x-139.-12.*std::sin(dz*.072)-5.*std::sin(dz*.144);
        sand=(std::hypot(dx/53.,dz/78.)-1.)*59.;
        if(std::abs(sand)<10.){
            const auto mound=[](double q,double radius){return Band(q,1.,radius);};
            jump=Band(sand,4.,6.)*(dx<0.?1.55*mound(dz+23.,9.)+.92*mound(dz-9.,7.) :
                 2.30*mound(dz-24.,12.)+1.24*mound(dz+19.,8.)+.8*mound(dz+42.,6.));
        }
        path=std::min({Segment(x,z,spawnX,spawnZ,25.,99.),Segment(x,z,spawnX,spawnZ,138.,57.),
                       Segment(x,z,spawnX,spawnZ,76.,road),Segment(x,z,spawnX,spawnZ,36.,0.)});
    }
};
enum class Cover { Grass, Turf, Mud, Sand, Trail, Asphalt };
inline bool Pad(XY p){
    // Municipal work lane, including the removable subgrade under the pit.
    if(p.x> -2.&&p.x<16.&&p.z> -36.&&p.z< -10.)return true;
    // Keep the stocks and the recessed basin on their original firm base.
    return (std::abs(p.x)<42.&&std::abs(p.z)<42.)&&
        (std::abs(p.x)>30.||std::abs(p.z)>30.||(std::abs(p.x)<6.&&std::abs(p.z)<6.));
}
inline bool Park(XY p){return std::hypot((p.x-parkX)/38.,(p.z-parkZ)/31.)<1.;}
inline bool Clearing(XY p){return p.x> -61.&&p.x<175.&&p.z> -128.&&p.z<65.;}
inline Cover Kind(XY p){
    if(std::abs(p.z-road)<halfRoad||Pad(p))return Cover::Asphalt;
    if(Park(p))return Cover::Grass;
    const Tracks t(p);
    if(t.mud<=7.5)return Cover::Mud;
    if(std::abs(t.sand)<4.6)return Cover::Sand;
    if(t.path<3.8)return Cover::Trail;
    if(t.mud<17.||std::abs(t.sand)<11.)return Cover::Turf;
    const double wet=std::sin(p.x*.074+p.z*.061)+std::sin(p.z*.112-p.x*.028);
    return wet>1.33?Cover::Mud:wet>-.6?Cover::Turf:Cover::Grass;
}
inline double Grade(XY p,double original){
    const auto [x,z]=p;
    const Tracks t(p);
    const double course=std::max(Band(t.mud,14.,24.),Band(t.sand,12.,24.));
    double y=std::lerp(original,44.,course)+t.berm+t.jump;
    // A shared grade for sidewalks, the entry and the two buildings.
    const double street=Band(z-road,30.,20.)*Band(x-99.,38.,32.);
    const double shed=Band(x-shedX,8.,13.)*Band(z-shedZ,8.,13.);
    return std::lerp(std::lerp(y,41.8,street),43.,shed);
}
inline bool Split(WorldPoint r,double edge){
    if(!enabled||!Near(r,70.)||edge<2.1)return false;
    const auto p=Local(r);
    const double margin=edge*.65;
    if(std::abs(p.x-91.)<49.+margin&&std::abs(p.z+71.)<49.+margin)return true;
    const Tracks t(p);
    return t.mud<15.+margin||std::abs(t.sand)<12.+margin||
        (edge>4.&&std::abs(p.x-50.)<175.+margin&&std::abs(p.z-82.)<145.+margin);
}

// Subdivide the actual terrain triangles, preserving winding and interpolated
// heights on the shared edge. A zero class uses the natural biome.
template<class Emit> void RoadPaint(WorldPoint center,WorldPoint a,WorldPoint b,WorldPoint c,Emit emit){
    const auto north=North();
    const auto distance=[&](WorldPoint p){return EarthGeo::Dot(north,p-center)-road;};
    const double da=distance(a),db=distance(b),dc=distance(c);
    if(std::min({da,db,dc})>=halfRoad||std::max({da,db,dc})<= -halfRoad||
       ActiveEarthAtlas->At((a+b+c)*(1./3.)-center).Water()){
        emit(a,b,c,0.f);return;
    }
    std::vector<WorldPoint> rest{a,b,c},low,high;
    const auto fan=[&](const auto& poly,float kind){
        for(size_t i=2;i<poly.size();++i)emit(poly[0],poly[i-1],poly[i],kind);
    };
    const auto stripe=[&](double limit,float kind){
        if(rest.empty())return;
        low.clear();high.clear();
        auto u=rest.back();double du=distance(u)-limit;
        for(auto v:rest){
            const double dv=distance(v)-limit;
            if((du<0.&&dv>0.)||(du>0.&&dv<0.)){
                auto hit=u+(v-u)*(du/(du-dv));low.push_back(hit);high.push_back(hit);
            }
            if(dv<=0.)low.push_back(v);
            if(dv>=0.)high.push_back(v);
            u=v;du=dv;
        }
        fan(low,kind);rest.swap(high);
    };
    stripe(-halfRoad,0);stripe(-4.15,23);stripe(-4.03,25);
    stripe(-.085,23);stripe(.085,24);stripe(4.03,23);stripe(4.15,25);
    stripe(halfRoad,23);fan(rest,0.f);
}

// Entry is on the north face. The stair has two open landings and a
// continuous walk plane under the visual treads. Offsets relative to the slab.
inline constexpr double storey=3.24;
inline bool Interior(XY p){return std::abs(p.x)<6.&&std::abs(p.z)<5.;}
inline bool Walk(XY from,XY to,double& height){
    const bool was=Interior(from),inside=Interior(to);
    if(was!=inside){
        if(std::abs(to.x)>.99||std::min(from.z,to.z)<4.4||height>.01)return false;
    }
    if(!inside){height=0.;return true;}
    if(std::abs(to.x)>5.72||to.z< -4.72||(to.z>4.72&&std::abs(to.x)>.99))return false;
    const bool flight=to.x>4.&&std::abs(to.z)<3.;
    const double next=flight?storey*(3.-to.z)/6.:height>storey*.5?storey:0.;
    if(std::abs(next-height)>.19)return false;
    height=next;
    return true;
}
}
