#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <vector>
#include <stop_token>
#include <numbers>
#include "WorldCoordinates.h"
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/mman.h>
#include <unistd.h>
#endif

#include "World50Cache.h"
#include "ReliefCables.h"
#include "World50Snake.h"
#include "HydroReach.h"
namespace OASIS {
// One immutable mapping. The OS pages in only the regions touched by the atlas.
// A build publishes its locator only after the archive footer is committed.
class EarthWorld50 {
    World50Cache cache_;
    std::unique_ptr<ReliefCables> cables_;
    std::unique_ptr<HydroReach> hydro_;
    struct Mapping {
        const uint8_t* bytes{};
        size_t length{};
        Mapping()=default;
        Mapping(const Mapping&)=delete;
        void Open(const std::filesystem::path& path){
            length=size_t(std::filesystem::file_size(path));
            if(!length)return;
#ifdef _WIN32
            auto f=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
            if(f==INVALID_HANDLE_VALUE)throw std::runtime_error("Cannot open world50.bin");
            auto m=CreateFileMappingW(f,nullptr,PAGE_READONLY,0,0,nullptr);
            CloseHandle(f);
            if(m){
                bytes=static_cast<const uint8_t*>(MapViewOfFile(m,FILE_MAP_READ,0,0,0));
                CloseHandle(m);
            }
#else
            const int f=open(path.c_str(),O_RDONLY);
            if(f<0)throw std::runtime_error("Cannot open world50.bin");
            auto p=mmap(nullptr,length,PROT_READ,MAP_PRIVATE,f,0);
            close(f);
            if(p!=MAP_FAILED)bytes=static_cast<const uint8_t*>(p);
#endif
            if(!bytes)throw std::runtime_error("Cannot map world50.bin");
        }
        ~Mapping(){
            if(!bytes)return;
#ifdef _WIN32
            UnmapViewOfFile(bytes);
#else
            munmap(const_cast<uint8_t*>(bytes),length);
#endif
        }
    } file_;
    std::unique_ptr<Snake::Archive> snake_; // joins the reader before unmapping
    template<class T> static T Read(const uint8_t* p){
        T v;std::memcpy(&v,p,sizeof(v));return v;
    }
public:
    struct Tile {
        uint32_t w{},h{};
        double west{},south{},east{},north{};
        const uint8_t* biomes{};
        World50Cache* cache{};
        size_t bytes{};
        bool pyramid{},spatial{};
        Lean::Entry* variant{};
        uint64_t firstBlock{};
        uint64_t epoch{};
        const Tile* prior{};
        const WorldCachePage& Block(unsigned x,unsigned y)const{
            static const WorldCachePage fallback{};
            if(variant&&variant->failed)return fallback;
            try{return cache->Get(biomes,bytes,w,h,x,y,pyramid,spatial,firstBlock,int(south),int(west));}
            catch(const std::exception&){
                if(!variant)throw;
                Lean::state.Reject(*variant);
                return fallback;
            }
        }
        unsigned Local(unsigned x,unsigned y)const{
            return (y%WorldBlock)*std::min(WorldBlock,w-x/WorldBlock*WorldBlock)+x%WorldBlock;
        }
        uint8_t Label(size_t cell)const{
            if(!cache)return biomes[cell];
            const auto x=unsigned(cell%w),y=unsigned(cell/w);
            return Block(x,y).cover[Local(x,y)];
        }
        float Z(int i,int j)const{
            if(cache)return Block(i,j).Elevation(Local(i,j));
            return float(Read<int16_t>(biomes+size_t(w)*h+2*(size_t(j)*w+i)));
        }
        // WorldCover labels don't encode river submasks.
        uint64_t River(size_t)const{return 0;}
    };
    struct Sample {float height,weight;uint8_t label;};
private:
    std::unique_ptr<std::atomic<const Tile*>[]> live_;
    uint64_t nextBlock_{};
public:
    // File IDs 2 and 3 were shipped before the four middle passes.
    static constexpr unsigned PrismRank(unsigned id){
        constexpr unsigned rank[]={0,1,6,7,2,3,4,5};
        return id<8?rank[id]:0;
    }
    struct Degree {
        Mapping file;
        Tile tile;
        unsigned key{},level{};
        void Open(const std::filesystem::path& path,unsigned id,unsigned stage,uint32_t crc){
            file.Open(path);
            const auto p=file.bytes;
            const auto size=file.length;
            if(size<60||World50CRC(p,size)!=crc||std::memcmp(p,"OASW50Z3",8))
                throw std::runtime_error("Prisme degree CRC");
            int lat=Read<int16_t>(p+8),lon=Read<int16_t>(p+10);
            unsigned w=Read<uint32_t>(p+12),h=Read<uint32_t>(p+16);
            const auto r=p+36;
            if(lat< -90||lat>=90||lon< -180||lon>=180||!w||w>h||
               h!=uint32_t(std::ceil(Planet::Radius*std::numbers::pi/180./50.))||
               Read<uint16_t>(p+22)!=WorldBlock||unsigned(Key(lat,lon))!=id||!PrismRank(stage)||
               std::memcmp(p+8,r,4)||std::memcmp(p+28,r+4,8)||
               60ull+Read<uint32_t>(r+12)+Read<uint32_t>(r+16)!=size||
               World50CRC(r+24,size-60,World50CRC(r,20))!=Read<uint32_t>(r+20))
                throw std::runtime_error("Prisme degree header");
            key=id;level=stage;
            tile={w,h,double(lon),double(lat),lon+1.,lat+1.,r,nullptr,size-36};
        }
    };
    void Live(){
        cache_.SetPrism();
        live_=std::make_unique<std::atomic<const Tile*>[]>(180*360);
    }
    void Publish(Degree& d,uint64_t epoch){
        auto& t=d.tile;
        t.epoch=epoch;t.prior=live_[d.key].load();
        t.firstBlock=nextBlock_;
        nextBlock_+=uint64_t((t.w+WorldBlock-1)/WorldBlock)*((t.h+WorldBlock-1)/WorldBlock);
        t.cache=&cache_;
        live_[d.key].store(&t);
    }
private:
    std::vector<Tile> tiles_;
    static int Key(int lat,int lon){return (lat+90)*360+(lon+540)%360;}
    static std::filesystem::path Path(const std::filesystem::path& dir){
        std::ifstream locator(dir/"world50.path",std::ios::binary);
        std::string name;
        if(std::getline(locator,name)&&!name.empty())return std::filesystem::path(std::u8string(name.begin(),name.end()));
        if(std::filesystem::exists(dir/"world50.gpu"))return dir/"world50.gpu";
        const auto local=dir/"world50.bin";
        if(std::filesystem::exists(local))return local;
#ifdef _WIN32
        if(const auto p=_wgetenv(L"OASIS_WORLD50"))return p;
        if(const auto p=_wgetenv(L"LOCALAPPDATA"))return std::filesystem::path(p)/"OASIS"/"world50.bin";
#else
        if(const auto p=std::getenv("OASIS_WORLD50"))return p;
        if(const auto p=std::getenv("HOME"))return std::filesystem::path(p)/"OASIS"/"world50.bin";
#endif
        return local;
    }
public:
    bool Empty()const{return !live_&&tiles_.empty();}
    void Load(const std::filesystem::path& dir,uint64_t& fingerprint,double& maximum){
        const auto path=Path(dir);
        if(!std::filesystem::exists(path))return;
        file_.Open(path);
        if(file_.length>=8&&(!std::memcmp(file_.bytes,"OASW50Z2",8)||!std::memcmp(file_.bytes,"OASW50Z3",8))){
            LoadCompressed(fingerprint,maximum);
            return;
        }
        if(path.extension()==".gpu")throw std::runtime_error("Invalid World50 archive");
        const auto rows=uint32_t(std::ceil(Planet::Radius*std::numbers::pi/180./50.));
        for(size_t pos=0;file_.length-pos>=32;){
            const auto p=file_.bytes+pos;
            const int lat=Read<int16_t>(p+8),lon=Read<int16_t>(p+10);
            const auto w=Read<uint32_t>(p+12),h=Read<uint32_t>(p+16);
            if(std::memcmp(p,"OASW50V1",8)||lat< -90||lat>=90||lon< -180||lon>=180||
               !w||w>h||h!=rows)throw std::runtime_error("Invalid world50 record");
            pos+=32;
            const size_t size=3ull*w*h;
            if(file_.length-pos<size)break;
            if(Empty())tiles_.resize(180*360);
            auto& t=tiles_[Key(lat,lon)];
            if(t.biomes)throw std::runtime_error("Duplicate world50 tile");
            t={w,h,double(lon),double(lat),lon+1.,lat+1.,file_.bytes+pos};
            maximum=std::max(maximum,double(Read<int16_t>(p+20)));
            for(unsigned i=0;i<32;++i){fingerprint^=p[i];fingerprint*=1099511628211ull;}
            pos+=size;
        }
    }
    static bool Supports(const void* header){
        return !std::memcmp(header,"OASW50N1",8)||!std::memcmp(header,"OASW50Z2",8)||!std::memcmp(header,"OASW50Z3",8)||
               !std::memcmp(header,"OASW50S1",8)||!std::memcmp(header,"W50DICT1",8)||FindDecoder(header);
    }
    void LoadSnake(Lean::Entry& variant,const EarthWorld50* reference,std::stop_token stop){
        if(!reference||std::memcmp(reference->file_.bytes,"OASW50Z3",8))throw std::runtime_error("Missing Snake source");
        const auto size=file_.length-20;
        const auto* end=file_.bytes+size;
        Snake::Require(!std::memcmp(end,"W50READY",8)&&Read<uint64_t>(end+12)==size);
        const auto count=Read<uint32_t>(end+8);
        Snake::Require(count&&count==Read<uint32_t>(reference->file_.bytes+reference->file_.length-12));
        auto archive=std::make_unique<Snake::Archive>(variant);
        std::vector<bool> seen(180*360);
        size_t pos=0;
        for(unsigned i=0;i<count;++i){
            if(stop.stop_requested())throw std::runtime_error("Snake indexing cancelled");
            Snake::Require(size-pos>=36);
            const auto* p=file_.bytes+pos;
            const int lat=Read<int16_t>(p+8),lon=Read<int16_t>(p+10);
            const auto w=Read<uint32_t>(p+12),h=Read<uint32_t>(p+16),length=Read<uint32_t>(p+24);
            Snake::Require(!std::memcmp(p,"OASW50N1",8)&&lat>=-90&&lat<90&&lon>=-180&&lon<180&&
                           Read<uint16_t>(p+22)==WorldBlock&&length<=size-pos-36&&!seen[Key(lat,lon)]);
            const auto* source=reference->Get(lat,lon);
            Snake::Require(source&&source->w==w&&source->h==h&&int(w)==Snake::Width(lat,int(h)));
            // The Z3 digest sits directly before the immutable tile payload.
            archive->Add({lat,lon,0,0,int(w),int(h)},p+36,length,Read<uint64_t>(source->biomes-8));
            seen[Key(lat,lon)]=true;
            pos+=36+length;
            Lean::state.indexPercent=int(100*pos/size);
        }
        Snake::Require(pos==size);
        variant.world=reference;
        variant.segments=archive->total;
        variant.cables=&archive->basis;
        variant.type=Lean::Surface::Snake;
        variant.name="WORLD50SNAKE";
        archive->Start();
        snake_=std::move(archive);
    }
    void LoadLean(const std::filesystem::path& path,Lean::Entry& variant,double& maximum,
                  const EarthWorld50* reference,std::stop_token stop={}){
        uint64_t ignored=0;
        file_.Open(path);
        if(file_.length<56||!Supports(file_.bytes))throw std::runtime_error("Lean World50 format");
        if(!std::memcmp(file_.bytes,"OASW50N1",8))return LoadSnake(variant,reference,stop);
        cache_.SetDecoder(FindDecoder(file_.bytes));
        LoadCompressed(ignored,maximum,true,stop);
        if(!std::memcmp(file_.bytes,"W50DICT1OASW50R4",16))variant.name="COURBES324";
        if(hydro_){
            if(!reference)throw std::runtime_error("Missing H1 navigation source");
            variant.world=reference;
            variant.hydro=hydro_.get();
            variant.name="VALJ BERGES";
        }
        if(cables_){
            if(!reference)throw std::runtime_error("Missing C1 navigation source");
            // Do not route physics or a single height query through the vector file.
            variant.world=reference;
            variant.cables=cables_.get();
            variant.segments=uint32_t(cables_->segments.size());
        }
        for(size_t i=0;i<tiles_.size();++i){
            auto& t=tiles_[i];
            if(reference){
                const auto& other=reference->tiles_[i];
                if(t.w!=other.w||t.h!=other.h)throw std::runtime_error("World50 coverage mismatch");
            }
            if(t.biomes)t.variant=&variant;
        }
    }
    void LoadCompressed(uint64_t& fingerprint,double& maximum,bool progress=false,std::stop_token stop={}){
        const auto end=file_.length;
        if(end<20)throw std::runtime_error("Missing World50 footer");
        const auto footer=file_.bytes+end-20;
        if(std::memcmp(footer,"W50READY",8)||Read<uint64_t>(footer+12)!=end-20)
            throw std::runtime_error("Incomplete World50 archive");
        const auto start=file_.bytes;
        const bool shared=!std::memcmp(start,"W50DICT1",8);
        const auto tag=shared?start+8:start;
        size_t pos=0,limit=end-20;
        bool placements=false;
        uint32_t directoryCRC=0;
        if(shared){
            // Prefix, arbitrary dictionary, tile records, directory CRC, W50READY.
            if(limit<36)throw std::runtime_error("Missing World50 dictionary");
            limit-=4;
            auto decoder=FindGlobalDecoder(tag);
            const auto size=Read<uint64_t>(start+16);
            const auto flags=Read<uint32_t>(start+24);
            const bool cables=progress&&flags==1&&!std::memcmp(tag,"OASW50C1",8);
            const bool hydro=progress&&flags==1&&!std::memcmp(tag,"OASW50H1",8);
            if((!decoder&&!cables&&!hydro)||flags>1||!size||size>limit-32)
                throw std::runtime_error("Invalid World50 dictionary header");
            placements=flags==1;
            uint32_t crc=0;
            for(size_t n=0;n<size;){
                if(stop.stop_requested())throw std::runtime_error("World50 indexing cancelled");
                const size_t chunk=std::min<size_t>(size_t(size)-n,1u<<20);
                crc=World50CRC(start+32+n,chunk,crc);
                n+=chunk;
                if(progress)Lean::state.indexPercent=int(100*n/limit);
            }
            if(World50CRC(start,28,crc)!=Read<uint32_t>(start+28))
                throw std::runtime_error("World50 dictionary CRC mismatch");
            const std::span<const uint8_t> bytes(start+32,size_t(size));
            if(cables)cables_=std::make_unique<ReliefCables>(bytes,stop);
            else if(hydro)hydro_=std::make_unique<HydroReach>(bytes,stop);
            else cache_.SetGlobal(decoder,WorldDictionary(bytes),placements);
            pos=32+size_t(size);
        }
        tiles_.resize(180*360);
        unsigned count=0;
        uint64_t blockCount=0;
        for(;pos<limit;){
            if(stop.stop_requested())throw std::runtime_error("World50 indexing cancelled");
            if(limit-pos<36)throw std::runtime_error("Truncated World50 header");
            const auto p=file_.bytes+pos;
            const int lat=Read<int16_t>(p+8),lon=Read<int16_t>(p+10);
            const auto w=Read<uint32_t>(p+12),h=Read<uint32_t>(p+16);
            const auto length=Read<uint32_t>(p+24);
            if(std::memcmp(p,tag,8)||lat< -90||lat>=90||lon< -180||lon>=180||!w||w>h||
               h!=uint32_t(std::ceil(Planet::Radius*std::numbers::pi/180./50.))||
               Read<uint16_t>(p+22)!=WorldBlock||length>limit-pos-36||
               (placements?length!=0:length<World50Cache::Entry*((w+WorldBlock-1)/WorldBlock)*((h+WorldBlock-1)/WorldBlock)))
                throw std::runtime_error("Invalid World50 tile");
            auto& t=tiles_[Key(lat,lon)];
            if(t.biomes)throw std::runtime_error("Duplicate World50 tile");
            t={w,h,double(lon),double(lat),lon+1.,lat+1.,p+36,&cache_,length,p[7]=='3'||p[6]=='S',p[6]=='S'};
            t.firstBlock=blockCount;
            blockCount+=uint64_t((w+WorldBlock-1)/WorldBlock)*((h+WorldBlock-1)/WorldBlock);
            if(shared)directoryCRC=World50CRC(p,36,directoryCRC);
            for(unsigned i=0;i<36;++i){fingerprint^=p[i];fingerprint*=1099511628211ull;}
            maximum=std::max(maximum,double(Read<int16_t>(p+20)));
            pos+=36+size_t(length);++count;
            if(progress)Lean::state.indexPercent=int(100*pos/limit);
        }
        if(shared&&directoryCRC!=Read<uint32_t>(start+limit))
            throw std::runtime_error("World50 dictionary tile directory CRC mismatch");
        if(!count||count!=Read<uint32_t>(footer+8))throw std::runtime_error("World50 count mismatch");
    }
    const Tile* Get(int lat,int lon,uint64_t epoch=UINT64_MAX)const{
        if(Empty()||lat< -90||lat>=90)return nullptr;
        if(live_){
            auto t=live_[Key(lat,lon)].load();
            while(t&&t->epoch>epoch)t=t->prior;
            return t;
        }
        const auto& t=tiles_[Key(lat,lon)];
        return t.biomes?&t:nullptr;
    }
    bool Intersects(double west,double south,double east,double north)const{
        if(Empty())return false;
        for(int j=std::max(-90,int(std::floor(south)));j<=std::min(89,int(std::floor(north)));++j)
            for(int i=int(std::floor(west));i<=int(std::floor(east));++i)
                if(Get(j,i))return true;
        return false;
    }
    Sample At(double lat,double lon,double parentDegrees,uint64_t epoch=UINT64_MAX)const{
        if(Empty())return {};
        const int j=std::min(89,int(std::floor(lat))),i=int(std::floor(lon));
        const auto* t=Get(j,i,epoch);
        if(!t)return {};
        const double u=lon-i,v=j+1.-lat;
        const double x=u*t->w,y=v*t->h;
        const auto cell=size_t(std::min(int(t->h)-1,int(y)))*t->w+size_t(std::min(int(t->w)-1,int(x)));
        // Interpolate across degree boundaries in both directions. Adjacent
        // latitude bands may have different numbers of columns.
        const auto row=[&](int r){
            const auto* g=t;
            if(r<0||r>=int(t->h)){
                if(auto other=Get(j+(r<0?1:-1),i,epoch)){
                    g=other;r=r<0?int(g->h)-1:0;
                }else r=std::clamp(r,0,int(g->h)-1);
            }
            const auto a=u*g->w-.5;
            const int k=int(std::floor(a));
            const auto z=[&](int col){
                if(col>=0&&col<int(g->w))return g->Z(col,r);
                if(auto other=Get(int(g->south),i+(col<0?-1:1),epoch))
                    return other->Z(col<0?int(other->w)-1:0,r);
                return g->Z(col<0?0:int(g->w)-1,r);
            };
            return std::lerp(z(k),z(k+1),float(a-k));
        };
        const int k=int(std::floor(y-.5));
        const float height=std::lerp(row(k),row(k+1),float(y-.5-k));
        // Same one-parent-cell transition as visit charts, only where data end.
        const double dx=std::min(u,1.-u)*std::cos(lat*std::numbers::pi/180.),dy=std::min(v,1.-v);
        const int a=i+(u<.5?-1:1),b=j+(v<.5?1:-1);
        double edge=parentDegrees;
        if(dx<edge&&!Get(j,a,epoch))edge=dx;
        if(dy<edge&&!Get(b,i,epoch))edge=dy;
        if(std::max(dx,dy)<edge&&!Get(b,a,epoch))edge=std::max(dx,dy);
        const auto f=edge/parentDegrees;
        return {height,float(f*f*(3.-2.*f)),t->Label(cell)};
    }
};
}
