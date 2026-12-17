#pragma once
#include "EarthAtlas.h"
namespace OASIS {
class EarthRoadMask {
    std::vector<uint8_t> bits_;
public:
    uint32_t width{},height{};
    double west{},south{},east{},north{};
    uint64_t fingerprint{14695981039346656037ull};
    explicit EarthRoadMask(const std::filesystem::path& file){
        std::ifstream in(file,std::ios::binary);
        char magic[8]{};in.read(magic,8);
        auto read=[&](auto& v){in.read(reinterpret_cast<char*>(&v),sizeof(v));};
        read(width);read(height);read(west);read(south);read(east);read(north);
        if(!in||std::string_view(magic,6)!="OASRD2"||width!=4096||height!=4096||
           west!=-30000.||east!=20000.||south!=-16000.||north!=26000.)throw std::runtime_error("Invalid Montreal road mask");
        bits_.resize((size_t(width)*height+7)/8);
        in.read(reinterpret_cast<char*>(bits_.data()),std::streamsize(bits_.size()));
        if(!in)throw std::runtime_error("Truncated Montreal road mask");
        for(const auto b:bits_){fingerprint^=b;fingerprint*=1099511628211ull;}
    }
    bool Pixel(size_t i)const{return (bits_[i/8]>>(i%8))&1u;}
    bool At(double x,double z)const{
        if(x<west||x>=east||z<south||z>=north)return false;
        const auto i=size_t((x-west)*width/(east-west)),j=size_t((z-south)*height/(north-south));
        return Pixel(j*width+i);
    }
};
inline std::unique_ptr<const EarthRoadMask> ActiveEarthRoadMask;
}
