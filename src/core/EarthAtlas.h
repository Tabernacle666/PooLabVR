#pragma once
#include "WorldCoordinates.h"
#include "Sweni.h"
#include "Lamar.h"
#include "EarthBiomes.h"
#include "EarthEnvironment.h"
#include "OceanDepth.h"
#include "Kenogami.h"
#include "MontrealDetail.h"
#include "StLawrence.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <deque>
#include <numbers>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace OASIS {
// World axes are ENU at the centre of Montreal island: +X east, +Z north,
// +Y radial up. Keep the existing planet centre and all spatial page keys.
struct EarthGeo {
    static constexpr double SpawnLatitude=45.51,SpawnLongitude=-73.65;
    static constexpr double Rad=std::numbers::pi/180.;
    struct Coord {double lat,lon;};
    static WorldPoint East(){const auto l=SpawnLongitude*Rad;return {-std::sin(l),std::cos(l),0};}
    static WorldPoint North(){const auto l=SpawnLongitude*Rad,p=SpawnLatitude*Rad;return {-std::sin(p)*std::cos(l),-std::sin(p)*std::sin(l),std::cos(p)};}
    static WorldPoint Up(){const auto l=SpawnLongitude*Rad,p=SpawnLatitude*Rad;return {std::cos(p)*std::cos(l),std::cos(p)*std::sin(l),std::sin(p)};}
    static double Dot(WorldPoint a,WorldPoint b){return a.x*b.x+a.y*b.y+a.z*b.z;}
    static Coord Geographic(WorldPoint relative){
        const auto e=East()*relative.x+Up()*relative.y+North()*relative.z;
        return {std::atan2(e.z,std::hypot(e.x,e.y))/Rad,std::atan2(e.y,e.x)/Rad};
    }
    static WorldPoint LongitudeEast(double lon){
        const auto l=lon*Rad;const WorldPoint e{-std::sin(l),std::cos(l),0.};
        return {Dot(e,East()),Dot(e,Up()),Dot(e,North())};
    }
    static WorldPoint Direction(double lat,double lon){
        const auto p=lat*Rad,l=lon*Rad;const WorldPoint e{std::cos(p)*std::cos(l),std::cos(p)*std::sin(l),std::sin(p)};
        return {Dot(e,East()),Dot(e,Up()),Dot(e,North())};
    }
};
inline const Sweni::Frame& SweniFrame(){
    static const Sweni::Frame f{EarthGeo::Direction(Sweni::latitude,Sweni::longitude),
        EarthGeo::LongitudeEast(Sweni::longitude),EarthGeo::Direction(Sweni::latitude+90.,Sweni::longitude)};
    return f;
}
struct LamarValley {
    WorldPoint up=EarthGeo::Direction(Lamar::latitude,Lamar::longitude);
    WorldPoint east=EarthGeo::LongitudeEast(Lamar::longitude);
    WorldPoint north{east.y*up.z-east.z*up.y,east.z*up.x-east.x*up.z,east.x*up.y-east.y*up.x};
    // Follow the valley towards the southeast.
    WorldPoint along=east*.8-north*.6,across=east*.6+north*.8;
    WorldPoint Relative(double x,double z)const{
        const auto p=up*Planet::Radius+along*x+across*z;
        return p*(Planet::Radius/p.Length());
    }
    WorldPoint Local(WorldPoint relative)const{
        const double k=Planet::Radius/std::max(1.,EarthGeo::Dot(relative,up));
        return {k*EarthGeo::Dot(relative,along),relative.Length()-Planet::Radius,k*EarthGeo::Dot(relative,across)};
    }
};
struct KenogamiLaunch {
    static WorldPoint Radial(double east,double north){
        const auto base=EarthGeo::Direction(Kenogami::LaunchLat,Kenogami::LaunchLon);
        const auto e=EarthGeo::LongitudeEast(Kenogami::LaunchLon);
        const WorldPoint n{e.y*base.z-e.z*base.y,e.z*base.x-e.x*base.z,e.x*base.y-e.y*base.x};
        const auto p=base*Planet::Radius+e*east+n*north;
        return p*(Planet::Radius/p.Length());
    }
    static WorldPoint Beach(){return Radial(4.,2.65);}
    static WorldPoint Quad(){return Radial(-1.,2.6);}
    static WorldPoint Berth(){return Radial(1.1,-3.1);}
    static WorldPoint Course(){return Radial(38.,-93.)-Berth();}
    static constexpr double QuadYaw=-.59;
};
// RESOLVE biome numbers are deliberately kept, with 0=ocean, 15=permanent
// snow/ice (also high elevation), 16=inland water. The ID is not an RGB colour.
enum class EarthCover:uint8_t {
    None=0,
#define COVER(id,name,rgb,bed) name=id,
#include "EarthCover.inc"
#undef COVER
};
namespace MarineSurvey {inline bool enabled=false;}
struct EarthSample {
    static constexpr uint8_t MontrealMud=17; // runtime override, never stored in the source atlas
    uint8_t biome{}; float height{};
    float duneWeight{1.f};
    EarthFacies facies{};
    bool riverAxis{};
    // Signed horizontal distance, positive in water. 100 denotes the
    // pre-existing global coast encoding outside regional hydrography.
    float bank=100.f,waterDepth=0.f;
    EarthCover land=EarthCover::None;
    bool estuary{};
    bool Regional()const{return estuary||bank!=100.f;}
    EarthBed Bed()const{
        if(land!=EarthCover::None){
            switch(land){
#define COVER(id,name,rgb,bed) case EarthCover::name:return EarthBed::bed;
#include "EarthCover.inc"
#undef COVER
            default:break;
            }
        }
        switch(facies){
        case EarthFacies::Strand:return EarthBed::Strand;
        case EarthFacies::Scree:return EarthBed::Scree;
        case EarthFacies::Outcrop:return EarthBed::Outcrop;
        default:return EarthBiomes[biome].bed;
        }
    }
    bool Lake()const{return MarineSurvey::enabled&&biome==16&&!riverAxis&&waterDepth>0.f;}
    double WaterLevel()const{return Lake()?double(height)+waterDepth:0.;}
    bool Water()const{return Bed()==EarthBed::Eau;}
    bool Desert()const{return land==EarthCover::None&&Bed()==EarthBed::Sable;}
    bool Ice()const{return Bed()==EarthBed::Neige;}
    bool Tropical()const{return biome==1;}
    float TreeWeight()const{
        if((estuary&&bank>0.f)||facies!=EarthFacies::Native||(MarineSurvey::enabled&&biome==9&&waterDepth>0.f&&duneWeight==0.f&&!Regional()))return 0.f;
        if(land==EarthCover::Woodland)return 1.f;
        if(land==EarthCover::WoodEdge)return .38f;
        if(land!=EarthCover::None||(Regional()&&!estuary))return 0.f;
        switch(biome){case 1:case 2:case 3:case 4:case 5:case 6:return 1.f;
        case 7:return .28f;case 8:return .12f;case 9:return .18f;case 10:return .08f;
        case 11:return .04f;case 12:return .38f;case 14:return .65f;default:return 0.f;}
    }
    float HardwoodShare()const{return biome==5||biome==6||biome==11?.01f:biome==3?.1f:biome==1?.995f:.65f;}
    bool Grass()const{return Bed()==EarthBed::Herbe||Bed()==EarthBed::Mousse;}
};
// An authored survey on Earth, in the same altitude datum as Kenogami.
// Outside the survey footprint the source atlas remains authoritative.
namespace MarineSurvey {
struct Chart {
    EarthGeo::Coord centre;
    WorldPoint up,east,north;
    double level{};
    explicit Chart(EarthGeo::Coord c):centre(c),up(EarthGeo::Direction(c.lat,c.lon)),
        east(EarthGeo::LongitudeEast(c.lon)),north{east.y*up.z-east.z*up.y,
        east.z*up.x-east.x*up.z,east.x*up.y-east.y*up.x}{}
    WorldPoint Radial(double x,double z)const{
        auto p=up*Planet::Radius+east*x+north*z;
        return p*(Planet::Radius/p.Length());
    }
    WorldPoint Local(WorldPoint relative)const{
        auto q=relative*(Planet::Radius/relative.Length());
        return {EarthGeo::Dot(q,east),relative.Length()-Planet::Radius-level,EarthGeo::Dot(q,north)};
    }
    // Compressed dive profile. Flat landings span the native 50 m triangles.
    double Elevation(double x,double z)const{
        if(z< -11.)return 1.98;
        if(z<=50.)return -.18*z;
        if(z<100.)return -9.-.42*(z-50.);
        // A trough inside the shelf. Keep the three landings planar.
        auto fade=[](double u){u=std::clamp(u,0.,1.);return u*u*(3.-2.*u);};
        double trench=fade((z-205.)/65.)*fade((275.-std::abs(x))/190.)*fade((940.-z)/450.);
        double shoals=fade((std::hypot(x,z)-300.)/650.)*
            (12.+4.*std::sin(.012*x+.018*z)+3.*std::sin(.032*z-.005*x));
        // Open a broad outer basin beyond the plane, with a sloping sill.
        const double outer=fade((z-480.)/130.)*fade((1290.-z)/175.)*
            fade((575.-std::abs(x))/235.);
        return std::lerp(std::lerp(-30.+shoals,-70.,trench),-84.+.31*shoals,outer);
    }
    double radius()const{return 17500.;}
};
inline constexpr double Stops[]={-24.,10.,150.,320.};
inline constexpr double Berth=4.;
inline const Chart& Site(){
    static const Chart coast({-17.3499010746,178.07471});
    return coast;
}
inline const Chart* Bay(WorldPoint relative){
    if(!enabled)return nullptr;
    const auto& site=Site();
    auto radial=relative*(Planet::Radius/relative.Length());
    return (radial-site.up*Planet::Radius).Length()<site.radius()?&site:nullptr;
}
inline bool Survey(EarthGeo::Coord c,EarthSample& sample){
    if(!enabled||sample.biome!=0||sample.riverAxis)return false;
    const auto& site=Site();
    if(std::abs(c.lat-site.centre.lat)>.31||std::abs(c.lon-site.centre.lon)>.36)return false;
    auto p=site.Local(EarthGeo::Direction(c.lat,c.lon)*Planet::Radius);
    double distance=std::hypot(p.x,p.z);
    if(distance>=site.radius()||p.z< -11.01)return false;
    double blend=std::clamp((site.radius()-distance)/(site.radius()-15500.),0.,1.);
    blend=blend*blend*(3.-2.*blend);
    double h=std::lerp(double(sample.height),site.Elevation(p.x,p.z),blend);
    // Keep native terrestrial cells untouched. On the first ocean cells,
    // resolve the seabed with the stock PlanetSand recipe (biome 13).
    // Dune weight fades out at the coast as in the world atlas.
    sample={13,float(h),0.f};
    if(h< -48.)sample.biome=9; // native PlanetMud
    sample.waterDepth=float(std::max(0.,-h));
    return true;
}
inline bool seabed(const EarthSample& s){
    return enabled&&(!s.Regional()||s.estuary)&&s.waterDepth>0.f&&(s.biome==13||s.biome==9)&&s.duneWeight==0.f;
}
// Preserve the atlas coastline. The measured field gives the regional scale,
// not a precision sounding. Local relief is continuous across the date line.
inline EarthSample offshore(EarthGeo::Coord c,EarthSample s,std::optional<float> metres){
    if(!enabled||s.biome!=0||s.riverAxis||s.Regional())return s;
    const auto p=EarthGeo::Direction(c.lat,c.lon)*Planet::Radius;
    const double banks=std::sin(.00036*p.x+.00043*p.z)+.58*std::cos(.00083*p.y-.00031*p.x);
    const double relief=2.3*std::sin(.0061*p.y+.0043*p.z)+1.6*std::cos(.0081*p.x-.003*p.z);
    const double depth=metres.value_or(float(110.+60.*banks));
    const double base=depth;
    const double h=std::max(2.,base+std::min(1.,base/40.)*(11.*banks+relief));
    s={uint8_t(h>48.?9:13),float(-h),0.f};
    s.waterDepth=float(h);
    return s;
}
inline double Wave(double x,double z,double time){
    return .095*std::sin(z*1.6+x*.55+time*1.7)+.055*std::sin(x*2.3-time*2.1);
}
}

class EarthAtlas {
    friend struct EarthCartography;
    friend struct EarthMaterialCut;
    struct Grid {
        uint32_t w{},h{};double west{},south{},east{},north{};
        std::vector<uint8_t> biomes;std::vector<int16_t> heights;
        std::vector<uint32_t> riverIds;
        std::vector<uint64_t> riverMasks;
        uint64_t River(size_t cell)const{
            const auto it=std::lower_bound(riverIds.begin(),riverIds.end(),uint32_t(cell));
            return riverMasks[size_t(it-riverIds.begin())];
        }
        bool Inside(EarthGeo::Coord c)const{return c.lon>=west&&c.lon<east&&c.lat>=south&&c.lat<=north;}
        size_t Index(double x,double y)const{
            auto i=int64_t(x),j=int64_t(y);
            if(west==-180.&&east==180.)i=(i%int64_t(w)+int64_t(w))%int64_t(w);else i=std::clamp<int64_t>(i,0,w-1);
            return size_t(std::clamp<int64_t>(j,0,h-1))*w+size_t(i);
        }
        EarthSample At(EarthGeo::Coord c,bool resolveRiver=true)const{
            const double x=(c.lon-west)*w/(east-west)-.5,y=(north-c.lat)*h/(north-south)-.5;
            const auto cell=Index(std::floor(x+.5),std::floor(y+.5));
            const auto raw=biomes[cell];
            const auto sub=[](double t){return int((t+.5-std::floor(t+.5))*8.)&7;};
            const bool river=resolveRiver&&(raw&128)&&(River(cell)&(uint64_t(1)<<(8*sub(y)+sub(x))));
            const uint8_t b=river?16:uint8_t(raw&31);
            const double a=std::floor(x),d=std::floor(y),u=x-a,v=y-d;
            const auto z=[&](double i,double j){return float(heights[Index(i,j)]);};
            EarthSample sample{b,b==0?0.f:std::lerp(std::lerp(z(a,d),z(a+1,d),float(u)),std::lerp(z(a,d+1),z(a+1,d+1),float(u)),float(v))};
            sample.riverAxis=river;
            if(MarineSurvey::enabled&&b==16&&!river){
                // Estimate the unsurveyed bed from the distance to the
                // neighbouring dry cell edges. Never apply this to a GRHQ
                // sounding or change the mapped elevation of the water.
                const double ix=std::floor(x+.5),iy=std::floor(y+.5);
                const double stepY=(north-south)*EarthGeo::Rad*Planet::Radius/h;
                const double stepX=(east-west)*EarthGeo::Rad*Planet::Radius*std::cos(c.lat*EarthGeo::Rad)/w;
                double bank=2.*std::max(stepX,stepY);
                for(int j=-1;j<=1;++j)for(int i=-1;i<=1;++i){
                    if((biomes[Index(ix+i,iy+j)]&31)==16)continue;
                    const double dx=std::max(0.,std::abs(x-ix-i)-.5)*stepX;
                    const double dy=std::max(0.,std::abs(y-iy-j)-.5)*stepY;
                    bank=std::min(bank,std::hypot(dx,dy));
                }
                sample.waterDepth=float(12.*std::tanh(.28*bank/12.));
            }
            if(!river)sample.facies=EarthFacies((raw>>5)&3);
            if(sample.Desert()){
                // Fade ridges only at non-sand neighbours, including diagonal
                // coasts. Index wraps the world grid across the date line.
                const double ix=std::floor(x+.5),iy=std::floor(y+.5);
                const double dx=x-ix,dy=y-iy;
                const double ex=.5-std::abs(dx),ey=.5-std::abs(dy);
                const double ax=ix+(dx<0.?-1.:1.),ay=iy+(dy<0.?-1.:1.);
                const auto sand=[&](double i,double j){return (biomes[Index(i,j)]&127)==13;};
                double dist=.20;
                if(ex<dist&&!sand(ax,iy))dist=ex;
                if(ey<dist&&!sand(ix,ay))dist=ey;
                if(ex<dist&&ey<dist&&!sand(ax,ay))dist=std::max(ex,ey);
                const double t=dist*5.;
                sample.duneWeight=float(t*t*(3.-2.*t));
            }
            return sample;
        }
        static Grid Read(const std::filesystem::path& path){
            Grid g;std::ifstream in(path,std::ios::binary);char magic[8]{};
            auto get=[&](auto& v){in.read(reinterpret_cast<char*>(&v),sizeof(v));};
            in.read(magic,8);get(g.w);get(g.h);get(g.west);get(g.south);get(g.east);get(g.north);
            if(!in||std::string_view(magic,7)!="OASGEO1"||g.w==0||g.h==0||uint64_t(g.w)*g.h>100000000ull||!(g.east>g.west&&g.north>g.south))
                throw std::runtime_error("TERRE: invalid/missing atlas "+path.string());
            const size_t n=size_t(g.w)*g.h;g.biomes.resize(n);g.heights.resize(n);
            in.read(reinterpret_cast<char*>(g.biomes.data()),std::streamsize(n));
            in.read(reinterpret_cast<char*>(g.heights.data()),std::streamsize(n*sizeof(int16_t)));
            if(!in||std::any_of(g.biomes.begin(),g.biomes.end(),[](uint8_t b){return b>16;}))throw std::runtime_error("TERRE: corrupt atlas "+path.string());
            return g;
        }
    };
    Grid world_;std::vector<Grid> detail_;
    EarthEnvironmentGrid environment_;
    MontrealDetail montreal_;
    Kenogami lakes_;
    StLawrence shores_;
    void LoadCrust(const std::filesystem::path& path){
        std::ifstream in(path,std::ios::binary);
        char magic[8]{};in.read(magic,8);
        Grid g;g.west=-180.;g.east=180.;g.north=90.;g.south=-90.;
        uint32_t streams=0;
        const auto read=[&](auto& v){in.read(reinterpret_cast<char*>(&v),sizeof(v));};
        read(g.w);read(g.h);read(streams);
        if(!in||std::string_view(magic,7)!="OASCR01"||g.w!=21600||g.h!=10800||
            world_.w*3!=g.w||world_.h*3!=g.h||streams>g.w*g.h/8)
            throw std::runtime_error("TERRE: missing or invalid crust.bin");
        const auto load=[&](auto& v,size_t count){
            v.resize(count);
            const auto bytes=std::streamsize(count*sizeof(v[0]));
            in.read(reinterpret_cast<char*>(v.data()),bytes);
            if(!in)throw std::runtime_error("TERRE: truncated crust.bin");
            // Use the source bytes, including sparse stream masks, for cache invalidation.
            auto data=reinterpret_cast<const uint8_t*>(v.data());
            for(std::streamsize k=0;k<bytes;++k){fingerprint_^=data[k];fingerprint_*=1099511628211ull;}
        };
        load(g.biomes,g.w*g.h);load(g.heights,g.w*g.h);load(g.riverMasks,streams);
        load(environment_.ocean,1800*900);load(environment_.rock,7200*3600);
        load(environment_.climate,4320*2160);load(environment_.lithology,720*360);
        if(in.peek()!=std::char_traits<char>::eof())throw std::runtime_error("TERRE: unexpected crust data");
        g.riverIds.reserve(streams);
        // Integer weights at the new cell centres reconstruct the original
        // 3-minute relief outside the high-gradient and riparian corrections.
        for(uint32_t y=0;y<g.h;++y){
            const unsigned j=(y+2)/3,v=(y+2)%3;
            const auto row=[&](unsigned r){
                return world_.heights.data()+std::clamp(int(r)-1,0,int(world_.h)-1)*world_.w;
            };
            const auto a=row(j),b=row(j+1);
            for(uint32_t x=0;x<g.w;++x){
                const auto k=y*g.w+x,code=unsigned(g.biomes[k]);
                auto& z=g.heights[k];
                if((code&31)>16||z<0||z>2300)throw std::runtime_error("TERRE: corrupt crust cell");
                if(code&128)g.riverIds.push_back(k);
                if(!code)continue;
                if(z){z=int16_t((z-1)*4);continue;}
                const unsigned i=(x+2)/3,u=(x+2)%3;
                const auto l=i?i-1:world_.w-1,r=i==world_.w?0:i;
                z=int16_t(((a[l]*(3-u)+a[r]*u)*(3-v)+(b[l]*(3-u)+b[r]*u)*v+4)/9);
            }
        }
        if(g.riverIds.size()!=streams)throw std::runtime_error("TERRE: bad river index");
        maxHeight_=std::max(maxHeight_,double(*std::max_element(g.heights.begin(),g.heights.end())));
        world_=std::move(g);
    }
    uint64_t fingerprint_=14695981039346656037ull;
    double maxHeight_{.25}; // includes the polar ice override
    void Fingerprint(const Grid& g){
        maxHeight_=std::max(maxHeight_,double(*std::max_element(g.heights.begin(),g.heights.end())));
        const auto bytes=[&](const void* data,size_t n){
            const auto* p=static_cast<const uint8_t*>(data);
            while(n--){fingerprint_^=*p++;fingerprint_*=1099511628211ull;}
        };
        for(auto v:{g.w,g.h})bytes(&v,sizeof(v));
        for(auto v:{g.west,g.south,g.east,g.north})bytes(&v,sizeof(v));
        bytes(g.biomes.data(),g.biomes.size());
        bytes(g.heights.data(),g.heights.size()*sizeof(int16_t));
    }
public:
    static constexpr double PolarIceLatitude=82.;
    explicit EarthAtlas(const std::filesystem::path& dir):world_(Grid::Read(dir/"world.geo")),montreal_(dir){
        Fingerprint(world_);
        lakes_.Load(dir,fingerprint_);
        shores_.Load(dir/"estuary.bin",fingerprint_);
        LoadCrust(dir/"crust.bin");
        for(auto f:{"montreal.geo","grand_canyon.geo","alps.geo","himalaya.geo"}){
            detail_.push_back(Grid::Read(dir/f));Fingerprint(detail_.back());
        }
        fingerprint_^=montreal_.Fingerprint()^0x4d544d5544ull;fingerprint_*=1099511628211ull;
    }
    double MaximumHeight()const{return std::max(maxHeight_,montreal_.MaximumHeight());}
    uint64_t Fingerprint()const{return MarineSurvey::enabled?fingerprint_^0x4d4152494e450006ull:fingerprint_;}
    template<class Visit> void MeasuredLandRuns(Visit visit)const{montreal_.LandRuns(visit);}
    uint8_t MontrealZone(WorldPoint relative)const{
        if(relative.y<=0.||std::abs(relative.x)>31000.||std::abs(relative.z)>27000.)return 0;
        const auto d=relative*(Planet::Radius/relative.Length());
        return montreal_.Zone(d.x,d.z);
    }
    bool MontrealIsland(EarthGeo::Coord c)const{return MontrealIsland(EarthGeo::Direction(c.lat,c.lon)*Planet::Radius);}
    bool MontrealIsland(WorldPoint relative)const{const auto z=MontrealZone(relative)&7u;return z>=1u&&z<=4u;}
    bool MontrealShore(WorldPoint relative)const{const auto z=MontrealZone(relative)&7u;return z>=1u&&z<=3u;}
    bool MontrealPark(WorldPoint relative)const{return (MontrealZone(relative)&8u)!=0u;}
    double TerrainHeight(WorldPoint,double original)const{return original;}
    double MontrealSlope(WorldPoint relative)const{
        const auto c=EarthGeo::Geographic(relative);
        const double d=.00018,dx=d/std::max(.2,std::cos(c.lat*EarthGeo::Rad));
        const auto a=montreal_.Height(c.lat-d,c.lon),b=montreal_.Height(c.lat+d,c.lon);
        const auto l=montreal_.Height(c.lat,c.lon-dx),r=montreal_.Height(c.lat,c.lon+dx);
        if(!a||!b||!l||!r)return 0.;
        return std::hypot(*b-*a,*r-*l)/(2.*d*Planet::Radius*EarthGeo::Rad);
    }

    const StLawrence& Shores()const{return shores_;}
    // The regional survey is authoritative inside its core. Both the old
    // and new relief use physical bed height before blending at the margin.
    EarthSample At(EarthGeo::Coord c,bool resolveRiver=true)const{
        StLawrence::Column b;
        if(!shores_.Query(c.lat,c.lon,b))return Base(c,resolveRiver);
        if(c.lon< -73.2&&(MontrealZone(EarthGeo::Direction(c.lat,c.lon)*Planet::Radius)&7u))return Base(c,resolveRiver);
        // Only a dry biome or a transition needs the global layer.
        const EarthSample s=b.bank>0.&&b.weight==1.?EarthSample{}:Base(c,resolveRiver);
        const bool original=s.Water()||MarineSurvey::seabed(s);
        const bool wet=b.bank>0.;
        if(b.weight<.5&&original!=wet)return s;
        EarthSample local=s;
        if(wet){
            if(b.sea){
                local={0,0.f};
                if(MarineSurvey::enabled){
                    local=MarineSurvey::offshore(c,local,OceanDepthAt(c));
                    // Preserve the deep-water model, but start at the actual bank.
                    local.waterDepth=std::min(local.waterDepth,float(.28*b.bank));
                    local.height=-local.waterDepth;
                }
            }else{
                local={16,float(b.level)};
                if(MarineSurvey::enabled){
                    local.waterDepth=float(12.*std::tanh(.28*b.bank/12.));
                    local.height-=local.waterDepth;
                }
            }
        }else{
            if(original)local={4,0.f};
            local.riverAxis=false;local.waterDepth=0.f;
            // Merge the land survey into the waterline without a vertical wall.
            local.height=float(std::lerp(b.level,std::max(b.ground,b.level),std::min(1.,-b.bank/5.)));
            if(b.bank> -4.)local.facies=EarthFacies::Strand;
        }
        local.bank=float(b.bank);local.estuary=true;
        if(b.weight<1.){
            const double alpha=original==wet?b.weight:std::max(0.,2.*b.weight-1.);
            local.height=float(std::lerp(double(s.height),double(local.height),alpha));
            if(local.Lake()||MarineSurvey::seabed(local))
                local.waterDepth=std::max(0.f,float(b.sea?0.:b.level)-local.height);
        }
        return local;
    }
    EarthSample Base(EarthGeo::Coord c,bool resolveRiver)const{
        auto s=world_.At(c,resolveRiver);
        if(Sweni::NearSweni(c.lat,c.lon)){
            const auto a=SweniFrame().local(EarthGeo::Direction(c.lat,c.lon)*Planet::Radius);
            if(std::hypot(a.x,a.z+35.)<260.){
                const double d=Sweni::bank(a);
                s.height=float(Sweni::elevation(a,s.height));
                s.biome=7;s.facies=EarthFacies::Native;s.riverAxis=false;
                // Water has its own free surface. Keep the substrate physically
                // addressable and keep the dry bank out of the ocean shader.
                if(d> -1.6){
                    if(a.x< -7.)s.land=EarthCover::QuarrySand;
                    else if(a.x<12.)s.land=EarthCover::PeatCap;
                    else {s.land=EarthCover::None;s.biome=14;}
                }else s.land=Sweni::edge(a)?EarthCover::WoodEdge:EarthCover::FieldDry;
                return s;
            }
        }
        if(Lamar::population&&std::abs(c.lat-Lamar::latitude)<.25&&std::abs(c.lon-Lamar::longitude)<.39){
            static const LamarValley valley;
            const auto p=valley.Local(EarthGeo::Direction(c.lat,c.lon)*Planet::Radius);
            if(std::abs(p.x)<26000.&&p.z> -750.&&p.z<Lamar::width+700.){
                // Only the lookout changes the atlas elevation. Keep the actual mountain relief.
                s.height+=float(Lamar::Knoll(p.x,p.z));
                s.biome=8;s.facies=EarthFacies::Native;s.riverAxis=false;
                const double edge=12.+7.*std::sin(p.x*.042);
                if((p.z< -edge&&std::abs(p.x)>112.)||p.z>Lamar::width+edge)s.land=EarthCover::Woodland;
                else s.land=Lamar::Dry(p.x,p.z)>.88?EarthCover::Exposed:EarthCover::Open;
                return s;
            }
        }
        if(MarineSurvey::Survey(c,s))return s;
        auto resolveOcean=[&](EarthSample a){
            if(MarineSurvey::enabled&&a.biome==16&&!a.riverAxis){
                // Unsurveyed inland water has no bathymetry. Keep the atlas
                // elevation as its free surface and give the hull a bed.
                if(!a.Regional()&&a.waterDepth<=0.f)a.waterDepth=EarthFilmDepth();
                a.height-=a.waterDepth;
                return a;
            }
            if(!MarineSurvey::enabled||a.biome!=0||a.riverAxis||a.Regional())return a;
            return MarineSurvey::offshore(c,a,OceanDepthAt(c));
        };
        if(Kenogami::Inside(c.lat,c.lon)){
            const auto col=lakes_.Query(c.lat,c.lon);
            s.height=float(std::lerp(double(s.height),col.elevation,col.blend));
            if(col.blend<.5)return resolveOcean(s);
            s.bank=float(col.Wet());
            s.waterDepth=float(col.Depth());
            s.facies=EarthFacies::Native;
            s.riverAxis=col.stream>0.&&col.bank<=0.;
            if(col.Wet()>0.)s.biome=16;
            else{
                // Erase the old, kilometre-wide water mask on surveyed land.
                if(s.Water())s.biome=4;
                if(col.launch<23.||col.bank> -4.)s.facies=EarthFacies::Strand;
                else if(col.wetland>0.)s.biome=9;
                else if(col.trail>0.)s.biome=7;
                else if(col.clearing>0.)s.biome=8;
                else s.land=EarthCover(lakes_.Land(c.lat,c.lon)&31);
            }
            return resolveOcean(s);
        }
        for(const auto& g:detail_)if(g.Inside(c)){
            auto d=g.At(c);
            // The old mountain grids have the same spacing. Only their
            // measured relief takes priority over the new world field.
            if(&g!=&detail_.front()){
                if(s.biome!=0&&d.biome!=0){
                    const double edge=std::min({c.lon-g.west,g.east-c.lon,c.lat-g.south,g.north-c.lat});
                    s.height=std::lerp(s.height,d.height,float(std::clamp(edge/.1,0.,1.)));
                }
                return resolveOcean(s);
            }
            // Blend relief at the geographic overlay boundary, not at a
            // residency/LOD boundary. Classification is always categorical.
            const auto edge=std::min({c.lon-g.west,g.east-c.lon,c.lat-g.south,g.north-c.lat});
            const auto t=float(std::clamp(edge/.1,0.,1.));
            if((d.biome==0||d.biome==16)==(s.biome==0||s.biome==16))d.height=std::lerp(s.height,d.height,t);
            if(d.Desert())d.duneWeight=std::lerp(s.Desert()?s.duneWeight:0.f,d.duneWeight,t);
            if(&g==&detail_.front()){
                const auto rel=EarthGeo::Direction(c.lat,c.lon)*Planet::Radius;
                const auto zone=MontrealZone(rel)&7u;
                if(zone>=1u&&zone<=4u)d.biome=EarthSample::MontrealMud;
                else if(zone==5u)d.biome=16u;
                // The legacy local grid replaces the coast and elevations,
                // but has no river bits. Preserve mapped axes on wet ground.
                d.riverAxis=d.Water()&&s.riverAxis;
                if(auto h=montreal_.Height(c.lat,c.lon)){
                    const auto f=std::clamp(std::min({c.lon+74.03,-73.42-c.lon,c.lat-45.37,45.74-c.lat})/.025,0.,1.);
                    // Water is a simple surface, not a bathymetric collision bottom.
                    const double value=d.biome==16?std::clamp(*h,0.,30.):*h;
                    d.height=float(std::lerp(double(d.height),value,zone>=1u&&zone<=4u?1.:f));
                }
            }
            return resolveOcean(d);
        }
        if(c.lat>=PolarIceLatitude&&s.biome==0)return {15,.25f}; // static polar sea-ice baseline, not a measured ice map
        return resolveOcean(s);
    }
    const Kenogami& Hydrography()const{return lakes_;}
    EarthEnvironment EnvironmentAt(EarthGeo::Coord c)const{
        const auto s=At(c);
        return environment_.Query(c.lon+180.,90.-c.lat,MarineSurvey::seabed(s)?0:s.biome,s.facies,s.riverAxis);
    }
    std::optional<float> OceanDepthAt(EarthGeo::Coord c)const{
        return environment_.Depth(c.lon+180.,90.-c.lat);
    }
    EarthSample At(WorldPoint relative)const{return At(EarthGeo::Geographic(relative));}
    // Conservative mask test across all atlas grids. Never evict a small
    // island or a shoreline solely because the page centre is water.
    bool MayContainLand(WorldPoint relative,double radius,bool vegetationOnly=false)const{
        return MayContain(relative,radius,vegetationOnly,false);
    }
    bool MayContainWater(WorldPoint relative,double radius)const{
        return MayContain(relative,radius,false,true);
    }
    bool MayContain(WorldPoint relative,double radius,bool vegetationOnly,bool water)const{
        // The hierarchy queries enclosing boxes whose centres can lie inside
        // the sphere. A cone around the actual centre direction bounds them.
        if(radius>=relative.Length())return true;
        const auto c=EarthGeo::Geographic(relative);
        const double dlat=std::asin(std::clamp(radius/relative.Length(),0.,1.))/EarthGeo::Rad;
        // Longitude span has its maximum at the most poleward edge.
        const double polar=std::min(90.,std::abs(c.lat)+dlat);
        const double dlon=polar>=89.5?180.:std::min(180.,dlat/std::cos(polar*EarthGeo::Rad));
        if(shores_.Near(c.lat,c.lon,radius))return true;
        if(c.lat+dlat>=Kenogami::South&&c.lat-dlat<=Kenogami::North&&
           c.lon+dlon>=Kenogami::West&&c.lon-dlon<=Kenogami::East)return true;
        const auto intersects=[&](const Grid& g){
            if(c.lat+dlat<g.south||c.lat-dlat>g.north)return false;
            for(double lon:{c.lon-360.,c.lon,c.lon+360.}){
                if(lon+dlon<g.west||lon-dlon>g.east)continue;
                const double dx=g.w/(g.east-g.west),dy=g.h/(g.north-g.south);
                const auto x0=std::clamp<int64_t>(int64_t(std::floor((lon-dlon-g.west)*dx)),0,g.w-1);
                const auto x1=std::clamp<int64_t>(int64_t(std::floor((lon+dlon-g.west)*dx)),0,g.w-1);
                const auto y0=std::clamp<int64_t>(int64_t(std::floor((g.north-c.lat-dlat)*dy)),0,g.h-1);
                const auto y1=std::clamp<int64_t>(int64_t(std::floor((g.north-c.lat+dlat)*dy)),0,g.h-1);
                for(auto y=y0;y<=y1;++y)for(auto x=x0;x<=x1;++x){
                    const auto b=g.biomes[size_t(y)*g.w+size_t(x)];
                    const EarthSample sample{uint8_t(b&31),0.f,1.f,EarthFacies((b>>5)&3)};
                    if(water?(sample.Water()||(b&128u)):(vegetationOnly?sample.Grass():!sample.Water()))return true;
                }
            }
            return false;
        };
        if(intersects(world_))return true;
        for(const auto& g:detail_)if(intersects(g))return true;
        // Montreal's measured island mask can override an atlas water pixel.
        if((water||vegetationOnly)&&c.lat+dlat>=45.37&&c.lat-dlat<=45.74&&
            c.lon+dlon>=-74.03&&c.lon-dlon<=-73.42)return true;
        return false;
    }
    bool MayContainVegetation(WorldPoint relative,double radius)const{
        return SweniFrame().contains(relative,radius)||MayContainLand(relative,radius,true);
    }
};
inline std::unique_ptr<const EarthAtlas> ActiveEarthAtlas;
namespace MarineSurvey {
// Tangent frame for optics and controls only. Population addresses are
// geodetic and never depend on the viewer or this frame's origin.
inline const Chart* Find(WorldPoint relative){
    if(!enabled||relative.Length()<1.)return nullptr;
    if(auto bay=Bay(relative))return bay;
    if(!ActiveEarthAtlas)return nullptr;
    auto c=EarthGeo::Geographic(relative);
    const auto geo=ActiveEarthAtlas->At(c);
    if(!seabed(geo)&&!geo.Lake())return nullptr;
    static thread_local Chart chart({0.,0.});
    const EarthGeo::Coord origin{std::round(c.lat*10.)*.1,std::round(c.lon*10.)*.1};
    if(chart.centre.lat!=origin.lat||chart.centre.lon!=origin.lon)chart=Chart(origin);
    chart.level=geo.WaterLevel();
    return &chart;
}
}
inline bool EarthFreeRoam(){return bool(ActiveEarthAtlas);}
}
