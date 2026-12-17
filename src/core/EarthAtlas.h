#pragma once
#include "WorldCoordinates.h"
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
    static WorldPoint Direction(double lat,double lon){
        const auto p=lat*Rad,l=lon*Rad;const WorldPoint e{std::cos(p)*std::cos(l),std::cos(p)*std::sin(l),std::sin(p)};
        return {Dot(e,East()),Dot(e,Up()),Dot(e,North())};
    }
};
// RESOLVE biome numbers are deliberately kept, with 0=ocean, 15=permanent
// snow/ice (also high elevation), 16=inland water. The ID is not an RGB colour.
struct EarthSample {
    uint8_t biome{}; float height{};
    bool Water()const{return biome==0||biome==16;}
    bool Desert()const{return biome==13;}
    bool Ice()const{return biome==15;}
    bool Tropical()const{return biome==1;}
    float TreeWeight()const{
        switch(biome){case 1:case 2:case 3:case 4:case 5:case 6:return 1.f;
        case 7:return .28f;case 8:return .12f;case 9:return .18f;case 10:return .08f;
        case 11:return .04f;case 12:return .38f;case 14:return .65f;default:return 0.f;}
    }
    float ConiferShare()const{return biome==5||biome==6||biome==11?.99f:biome==3?.9f:biome==1?.005f:.35f;}
    bool Grass()const{return !Water()&&!Desert()&&!Ice();}
};
class EarthAtlas {
    struct Grid {
        uint32_t w{},h{};double west{},south{},east{},north{};
        std::vector<uint8_t> biomes;std::vector<int16_t> heights;
        bool Inside(EarthGeo::Coord c)const{return c.lon>=west&&c.lon<east&&c.lat>=south&&c.lat<=north;}
        size_t Index(double x,double y)const{
            auto i=int64_t(x),j=int64_t(y);
            if(west==-180.&&east==180.)i=(i%int64_t(w)+int64_t(w))%int64_t(w);else i=std::clamp<int64_t>(i,0,w-1);
            return size_t(std::clamp<int64_t>(j,0,h-1))*w+size_t(i);
        }
        EarthSample At(EarthGeo::Coord c)const{
            const double x=(c.lon-west)*w/(east-west)-.5,y=(north-c.lat)*h/(north-south)-.5;
            const auto b=biomes[Index(std::floor(x+.5),std::floor(y+.5))];
            const double a=std::floor(x),d=std::floor(y),u=x-a,v=y-d;
            const auto z=[&](double i,double j){return float(heights[Index(i,j)]);};
            return {b,b==0?0.f:std::lerp(std::lerp(z(a,d),z(a+1,d),float(u)),std::lerp(z(a,d+1),z(a+1,d+1),float(u)),float(v))};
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
    std::vector<uint8_t> island_,shore_;
    void BuildMontrealIsland(){
        const auto& g=detail_.front();
        island_.assign(g.biomes.size(),0);shore_.assign(g.biomes.size(),255);
        const auto start=g.Index(std::floor((EarthGeo::SpawnLongitude-g.west)*g.w/(g.east-g.west)),
                                 std::floor((g.north-EarthGeo::SpawnLatitude)*g.h/(g.north-g.south)));
        const auto dry=[&](size_t i){return g.biomes[i]!=0&&g.biomes[i]!=16;};
        std::deque<size_t> q;
        const auto neighbours=[&](size_t i,auto emit){
            if(i%g.w)emit(i-1);if(i%g.w+1<g.w)emit(i+1);
            if(i>=g.w)emit(i-g.w);if(i+g.w<g.biomes.size())emit(i+g.w);
        };
        if(!dry(start))throw std::runtime_error("TERRE: Montreal island spawn mask");
        island_[start]=1;q.push_back(start);
        while(!q.empty()){
            const auto i=q.front();q.pop_front();
            neighbours(i,[&](size_t j){if(dry(j)&&!island_[j]){island_[j]=1;q.push_back(j);}});
        }
        for(size_t i=0;i<island_.size();++i)if(island_[i]){
            neighbours(i,[&](size_t j){if(!island_[j]&&shore_[i]==255){shore_[i]=0;q.push_back(i);}});
        }
        while(!q.empty()){
            const auto i=q.front();q.pop_front();if(shore_[i]>=7)continue;
            neighbours(i,[&](size_t j){if(island_[j]&&shore_[j]>shore_[i]+1){shore_[j]=shore_[i]+1;q.push_back(j);}});
        }
    }
    size_t MontrealIndex(EarthGeo::Coord c)const{
        const auto& g=detail_.front();
        if(!g.Inside(c))return island_.size();
        return g.Index(std::floor((c.lon-g.west)*g.w/(g.east-g.west)),std::floor((g.north-c.lat)*g.h/(g.north-g.south)));
    }
    uint64_t fingerprint_=14695981039346656037ull;
    void Fingerprint(const Grid& g){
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
    explicit EarthAtlas(const std::filesystem::path& dir):world_(Grid::Read(dir/"world.geo")){
        Fingerprint(world_);
        for(auto f:{"montreal.geo","grand_canyon.geo","alps.geo","himalaya.geo"}){
            detail_.push_back(Grid::Read(dir/f));Fingerprint(detail_.back());
        }
        BuildMontrealIsland();
    }
    uint64_t Fingerprint()const{return fingerprint_;}
    bool MontrealIsland(EarthGeo::Coord c)const{const auto i=MontrealIndex(c);return i<island_.size()&&island_[i];}
    bool MontrealIsland(WorldPoint relative)const{return MontrealIsland(EarthGeo::Geographic(relative));}
    bool MontrealShore(WorldPoint relative)const{const auto i=MontrealIndex(EarthGeo::Geographic(relative));return i<shore_.size()&&island_[i]&&shore_[i]<=3;}
    struct TechnicalSite {double x,z,datum;};
    // Two bounded reception fields. Their planar datums join the native
    // sphere within a feathered plateau; the CAPACITES solver remains metric.
    static constexpr std::array<TechnicalSite,2> MontrealSites{{{-2400.,3430.,26.},{4675.,-555.,170.}}};
    static bool WithinSite(WorldPoint p,TechnicalSite site,double margin=0.){
        return p.y>0.&&std::abs(p.x-site.x)<=500.+margin&&std::abs(p.z-site.z)<=500.+margin;
    }
    static bool MontrealTechnical(WorldPoint relative){
        for(auto site:MontrealSites)if(WithinSite(relative,site))return true;
        return false;
    }
    double TerrainHeight(WorldPoint relative,double original)const{
        const auto u=relative*(1./relative.Length());
        if(!MontrealIsland(relative))return original;
        const auto d=relative*(Planet::Radius/relative.Length());
        // The island is predominantly level, except the Mont Royal massif.
        const double dx=(d.x-MontrealSites[1].x)/1350.,dz=(d.z-MontrealSites[1].z)/1100.;
        const auto i=MontrealIndex(EarthGeo::Geographic(relative));
        const double shoreGrade=i<shore_.size()?std::clamp((double(shore_[i])+.5)/4.,0.,1.):1.;
        double h=26.*shoreGrade+185.*std::exp(-(dx*dx+dz*dz));
        for(const auto site:MontrealSites){
            const double edge=std::max(std::abs(d.x-site.x),std::abs(d.z-site.z));
            const double t=std::clamp((950.-edge)/400.,0.,1.);
            if(t>0.)h=std::lerp(h,(Planet::Radius+site.datum)/u.y-Planet::Radius,t*t*(3.-2.*t));
        }
        return h;
    }

    EarthSample At(EarthGeo::Coord c)const{
        auto s=world_.At(c);
        for(const auto& g:detail_)if(g.Inside(c)){
            auto d=g.At(c);
            // Blend relief at the geographic overlay boundary, not at a
            // residency/LOD boundary. Classification is always categorical.
            const auto edge=std::min({c.lon-g.west,g.east-c.lon,c.lat-g.south,g.north-c.lat});
            const auto t=float(std::clamp(edge/.1,0.,1.));
            if(d.Water()==s.Water())d.height=std::lerp(s.height,d.height,t);
            return d;
        }
        if(c.lat>=82.&&s.biome==0)return {15,.25f}; // static polar sea-ice baseline, not a measured ice map
        return s;
    }
    EarthSample At(WorldPoint relative)const{return At(EarthGeo::Geographic(relative));}
    // Conservative mask test across all atlas grids. Never evict a small
    // island or a shoreline solely because the page centre is water.
    bool MayContainLand(WorldPoint relative,double radius)const{
        const auto c=EarthGeo::Geographic(relative);
        const double dlat=radius/Planet::Radius/EarthGeo::Rad;
        // Longitude span has its maximum at the most poleward edge.
        const double polar=std::min(90.,std::abs(c.lat)+dlat);
        if(polar>=89.5)return true;
        const double dlon=dlat/std::cos(polar*EarthGeo::Rad);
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
                    if(b!=0&&b!=16)return true;
                }
            }
            return false;
        };
        if(intersects(world_))return true;
        for(const auto& g:detail_)if(intersects(g))return true;
        return false;
    }
};
inline std::unique_ptr<const EarthAtlas> ActiveEarthAtlas;
inline bool EarthFreeRoam(){return bool(ActiveEarthAtlas);}
inline constexpr float EarthTravelBoost(bool left,bool right){return left?(right?100.f:10.f):1.f;}
}
