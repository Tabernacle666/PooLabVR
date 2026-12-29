#pragma once
#include "World50Gpu.h"
#include "World50Dictionary.h"
#include "World50Spatial.h"
#include "LeanStatus.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <cstring>
#include <future>
#include <list>
#include <optional>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <unordered_map>
#include <vector>
#ifdef _WIN32
#include <windows.h>
#endif

namespace OASIS {
using WorldDecoder=void(*)(const uint8_t*,unsigned,unsigned,unsigned,unsigned,WorldPixels&);
}
#if __has_include("World50Additional.h")
#include "World50Additional.h"
#else
namespace OASIS {
inline WorldDecoder FindDecoder(const void*){return nullptr;}
inline WorldGlobalDecoder FindGlobalDecoder(const void*){return nullptr;}
}
#endif
namespace OASIS {
struct WorldCachePage : WorldPixels {
    std::unique_ptr<float[]> precise;
    float Elevation(unsigned i)const{return precise?precise[i]:float(height[i]);}
};
class World50Cache {
    WorldDecoder decoder_{};
    WorldGlobalDecoder global_{};
    WorldDictionary dictionary_;
    bool globalPlacements_{},prism_{};
    using Pixels=std::shared_ptr<WorldCachePage>;
    using Order=std::list<uint64_t>;
    struct Item {Pixels pixels;Order::iterator position;};
    struct Shard {
        std::mutex lock;
        Order age;
        std::unordered_map<uint64_t,Item> decoded;
        std::unordered_map<uint64_t,std::shared_future<Pixels>> pending;
    };
    std::vector<Shard> shards_{std::max(1u,std::thread::hardware_concurrency())};
    std::mutex extensionLock_; // Existing third-party decoders may use shared scratch.
    inline static std::atomic<uint64_t> generation_{};
    const uint64_t id_=++generation_;
#ifdef _WIN32
    HANDLE low_=CreateMemoryResourceNotification(LowMemoryResourceNotification);
#endif
    // Release only in response to actual OS memory pressure. A reader keeps
    // the last sampled block alive across adjacent height and cover queries.
    void Reclaim(){
#ifdef _WIN32
        BOOL low=FALSE;
        if(!low_||!QueryMemoryResourceNotification(low_,&low)||!low)return;
        for(auto& bucket:shards_){
            std::lock_guard guard(bucket.lock);
            while(!bucket.age.empty()){
                if(!QueryMemoryResourceNotification(low_,&low)||!low)return;
                bucket.decoded.erase(bucket.age.back());bucket.age.pop_back();
            }
        }
#endif
    }
public:
    ~World50Cache(){
#ifdef _WIN32
        if(low_)CloseHandle(low_);
#endif
    }
    void SetPrism(){
        global_=FindGlobalDecoder("OASW50P4");
        if(!global_)throw std::runtime_error("Missing Prisme P4 decoder");
        globalPlacements_=prism_=true;
    }
    void SetDecoder(WorldDecoder decoder){decoder_=decoder;}
    void SetGlobal(WorldGlobalDecoder decoder,WorldDictionary dictionary,bool placements){
        global_=decoder;dictionary_=dictionary;globalPlacements_=placements;
    }
    static constexpr size_t Entry=12;
    const WorldCachePage& Get(const uint8_t* index,size_t length,unsigned w,unsigned h,unsigned x,unsigned y,
                           bool pyramid,bool spatial,uint64_t firstBlock,int lat,int lon){
        const unsigned nx=(w+WorldBlock-1)/WorldBlock,ny=(h+WorldBlock-1)/WorldBlock;
        const unsigned bx=x/WorldBlock,by=y/WorldBlock;
        const uint64_t key=firstBlock+by*nx+bx;
        struct Hot {uint64_t id{},key{};Pixels pixels;};
        thread_local Hot hot;
        if(hot.id==id_&&hot.key==key)return *hot.pixels;
        auto& shard=shards_[key%shards_.size()];
        std::optional<std::promise<Pixels>> producer;
        std::shared_future<Pixels> waiting;
        {
            std::lock_guard guard(shard.lock);
            if(auto it=shard.decoded.find(key);it!=shard.decoded.end()){
                shard.age.splice(shard.age.begin(),shard.age,it->second.position);
                hot={id_,key,it->second.pixels};
                return *hot.pixels;
            }
            if(auto it=shard.pending.find(key);it!=shard.pending.end())waiting=it->second;
            else{
                producer.emplace();
                shard.pending.emplace(key,producer->get_future().share());
            }
        }
        // Never hold the LRU lock while waiting, faulting mapped pages, checking
        // CRCs or decoding. A key has one producer per immutable archive.
        if(!producer){
            hot={id_,key,waiting.get()};
            return *hot.pixels;
        }
        Pixels pixels;
        try{
            Reclaim();
            const uint8_t* data=nullptr;
            uint16_t a=0,b=0;
            if(!globalPlacements_){
                const auto header=index+Entry*(by*nx+bx);
                uint32_t offset,crc;
                std::memcpy(&offset,header,4);std::memcpy(&a,header+4,2);
                std::memcpy(&b,header+6,2);std::memcpy(&crc,header+8,4);
                const size_t pos=Entry*nx*ny+offset;
                if(!a||(!b&&!spatial&&!decoder_&&!global_)||pos+a+b>length||World50CRC(index+pos,a+b)!=crc)
                    throw std::runtime_error("Invalid World50 block");
                data=index+pos;
            }
            const unsigned width=std::min(WorldBlock,w-bx*WorldBlock);
            const unsigned height=std::min(WorldBlock,h-by*WorldBlock);
            pixels.reset(new WorldCachePage);
            if(global_){
                const auto dict=prism_?WorldDictionary(std::span<const uint8_t>(index,length)):dictionary_;
                const WorldBlockContext context{dict,key,lat,lon,w,h,bx,by,globalPlacements_,&pixels->precise,prism_};
                std::lock_guard extension(extensionLock_);
                global_(context,data,a,b,width,height,*pixels);
            }else if(decoder_){
                std::lock_guard extension(extensionLock_);
                decoder_(data,a,b,width,height,*pixels);
            }else if(spatial&&!b){
                Spatial::Decode(data,a,width,height,*pixels);
                ++Lean::state.packed;
            }else{
                if(pyramid&&(a<2||data[0]>=17*8))throw std::runtime_error("Invalid World50 Z3 header");
                DecodeWorldGPU(data+unsigned(pyramid),a-unsigned(pyramid),b,width,height,
                               *pixels,pyramid?data[0]:WorldLegacy);
            }
            std::lock_guard guard(shard.lock);
            shard.age.push_front(key);
            try{shard.decoded.emplace(key,Item{pixels,shard.age.begin()});}
            catch(...){shard.age.pop_front();throw;}
            shard.pending.erase(key);
            ++Lean::state.blocks;
        }catch(...){
            std::lock_guard guard(shard.lock);
            shard.pending.erase(key);
            producer->set_exception(std::current_exception());
            throw;
        }
        producer->set_value(pixels);
        hot={id_,key,std::move(pixels)};
        return *hot.pixels;
    }
};
}
