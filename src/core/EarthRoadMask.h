#pragma once
#include "EarthAtlas.h"
#include <unordered_map>
namespace OASIS {
class EarthRoadMask {
    std::vector<uint8_t> bits_;
public:
    struct Segment {
        double ax,az,bx,bz;
        uint8_t kind;
        double HalfWidth()const{constexpr double w[]{5.4,2.8,5.,4.25,3.5,3.};return w[kind];}
    };
private:
    std::vector<Segment> vectors_;
    std::unordered_map<uint64_t,std::vector<uint32_t>> buckets_;
    static constexpr double Bucket=100.;
    static uint64_t Address(int x,int z){return uint64_t(uint32_t(x))<<32|uint32_t(z);}
    static int Index(double x){return int(std::floor(x/Bucket));}
    void LoadVectors(const std::filesystem::path& file){
        if(!std::filesystem::exists(file))return;
        std::ifstream in(file,std::ios::binary);char magic[8]{};uint32_t count{};
        in.read(magic,8);in.read(reinterpret_cast<char*>(&count),4);
        if(!in||std::string_view(magic,7)!="OASVEC1"||count>1000000u)throw std::runtime_error("Invalid Montreal road vectors");
        vectors_.reserve(count);
        for(uint32_t i=0;i<count;++i){
            int32_t xy[4]{};uint8_t kind{};
            in.read(reinterpret_cast<char*>(xy),sizeof(xy));in.read(reinterpret_cast<char*>(&kind),1);
            if(!in||kind>5)throw std::runtime_error("Truncated Montreal road vectors");
            const auto* p=reinterpret_cast<const uint8_t*>(xy);
            for(size_t j=0;j<sizeof(xy);++j){fingerprint^=p[j];fingerprint*=1099511628211ull;}
            fingerprint^=kind;fingerprint*=1099511628211ull;
            Segment seg{xy[0]*.25,xy[1]*.25,xy[2]*.25,xy[3]*.25,kind};vectors_.push_back(seg);
            const auto w=seg.HalfWidth()+.25;
            for(int x=Index(std::min(seg.ax,seg.bx)-w);x<=Index(std::max(seg.ax,seg.bx)+w);++x)
                for(int z=Index(std::min(seg.az,seg.bz)-w);z<=Index(std::max(seg.az,seg.bz)+w);++z)buckets_[Address(x,z)].push_back(i);
        }
    }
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
        LoadVectors(file.parent_path()/"montreal_roads.vec");
    }
    bool Pixel(size_t i)const{return (bits_[i/8]>>(i%8))&1u;}
    bool HasVectors()const{return !vectors_.empty();}
    size_t VectorCount()const{return vectors_.size();}
    template<class Emit> void Visit(double x0,double z0,double x1,double z1,Emit emit)const{
        std::vector<uint32_t> ids;
        for(int x=Index(x0);x<=Index(x1);++x)for(int z=Index(z0);z<=Index(z1);++z)
            if(auto it=buckets_.find(Address(x,z));it!=buckets_.end())
                ids.insert(ids.end(),it->second.begin(),it->second.end());
        std::sort(ids.begin(),ids.end());ids.erase(std::unique(ids.begin(),ids.end()),ids.end());
        for(auto i:ids){
            const auto& s=vectors_[i];const double w=s.HalfWidth()+.25;
            if(std::max(s.ax,s.bx)+w>=x0&&std::min(s.ax,s.bx)-w<=x1&&
               std::max(s.az,s.bz)+w>=z0&&std::min(s.az,s.bz)-w<=z1)emit(s);
        }
    }
    bool At(double x,double z)const{
        if(x<west||x>=east||z<south||z>=north)return false;
        if(HasVectors()){
            const auto it=buckets_.find(Address(Index(x),Index(z)));if(it==buckets_.end())return false;
            for(auto i:it->second){
                const auto& s=vectors_[i];const double dx=s.bx-s.ax,dz=s.bz-s.az;
                const double d2=dx*dx+dz*dz;if(d2==0.)continue;
                const double t=std::clamp(((x-s.ax)*dx+(z-s.az)*dz)/d2,0.,1.);
                if(std::hypot(x-s.ax-t*dx,z-s.az-t*dz)<=s.HalfWidth())return true;
            }
            return false;
        }
        const auto i=size_t((x-west)*width/(east-west)),j=size_t((z-south)*height/(north-south));
        return Pixel(j*width+i);
    }
};
inline std::unique_ptr<const EarthRoadMask> ActiveEarthRoadMask;
}
