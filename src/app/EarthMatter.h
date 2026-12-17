#pragma once
#include "SoilPatch.h"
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
    static Material RecipeAt(WorldPoint relative,const EarthAtlas& atlas){
        const auto geo=atlas.At(relative);
        const auto zone=atlas.MontrealZone(relative);
        if((zone&7u)>=1u&&(zone&7u)<=4u){
            const auto d=relative*(Planet::Radius/relative.Length());
            // Roads are firm even in the shore bands or in Mont Royal park.
            if(ActiveEarthRoadMask&&ActiveEarthRoadMask->At(d.x,d.z))return Material::Asphalt;
            switch(zone&7u){
                case 1:return Material::GrassFatal;
                case 2:return Material::GrassMud;
                case 3:return Material::GrassSand;
            }
            if(zone&8u){
                const auto n=Matter::FieldNoise(d.x,d.z,85.,666u),mineral=Matter::FieldNoise(d.x,d.z,120.,1994u);
                if(geo.height>185.f&&n>.45)return Material::SnowGrass;
                if(atlas.MontrealSlope(relative)>.13&&mineral>.50)return Material::Gravel;
                if(n<.33)return Material::Mud;
                if(mineral>.72)return Material::Sand;
            }
            return Material::Grass;
        }
        return Recipe(geo);
    }
    explicit EarthMatter(const EarthAtlas& atlas){
        for(unsigned face=0;face<pages_.size();++face){
            auto patch=std::make_unique<Matter::SoilPatch>(Cell,Width,.01,Width);
            patch->ConfigureProceduralField([&atlas,face](int64_t x,int64_t z)noexcept{
                const auto d=Direction(face,(x+.5)*2.-Planet::Radius,(z+.5)*2.-Planet::Radius);
                return RecipeAt(d,atlas);
            });
            pages_[face]=std::move(patch);
        }
    }
    static bool Technical(WorldPoint relative,const EarthAtlas& atlas){
        if(atlas.MontrealIsland(relative)){const auto r=RecipeAt(relative,atlas);return r!=Material::Grass&&r!=Material::Asphalt;}
        const auto g=atlas.At(relative);
        return !g.Water()&&(g.Desert()||g.Ice()||g.biome==11);
    }
    const Matter::SoilPatch& Patch(unsigned face)const{return *pages_.at(face);}
    Matter::SoilPatch& Patch(unsigned face){return *pages_.at(face);}
    unsigned SurfaceKind(WorldPoint p)const{const auto a=Locate(p);return Patch(a.face).SurfaceKind(a.cell);}
    Matter::SoilColumn Column(WorldPoint p)const{const auto a=Locate(p);return Patch(a.face).Read(a.cell);}
};
inline std::unique_ptr<EarthMatter> ActiveEarthMatter;
// Keep the physical virgin surface authoritative for sand/snow. Other climate
// classes retain their geographic colouring and vegetation identity.
inline float EarthTerrainClass(WorldPoint relative){
    const auto geo=ActiveEarthAtlas->At(relative);
    if(geo.Water())return float(geo.biome)+1.f;
    if(ActiveEarthAtlas->MontrealIsland(relative)){
        switch(EarthMatter::RecipeAt(relative,*ActiveEarthAtlas)){
            case Matter::FieldMaterial::Gravel:return 19.f;
            case Matter::FieldMaterial::Sand:return 20.f;
            case Matter::FieldMaterial::Mud:return 21.f;
            case Matter::FieldMaterial::SnowGrass:return 22.f;
            default:return 18.f;
        }
    }
    const auto kind=ActiveEarthMatter->SurfaceKind(relative);
    if(kind==5u)return 14.f; // real sand column
    if(kind==8u)return 16.f; // real snow top layer
    return float(geo.biome)+1.f;
}
}
