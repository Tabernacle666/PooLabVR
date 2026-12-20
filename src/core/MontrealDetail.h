#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <vector>
namespace OASIS {
// Row-compressed measured island / park boundary; no dense 5 m simulation.
class MontrealDetail {
    struct Run{uint16_t end;uint8_t zone;};
    uint32_t w_{},h_{},zw_{},zh_{};
    double west_{},south_{},east_{},north_{},zwest_{},zsouth_{},zeast_{},znorth_{};
    std::vector<std::vector<Run>> rows_;
    std::vector<int16_t> elevation_;
    double maxHeight_{};
    uint64_t hash_=14695981039346656037ull;
    template<class T> void Read(std::ifstream& f,T& v){
        f.read(reinterpret_cast<char*>(&v),sizeof(v));
        if(!f)throw std::runtime_error("TERRE: truncated Montreal detail");
        const auto* p=reinterpret_cast<const uint8_t*>(&v);
        for(size_t i=0;i<sizeof(v);++i){hash_^=p[i];hash_*=1099511628211ull;}
    }
public:
    explicit MontrealDetail(const std::filesystem::path& dir){
        std::ifstream land(dir/"montreal_land.rows",std::ios::binary);
        char magic[8]{};Read(land,magic);Read(land,w_);Read(land,h_);Read(land,west_);Read(land,south_);Read(land,east_);Read(land,north_);
        if(std::string_view(magic,7)!="OASMTL1"||w_!=10000||h_!=8400||west_!=-30000.||south_!=-16000.||east_!=20000.||north_!=26000.)
            throw std::runtime_error("TERRE: invalid Montreal shoreline");
        rows_.resize(h_);
        for(auto& row:rows_){
            uint16_t count{};Read(land,count);
            if(!count||count>w_)throw std::runtime_error("TERRE: invalid Montreal row");
            row.resize(count);uint16_t previous{};
            for(auto& run:row){Read(land,run.end);Read(land,run.zone);
                if(run.end<=previous||run.end>w_||(run.zone&7u)>5u||run.zone>12u)throw std::runtime_error("TERRE: corrupt Montreal run");
                previous=run.end;}
            if(previous!=w_)throw std::runtime_error("TERRE: incomplete Montreal row");
        }
        std::ifstream dem(dir/"montreal_dtm.geo",std::ios::binary);
        Read(dem,magic);Read(dem,zw_);Read(dem,zh_);Read(dem,zwest_);Read(dem,zsouth_);Read(dem,zeast_);Read(dem,znorth_);
        if(std::string_view(magic,7)!="OASDEM1"||!zw_||!zh_||uint64_t(zw_)*zh_>20000000u||zeast_<=zwest_||znorth_<=zsouth_)
            throw std::runtime_error("TERRE: invalid Montreal DTM");
        elevation_.resize(size_t(zw_)*zh_);
        for(auto& z:elevation_){Read(dem,z);maxHeight_=std::max(maxHeight_,double(z));}
    }
    double MaximumHeight()const{return maxHeight_;}
    uint64_t Fingerprint()const{return hash_;}
    // Enumerate the measured land mask exactly, including narrow runs
    // whose centre is outside the island.
    template<class Visit> void LandRuns(Visit visit)const{
        const double dx=(east_-west_)/w_,dz=(north_-south_)/h_;
        for(size_t j=0;j<rows_.size();++j){
            double left=west_;
            for(auto r:rows_[j]){
                const double right=west_+double(r.end)*dx;
                if((r.zone&7u)>=1u&&(r.zone&7u)<=4u)
                    visit(left,right,south_+double(j)*dz,south_+double(j+1)*dz);
                left=right;
            }
        }
    }
    uint8_t Zone(double x,double z)const{
        if(x<west_||x>=east_||z<south_||z>=north_)return 0;
        const auto i=uint16_t((x-west_)*w_/(east_-west_));
        const auto j=size_t((z-south_)*h_/(north_-south_));
        const auto& row=rows_[j];
        const auto run=std::upper_bound(row.begin(),row.end(),i,[](uint16_t v,const Run& r){return v<r.end;});
        return run==row.end()?0:run->zone;
    }
    std::optional<double> Height(double lat,double lon)const{
        if(lat<zsouth_||lat>znorth_||lon<zwest_||lon>=zeast_)return {};
        const double x=(lon-zwest_)*zw_/(zeast_-zwest_)-.5,y=(znorth_-lat)*zh_/(znorth_-zsouth_)-.5;
        const auto i=int64_t(std::floor(x)),j=int64_t(std::floor(y));
        const auto z=[&](int64_t a,int64_t b){return elevation_[size_t(std::clamp<int64_t>(b,0,zh_-1))*zw_+size_t(std::clamp<int64_t>(a,0,zw_-1))];};
        const auto a=z(i,j),b=z(i+1,j),c=z(i,j+1),d=z(i+1,j+1);
        if(a==-32768||b==-32768||c==-32768||d==-32768)return {};
        return std::lerp(std::lerp(double(a),double(b),x-i),std::lerp(double(c),double(d),x-i),y-j);
    }
};
}
