#pragma once
#include "CanadaRoute.h"
#include "UrbanPavement.h"
#include "SoilPatch.h"
#include "../core/EarthAtlas.h"
#include "../core/EarthRoadMask.h"
#include <array>
#include <memory>
namespace OASIS {
inline Matter::FieldMaterial RoadRecipe(){
    using F=Canada::Finish;
    using M=Matter::FieldMaterial;
    switch(Canada::finish.load()){
        case F::Gravel:return M::Gravel;
        case F::Snow:return M::PlanetSnow;
        case F::Sand:return M::PlanetSand;
        default:return M::Asphalt;
    }
}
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
        if(geo.Lake())return geo.waterDepth<1.5f?Material::Strand:Material::PlanetMud;
        switch(geo.Bed()){
        case EarthBed::Strand:return Material::Strand;
        case EarthBed::Scree:return Material::Scree;
        case EarthBed::Outcrop:return Material::Outcrop;
        case EarthBed::Eau:return Material::Water;
        case EarthBed::Neige:return Material::PlanetSnow;
        case EarthBed::Sable:return Material::PlanetSand;
        case EarthBed::BoueAmusante:return Material::PlanetMud;
        case EarthBed::BoueFatale:return Material::PlanetMarsh;
        case EarthBed::Mousse:return Material::Moss;
        case EarthBed::Herbe:return Material::Grass;
        case EarthBed::Terre:return Material::Dry;
        }
        return Material::Dry;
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
        return RecipeAt(relative,atlas,Canada::At(relative));
    }
    static Material RecipeAt(WorldPoint relative,const EarthAtlas& atlas,const Canada::Site& road){
        // Resolve the atlas lazily. A formed carriageway supplies its own
        // material, while the ground under a bridge still needs the survey.
        return ResolveRecipe(relative,road,[&]{return atlas.At(relative);});
    }
    static Material RecipeAt(WorldPoint relative,EarthSample geo){
        return ResolveRecipe(relative,Canada::At(relative),[&]{return geo;});
    }
    template<class Sample> static Material ResolveRecipe(WorldPoint relative,const Canada::Site& road,Sample sample){
        const Planet body{};
        if(road.ChristmasLot())return Material::PlanetSnow;
        switch(Pavement::At(body.center+relative,body)){
        case Pavement::Bed::Asphalt:case Pavement::Bed::Curb:case Pavement::Bed::Concrete:return Material::Asphalt;
        case Pavement::Bed::Gravel:return Material::Scree;
        case Pavement::Bed::Earth:return Material::Dry;
        case Pavement::Bed::Grass:return Material::Grass;
        default:break;
        }
        if(Canada::Formed(road)){
            if(road.Structure()&&road.Distance()<road.width+15.){
                const auto geo=sample();
                if(road.bridge)return geo.Water()||MarineSurvey::seabed(geo)?Recipe(geo):Material::PlanetMud;
                return Recipe(geo);
            }
            if(road.Carriageway())return RoadRecipe();
            if(road.parking)return Material::Asphalt;
            const auto section=Canada::Terrain(road);
            if(section.rock)return Material::Outcrop;
            if(section.gravel>0.)return Material::Dry;
        }
        if(road.Paved()||road.bay==Canada::Bay::Clear)return Material::Asphalt;
        if(road.bay==Canada::Bay::Rock)return Material::Outcrop;
        if(road.bay==Canada::Bay::Gravel)return Material::Scree;
        if(road.bay==Canada::Bay::Sand)return Material::Strand;
        if(road.Snow())return Material::PlanetSnow;
        const auto geo=sample();
        if(road.Verge()&&!geo.Water()&&!MarineSurvey::seabed(geo))return road.Habitat()==Canada::Zone::Muskeg?Material::PlanetMarsh:Material::Grass;
        if(Lamar::population&&geo.land==EarthCover::Open){
            static const LamarValley valley;
            if((relative-valley.up*Planet::Radius).Length()<30000.){
                const auto q=valley.Local(relative);
                if(std::abs(q.x)<26000.&&q.z> -15.&&q.z<Lamar::width+15.)
                    return Material::GrassMud;
            }
        }
        if(geo.biome==EarthSample::MontrealMud){
            const auto d=relative*(Planet::Radius/relative.Length());
            return MarshWeight(d.x,d.z)>.56?Material::PlanetMarsh:Material::PlanetMud;
        }
        return Recipe(geo);
    }
    // The chart and the planetary address space share one monotone clock.
    // A distant tract needs no edited columns, ticking or history replay.
    struct Passage {
        LamarValley valley;
        double seconds{};
        unsigned count{};
        double Work(WorldPoint relative)const{
            if(!count||seconds<=0.)return 0.;
            const auto q=valley.Local(relative);
            if(std::abs(q.x)>26000.)return 0.;
            return Lamar::PrairieAt(float(q.x),float(q.z),float(seconds),float(count)).work;
        }
    };
    std::shared_ptr<Passage> passage=std::make_shared<Passage>();
    explicit EarthMatter(const EarthAtlas& atlas){
        for(unsigned face=0;face<pages_.size();++face){
            auto patch=std::make_unique<Matter::SoilPatch>(Cell,Width,.01,Width);
            patch->ConfigureProceduralField([&atlas,face](int64_t x,int64_t z)noexcept{
                const auto d=Direction(face,(x+.5)*2.-Planet::Radius,(z+.5)*2.-Planet::Radius);
                return RecipeAt(d,atlas);
            },true);
            if(Axis(SweniFrame().up)==face/2u)
                patch->SetMarshDepth([face](Matter::SoilCellKey k){
                    const auto r=Direction(face,(k.x+.5)*Cell-Planet::Radius,(k.y+.5)*Cell-Planet::Radius);
                    if(SweniFrame().contains(r)){
                        const auto p=SweniFrame().local(r);
                        if(p.norm()<80.)return Sweni::mud(p);
                    }
                    return .60;
                });
            if(Lamar::population&&Locate(passage->valley.up).face==face)
                patch->SetTraffic([face,traffic=passage](Matter::SoilCellKey k){
                    return traffic->Work(Direction(face,(k.x+.5)*Cell-Planet::Radius,(k.y+.5)*Cell-Planet::Radius));
                });
            pages_[face]=std::move(patch);
        }
    }
    static bool Technical(WorldPoint relative,const EarthAtlas&){
        // Every atlas biome now has physical support, including lakes and sea.
        return EarthGeo::Dot(relative,relative)>0.;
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
    if(biome==26.f+float(EarthCover::QuarryRock)||biome==26.f+float(EarthCover::QuarrySand)||
       biome==26.f+float(EarthCover::TimberYard)||(biome>=43.f&&biome<=45.f)||biome==20.f||biome==22.f||(biome>=23.f&&biome<=26.f)||
       (biome>=1.f&&biome<=17.f&&(EarthBiomes[unsigned(biome)-1].bed==EarthBed::Sable||
                                   EarthBiomes[unsigned(biome)-1].bed==EarthBed::Neige)))
        return {float(p.x/2.1),float(p.z/2.1)};
    const auto uv=[](double x,double origin){return float((x-2.1*std::round(origin/2.1))/2.1);};
    const double x=std::abs(anchor.x),y=std::abs(anchor.y),z=std::abs(anchor.z);
    if(y>=x&&y>=z)return {uv(p.x,anchor.x),uv(p.z,anchor.z)};
    if(x>=z)return {uv(p.y,anchor.y),uv(p.z,anchor.z)};
    return {uv(p.x,anchor.x),uv(p.y,anchor.y)};
}
// Each virgin cell retains the atlas ID. A different exposed layer may
// override it after excavation or deposition. Water never reveals the bed.
inline float EarthClass(EarthSample geo){
    if(geo.land!=EarthCover::None)return 26.f+float(geo.land);
    if(geo.facies!=EarthFacies::Native)return 22.f+float(geo.facies);
    return geo.biome==EarthSample::MontrealMud?26.f:float(geo.biome)+1.f;
}
inline float EarthSurfaceClass(WorldPoint relative,float native,const Canada::Site& road){
    const Planet body{};
    if(road.ChristmasLot())return 22.f;
    const auto paved=Pavement::At(body.center+relative,body);
    if(paved!=Pavement::Bed::Native)return 40.f+float(paved);
    if(Canada::Formed(road)){
        if(road.Structure()&&road.Distance()<road.width+15.)return native;
        if(road.Carriageway())return Canada::RunningCourse;
        if(!road.parking){
            const auto section=Canada::Terrain(road);
            if(section.rock)return 80.f;
            if(section.gravel>0.)return 19.f;
        }
    }
    if(road.Paved()||road.bay==Canada::Bay::Clear)return 67.f;
    if(road.Snow())return 22.f;
    if(road.Verge()){
        const auto geo=ActiveEarthAtlas->At(relative);
        if(!geo.Water()&&!MarineSurvey::seabed(geo))return road.Habitat()==Canada::Zone::Muskeg?26.f:72.f;
    }
    return native;
}
inline float EarthSurfaceClass(WorldPoint relative,float native){
    return EarthSurfaceClass(relative,native,Canada::At(relative));
}
inline float EarthTerrainClass(WorldPoint relative){return EarthSurfaceClass(relative,EarthClass(ActiveEarthAtlas->At(relative)));}
inline float EarthDetailClass(EarthSample geo,unsigned cover){
    const auto native=EarthClass(geo);
    if(geo.Water())return native;
    switch(cover){
    case 1:case 2:return native; // rooted cover
    case 3:return geo.facies!=EarthFacies::Native?25.f:native;
    case 5:return geo.Bed()==EarthBed::Sable||geo.facies==EarthFacies::Strand?native:20.f;
    case 8:return geo.Ice()?native:22.f;
    case 6:return geo.facies==EarthFacies::Scree?native:19.f;
    case 7:return geo.Bed()==EarthBed::Terre?native:21.f;
    case 0:case 4:return Matter::IslandMud(EarthMatter::Recipe(geo))?native:21.f;
    default:return native;
    }
}
}
