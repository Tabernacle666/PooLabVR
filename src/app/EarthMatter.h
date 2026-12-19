#pragma once
#include "SoilPatch.h"
#include "../core/CoopLandscape.h"
#include "../core/EarthAtlas.h"
#include "../core/EarthRoadMask.h"
#include <array>
#include <memory>
namespace OASIS {
// Canonical home of the planet's virgin technical soil. The six charts are
// material addresses, not GPU allocations. A patch does not allocate a dense
// field: all columns use the validated CAPACITES field recipes on first read.
// Interaction producers must still publish a local metric tangent mesh when
// modifying the soil; the 50 m planetary support triangles are the macro LOD.
class EarthMatter {
    using Material=Matter::FieldMaterial;
    static constexpr double Side=2.*Planet::Radius;
    static constexpr double Cell=.1;
    static constexpr int64_t Width=int64_t(Side/Cell);
    std::array<std::unique_ptr<Matter::SoilPatch>,6> pages_;
    static unsigned Axis(WorldPoint p){return std::abs(p.x)>=std::abs(p.y)&&std::abs(p.x)>=std::abs(p.z)?0:std::abs(p.y)>=std::abs(p.z)?1:2;}
    static double Coord(WorldPoint p,unsigned a){return a==0?p.x:a==1?p.y:p.z;}
    static void Set(WorldPoint& p,unsigned a,double v){if(a==0)p.x=v;else if(a==1)p.y=v;else p.z=v;}
    static WorldPoint Direction(unsigned face,double u,double v){
        const unsigned axis=face/2;const double sign=face%2?-1.:1.;WorldPoint d{};
        Set(d,axis,sign*Planet::Radius);Set(d,(axis+1)%3,u);Set(d,(axis+2)%3,v);
        return d*(Planet::Radius/d.Length());
    }
public:
    struct Address {unsigned face;Matter::SoilCellKey cell;};
    static Address Locate(WorldPoint p){
        const auto a=Axis(p);const double k=Coord(p,a);const double scale=Planet::Radius/std::abs(k);
        const auto index=[](double v){return std::clamp<int64_t>(int64_t(std::floor((v+Planet::Radius)/Cell)),0,Width-1);};
        return {2*a+unsigned(k<0),{index(Coord(p,(a+1)%3)*scale),index(Coord(p,(a+2)%3)*scale)}};
    }
    static Material Recipe(EarthSample geo){
        if(geo.Water())return Material::Water;
        if(geo.Ice())return Material::PlanetSnow;
        if(geo.Desert())return Material::PlanetSand;
        if(geo.biome==9||geo.biome==14)return Material::Marsh;
        if(geo.biome==6||geo.biome==11)return Material::Moss;
        if(geo.biome==10||geo.biome==12)return Material::Dry;
        return Material::Grass;
    }
    // Same 32-bit value noise as EarthPigment in earth_soil.hlsli. Sample
    // only at recipe creation, never per wheel or per frame.
    static double MarshWeight(double x,double z){
        const auto octave=[&](double scale){
            const double u=x/scale,v=z/scale;
            const auto a=int32_t(std::floor(u)),b=int32_t(std::floor(v));
            const auto corner=[](int32_t i,int32_t j){
                uint32_t h=uint32_t(i)*0x9e3779b9u^uint32_t(j)*0x85ebca6bu;
                h^=h>>16;h*=0x7feb352du;h^=h>>15;h*=0x846ca68bu;h^=h>>16;
                return double(h&65535u)/65535.;
            };
            const auto fade=[](double f){return f*f*(3.-2.*f);};
            const double t=fade(u-a);
            return std::lerp(std::lerp(corner(a,b),corner(a+1,b),t),
                             std::lerp(corner(a,b+1),corner(a+1,b+1),t),fade(v-b));
        };
        return .68*octave(105.)+.32*octave(32.);
    }
    static Material RecipeAt(WorldPoint relative,const EarthAtlas& atlas){
        const auto geo=atlas.At(relative);
        if(Playfield::enabled&&!geo.Water()){
            const auto p=Playfield::Local(relative);
            if(std::abs(p.z-Playfield::road)<Playfield::halfRoad)return Material::Asphalt;
            if(Playfield::Near(relative)){
                using C=Playfield::Cover;
                switch(Playfield::Kind(p)){
                    case C::Asphalt:return Material::Asphalt;
                    case C::Mud:return Material::PlanetMarsh;
                    case C::Sand:return Material::PlanetSand;
                    case C::Trail:return Material::Dry;
                    case C::Turf:return Material::GrassFatal;
                    default:return Material::Grass;
                }
            }
            if(geo.biome==EarthSample::MontrealMud)return Material::Grass;
        }
        if(geo.biome==EarthSample::MontrealMud){
            const auto d=relative*(Planet::Radius/relative.Length());
            return MarshWeight(d.x,d.z)>.56?Material::PlanetMarsh:Material::PlanetMud;
        }
        return Recipe(geo);
    }
    explicit EarthMatter(const EarthAtlas& atlas){
        for(unsigned face=0;face<pages_.size();++face){
            auto patch=std::make_unique<Matter::SoilPatch>(Cell,Width,.01,Width);
            patch->ConfigureProceduralField([&atlas,face](int64_t x,int64_t z)noexcept{
                const auto d=Direction(face,(x+.5)*2.-Planet::Radius,(z+.5)*2.-Planet::Radius);
                return RecipeAt(d,atlas);
            },true);
            pages_[face]=std::move(patch);
        }
    }
    static bool Technical(WorldPoint relative,const EarthAtlas& atlas){
        return !atlas.At(relative).Water();
    }
    const Matter::SoilPatch& Patch(unsigned face)const{return *pages_.at(face);}
    Matter::SoilPatch& Patch(unsigned face){return *pages_.at(face);}
    unsigned SurfaceKind(WorldPoint p)const{const auto a=Locate(p);return Patch(a.face).SurfaceKind(a.cell);}
    Matter::SoilColumn Column(WorldPoint p)const{const auto a=Locate(p);return Patch(a.face).Read(a.cell);}
};
inline std::unique_ptr<EarthMatter> ActiveEarthMatter;
// Ground037 repeats every 2.1 m. Keep the fractional part in double until
// subtracting the same whole repeats for the entire batch. Taking fract()
// per vertex would alias every triangle spanning more than one repeat.
inline std::array<float,2> EarthGroundUV(WorldPoint p,WorldPoint anchor,float biome){
    // EarthBarrenColor computes broad non-periodic pigment in world XZ.
    if(biome==14.f||biome==16.f||biome==20.f||biome==22.f||biome==26.f)
        return {float(p.x/2.1),float(p.z/2.1)};
    const auto uv=[](double x,double origin){return float((x-2.1*std::round(origin/2.1))/2.1);};
    const double x=std::abs(anchor.x),y=std::abs(anchor.y),z=std::abs(anchor.z);
    if(y>=x&&y>=z)return {uv(p.x,anchor.x),uv(p.z,anchor.z)};
    if(x>=z)return {uv(p.y,anchor.y),uv(p.z,anchor.z)};
    return {uv(p.x,anchor.x),uv(p.y,anchor.y)};
}
// Keep the physical virgin surface authoritative for sand/snow. Other climate
// classes retain their geographic colouring and vegetation identity.
inline float EarthTerrainClass(WorldPoint relative){
    const auto geo=ActiveEarthAtlas->At(relative);
    if(geo.Water())return float(geo.biome)+1.f;
    if(Playfield::enabled){
        if(Playfield::Near(relative)){
            using C=Playfield::Cover;
            switch(Playfield::Kind(Playfield::Local(relative))){
                case C::Asphalt:return 23.f;
                case C::Mud:return 21.f;
                case C::Sand:return 14.f;
                case C::Trail:return 11.f;
                default:return 5.f;
            }
        }
        if(geo.biome==EarthSample::MontrealMud)return 5.f;
    }
    if(geo.biome==EarthSample::MontrealMud)return 26.f;
    if(geo.Desert())return 14.f; // virgin planetary sand recipe
    if(geo.Ice())return 16.f; // virgin planetary snow recipe
    return float(geo.biome)+1.f;
}
}
