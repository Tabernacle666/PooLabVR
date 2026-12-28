#pragma once
#include "WorldCoordinates.h"
#include "EarthBiomes.h"
#include "EarthEnvironment.h"
#include "MontrealDetail.h"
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
// RESOLVE biome numbers are deliberately kept, with 0=ocean, 15=permanent
// snow/ice (also high elevation), 16=inland water. The ID is not an RGB colour.
struct EarthSample {
    static constexpr uint8_t MontrealMud=17; // runtime override, never stored in the source atlas
    uint8_t biome{}; float height{};
    float duneWeight{1.f};
    EarthFacies facies{};
    bool riverAxis{};
    float proceduralWeight{1.f}; // measured DSM already contains ridges
    EarthBed Bed()const{
        switch(facies){
        case EarthFacies::Strand:return EarthBed::Strand;
        case EarthFacies::Scree:return EarthBed::Scree;
        case EarthFacies::Outcrop:return EarthBed::Outcrop;
        default:return EarthBiomes[biome].bed;
        }
    }
    bool Water()const{return Bed()==EarthBed::Eau;}
    bool Desert()const{return Bed()==EarthBed::Sable;}
    bool Ice()const{return Bed()==EarthBed::Neige;}
    bool Tropical()const{return biome==1;}
    float TreeWeight()const{
        if(facies!=EarthFacies::Native)return 0.f;
        switch(biome){case 1:case 2:case 3:case 4:case 5:case 6:return 1.f;
        case 7:return .28f;case 8:return .12f;case 9:return .18f;case 10:return .08f;
        case 11:return .04f;case 12:return .38f;case 14:return .65f;default:return 0.f;}
    }
    float ConiferShare()const{return biome==5||biome==6||biome==11?.99f:biome==3?.9f:biome==1?.005f:.35f;}
    bool Grass()const{return Bed()==EarthBed::Herbe||Bed()==EarthBed::Mousse;}
};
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
        EarthSample At(EarthGeo::Coord c,bool resolveRiver=true,bool measured=false)const{
            const double x=(c.lon-west)*w/(east-west)-.5,y=(north-c.lat)*h/(north-south)-.5;
            const auto cell=Index(std::floor(x+.5),std::floor(y+.5));
            const auto raw=biomes[cell];
            const auto sub=[](double t){return int((t+.5-std::floor(t+.5))*8.)&7;};
            const bool river=resolveRiver&&(raw&128)&&(River(cell)&(uint64_t(1)<<(8*sub(y)+sub(x))));
            const uint8_t b=river?16:uint8_t(raw&31);
            const double a=std::floor(x),d=std::floor(y),u=x-a,v=y-d;
            const auto z=[&](double i,double j){return float(heights[Index(i,j)]);};
            EarthSample sample{b,!measured&&b==0?0.f:std::lerp(std::lerp(z(a,d),z(a+1,d),float(u)),std::lerp(z(a,d+1),z(a+1,d+1),float(u)),float(v))};
            sample.riverAxis=river;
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
    std::vector<Grid> visits_;
    // Latitude bins restrict the hot path to nearby charts. No allocations on lookup.
    std::array<std::vector<unsigned>,180> bands_;
    static int Band(double lat){return std::clamp(int(lat+90.),0,179);}
    void LoadVisits(const std::filesystem::path& path){
        if(!std::filesystem::exists(path))return;
        std::ifstream in(path,std::ios::binary);
        auto read=[&](auto& v){in.read(reinterpret_cast<char*>(&v),sizeof(v));};
        char magic[8]{};uint32_t count=0;read(magic);read(count);
        if(!in||std::string_view(magic,7)!="OASVIS1"||count>65535)throw std::runtime_error("Invalid visit archive");
        for(unsigned i=0;i<count;++i){
            auto& g=visits_.emplace_back();
            read(g.w);read(g.h);read(g.west);read(g.south);read(g.east);read(g.north);
            const auto n=size_t(g.w)*g.h;
            if(!in||!n||n>100000000ull||!(g.west>=-180.&&g.west<g.east&&g.east<=180.&&
                g.south>=-90.&&g.south<g.north&&g.north<=90.))throw std::runtime_error("Invalid visit chart");
            g.biomes.resize(n);g.heights.resize(n);
            in.read(reinterpret_cast<char*>(g.biomes.data()),std::streamsize(n));
            in.read(reinterpret_cast<char*>(g.heights.data()),std::streamsize(n*sizeof(int16_t)));
            if(!in||*std::max_element(g.biomes.begin(),g.biomes.end())>11)throw std::runtime_error("Invalid visit samples");
            for(unsigned j=0;j<i;++j){
                const auto& b=visits_[j];
                if(g.west<b.east&&g.east>b.west&&g.south<b.north&&g.north>b.south)
                    throw std::runtime_error("Overlapping visit charts must be co-baked");
            }
            for(int b=Band(g.south);b<=Band(g.north);++b)bands_[b].push_back(i);
            Fingerprint(g);
        }
        if(in.peek()!=std::char_traits<char>::eof())throw std::runtime_error("Extra visit data");
    }
    EarthSample VisitAt(EarthGeo::Coord c,EarthSample base)const{
        for(auto i:bands_[Band(c.lat)]){
            const auto& g=visits_[i];
            if(!g.Inside(c))continue;
            const double dx=std::min(c.lon-g.west,g.east-c.lon)*std::cos((g.north+g.south)*.5*EarthGeo::Rad);
            const double dy=std::min(c.lat-g.south,g.north-c.lat);
            // One native world cell. Zero value and derivative of the correction
            // on every exterior edge, also at corners, independent of residency.
            const double t=std::clamp(std::min(dx,dy)*world_.h/180.,0.,1.);
            const float weight=float(t*t*(3.-2.*t));
            if(1.f-weight==1.f)return base; // identical float support at the chart boundary
            auto d=g.At(c,false,true);
            base.height=std::lerp(base.height,d.height,weight);
            base.proceduralWeight=1.f-weight;
            // WorldCover observations are categorical. Preserve the existing
            // regional recipe when a class cannot identify its substrate.
            if(!d.biome)return base;
            auto assign=[&](uint8_t id){
                base.biome=id;base.facies=EarthFacies::Native;base.riverAxis=false;
            };
            switch(d.biome){
                case 1: if(!base.TreeWeight())assign(4);break; // canopy, no species data
                case 2: case 4: case 5: case 6: // shrubs, crops, built, exposed
                    if(base.Water()||base.Ice()||base.Grass())assign(10);
                    break;
                case 3: assign(8);break;
                case 7: assign(15);break;
                case 8: if(!base.Water())assign(d.height==0.f?0:16);break;
                case 9: assign(9);break;
                case 10: assign(14);break;
                case 11: assign(11);break;
            }
            return base;
        }
        return base;
    }
    EarthEnvironmentGrid environment_;
    MontrealDetail montreal_;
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
        LoadCrust(dir/"crust.bin");
        for(auto f:{"montreal.geo","grand_canyon.geo","alps.geo","himalaya.geo"}){
            detail_.push_back(Grid::Read(dir/f));Fingerprint(detail_.back());
        }
        LoadVisits(dir/"visits.bin");
        fingerprint_^=montreal_.Fingerprint()^0x4d544d5544ull;fingerprint_*=1099511628211ull;
    }
    double MaximumHeight()const{return std::max(maxHeight_,montreal_.MaximumHeight());}
    uint64_t Fingerprint()const{return fingerprint_;}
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

    EarthSample At(EarthGeo::Coord c,bool resolveRiver=true)const{
        return VisitAt(c,BaseAt(c,resolveRiver));
    }
    EarthSample BaseAt(EarthGeo::Coord c,bool resolveRiver=true)const{
        auto s=world_.At(c,resolveRiver);
        for(const auto& g:detail_)if(g.Inside(c)){
            auto d=g.At(c);
            // The old mountain grids have the same spacing. Only their
            // measured relief takes priority over the new world field.
            if(&g!=&detail_.front()){
                if(s.biome!=0&&d.biome!=0){
                    const double edge=std::min({c.lon-g.west,g.east-c.lon,c.lat-g.south,g.north-c.lat});
                    s.height=std::lerp(s.height,d.height,float(std::clamp(edge/.1,0.,1.)));
                }
                return s;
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
                if(auto h=montreal_.Height(c.lat,c.lon)){
                    const auto f=std::clamp(std::min({c.lon+74.03,-73.42-c.lon,c.lat-45.37,45.74-c.lat})/.025,0.,1.);
                    // Water is a simple surface, not a bathymetric collision bottom.
                    const double value=d.biome==16?std::clamp(*h,0.,30.):*h;
                    d.height=float(std::lerp(double(d.height),value,zone>=1u&&zone<=4u?1.:f));
                }
            }
            return d;
        }
        if(c.lat>=PolarIceLatitude&&s.biome==0)return {15,.25f}; // static polar sea-ice baseline, not a measured ice map
        return s;
    }
    EarthEnvironment EnvironmentAt(EarthGeo::Coord c)const{
        const auto s=At(c);
        return environment_.Query(c.lon+180.,90.-c.lat,s.biome,s.facies,s.riverAxis);
    }
    std::optional<float> OceanDepthAt(EarthGeo::Coord c)const{
        return environment_.Depth(c.lon+180.,90.-c.lat);
    }
    EarthSample At(WorldPoint relative)const{return At(EarthGeo::Geographic(relative));}
    // Conservative mask test across all atlas grids. Never evict a small
    // island or a shoreline solely because the page centre is water.
    bool MayContainLand(WorldPoint relative,double radius,bool vegetationOnly=false)const{
        // The hierarchy queries enclosing boxes whose centres can lie inside
        // the sphere. A cone around the actual centre direction bounds them.
        if(radius>=relative.Length())return true;
        const auto c=EarthGeo::Geographic(relative);
        const double dlat=std::asin(std::clamp(radius/relative.Length(),0.,1.))/EarthGeo::Rad;
        // Longitude span has its maximum at the most poleward edge.
        const double polar=std::min(90.,std::abs(c.lat)+dlat);
        const double dlon=polar>=89.5?180.:std::min(180.,dlat/std::cos(polar*EarthGeo::Rad));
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
                    if(vegetationOnly?sample.Grass():!sample.Water())return true;
                }
            }
            return false;
        };
        if(intersects(world_))return true;
        // Conservatively admit measured islands even in an old ocean cell.
        for(int band=Band(c.lat-dlat);band<=Band(c.lat+dlat);++band)
            for(auto index:bands_[band]){
                const auto& g=visits_[index];
                if(c.lat+dlat>=g.south&&c.lat-dlat<=g.north&&c.lon+dlon>=g.west&&c.lon-dlon<=g.east)return true;
            }
        for(const auto& g:detail_)if(intersects(g))return true;
        // Montreal's measured island mask can override an atlas water pixel.
        if(vegetationOnly&&c.lat+dlat>=45.37&&c.lat-dlat<=45.74&&
            c.lon+dlon>=-74.03&&c.lon-dlon<=-73.42)return true;
        return false;
    }
    bool MayContainVegetation(WorldPoint relative,double radius)const{return MayContainLand(relative,radius,true);}
};
inline std::unique_ptr<const EarthAtlas> ActiveEarthAtlas;
inline bool EarthFreeRoam(){return bool(ActiveEarthAtlas);}
}
