#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <map>
#include <limits>
#include <stdexcept>
#include <vector>

namespace OASIS {
// The class describes the water body, independently of depth and substrate.
// Zero depth in a survey means no sounding. A wetland is not a water mask.
enum class WaterBody:uint8_t {None,Open,River,Wetland,Lake,DeepLake,Sea,Ocean};
enum class WaterBed:uint8_t {Native,Sand,Mud,Gravel,Rock,Peat};
struct WaterObservation {
    WaterBody body{};
    WaterBed bed{};
    float depth{};
};
class WaterSurvey {
    struct Tile {
        uint32_t width,height;
        double west,south,east,north;
        std::vector<uint8_t> bytes;
    };
    std::vector<Tile> tiles_;
    std::map<int,std::vector<size_t>> index_;
    static int Key(double lat,double lon){return int(std::floor(lat))*360+int(std::floor(lon));}
public:
    bool Empty()const{return tiles_.empty();}
    // Split a visible face at the nearest source grid line. No per-pixel
    // geometry once the source spacing is below the MG2 error budget.
    double Border(bool x,double west,double south,double east,double north,double tolerance)const{
        for(const auto& t:tiles_){
            if(t.west>=east||t.east<=west||t.south>=north||t.north<=south)continue;
            const double a=x?west:south,b=x?east:north;
            const double low=x?t.west:t.south,high=x?t.east:t.north;
            for(double v:{low,high})if(a<v&&v<b)return v;
            const double step=(high-low)/(x?t.width:t.height);
            if(step<=tolerance)continue;
            const double v=low+std::round(((a+b)*.5-low)/step)*step;
            if(a<v&&v<b)return v;
        }
        return std::numeric_limits<double>::infinity();
    }
    void Load(const std::filesystem::path& dir,uint64_t& fingerprint){
        if(!std::filesystem::exists(dir))return;
        std::vector<std::filesystem::path> paths;
        for(auto& f:std::filesystem::directory_iterator(dir))
            if(f.path().extension()==".owt")paths.push_back(f.path());
        std::sort(paths.begin(),paths.end());
        for(const auto& path:paths){
            std::ifstream file(path,std::ios::binary);
            auto fail=[&]{throw std::runtime_error("Invalid OASIS water survey: "+path.string());};
            auto read=[&](auto& v,size_t n=1){
                auto* b=reinterpret_cast<char*>(&v);
                if(!file.read(b,n*sizeof(v)))fail();
                for(size_t i=0;i<n*sizeof(v);++i){fingerprint^=uint8_t(b[i]);fingerprint*=1099511628211ull;}
            };
            Tile t{};
            uint32_t magic;read(magic);read(t.width);read(t.height);
            read(t.west);read(t.south);read(t.east);read(t.north);
            if(magic!=0x3154574f||!t.width||!t.height||uint64_t(t.width)*t.height>16777216||
               !(-180.<=t.west&&t.west<t.east&&t.east<=180.&&-90.<=t.south&&t.south<t.north&&t.north<=90.))fail();
            t.bytes.resize(size_t(t.width)*t.height*4);
            read(t.bytes[0],t.bytes.size());
            if(file.peek()!=std::char_traits<char>::eof())fail();
            for(size_t i=0;i<t.bytes.size();i+=4)
                if((t.bytes[i]&15)>unsigned(WaterBody::Ocean)||(t.bytes[i]>>4)>unsigned(WaterBed::Peat))fail();
            for(int y=int(std::floor(t.south));y<t.north;++y)
                for(int x=int(std::floor(t.west));x<t.east;++x){
                    auto& candidates=index_[Key(y,x)];
                    for(auto id:candidates){
                        auto& u=tiles_[id];
                        if(t.west<u.east&&u.west<t.east&&t.south<u.north&&u.south<t.north)
                            throw std::runtime_error("Overlapping OASIS water surveys: "+path.string());
                    }
                    candidates.push_back(tiles_.size());
                }
            tiles_.push_back(std::move(t));
        }
    }
    WaterObservation At(double lat,double lon)const{
        if(tiles_.empty()||!std::isfinite(lat)||!std::isfinite(lon)||lat< -90||lat>90||lon< -180||lon>=180)return {};
        auto it=index_.find(Key(lat,lon));
        if(it==index_.end())return {};
        for(auto id:it->second){
            const auto& t=tiles_[id];
            if(lat<t.south||lat>=t.north||lon<t.west||lon>=t.east)continue;
            const auto x=std::min(t.width-1,uint32_t((lon-t.west)*t.width/(t.east-t.west)));
            const auto y=std::min(t.height-1,uint32_t((t.north-lat)*t.height/(t.north-t.south)));
            auto p=t.bytes.data()+4*(y*t.width+x);
            return {WaterBody(p[0]&15),WaterBed(p[0]>>4),float(p[1]+256*p[2]+65536*p[3])*.001f};
        }
        return {};
    }
};
}
