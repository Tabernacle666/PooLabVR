#pragma once
#include "World50Gpu.h"
#include "World50Dictionary.h"
#include "World50Spatial.h"
#include "LeanStatus.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <cstring>
#include <list>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <unordered_map>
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
class World50Cache {
    WorldDecoder decoder_{};
    WorldGlobalDecoder global_{};
    WorldDictionary dictionary_;
    bool globalPlacements_{};
    using Pixels=std::shared_ptr<WorldPixels>;
    using Order=std::list<uint64_t>;
    struct Item {Pixels pixels;Order::iterator position;};
    std::mutex lock_;
    Order age_;
    std::unordered_map<uint64_t,Item> decoded_;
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
        while(!age_.empty()&&low_&&QueryMemoryResourceNotification(low_,&low)&&low){
            decoded_.erase(age_.back());age_.pop_back();
        }
#endif
    }
public:
    ~World50Cache(){
#ifdef _WIN32
        if(low_)CloseHandle(low_);
#endif
    }
    void SetDecoder(WorldDecoder decoder){decoder_=decoder;}
    void SetGlobal(WorldGlobalDecoder decoder,WorldDictionary dictionary,bool placements){
        global_=decoder;dictionary_=dictionary;globalPlacements_=placements;
    }
    static constexpr size_t Entry=12;
    const WorldPixels& Get(const uint8_t* index,size_t length,unsigned w,unsigned h,unsigned x,unsigned y,
                           bool pyramid,bool spatial,uint64_t firstBlock,int lat,int lon){
        const unsigned nx=(w+WorldBlock-1)/WorldBlock,ny=(h+WorldBlock-1)/WorldBlock;
        const unsigned bx=x/WorldBlock,by=y/WorldBlock;
        const uint64_t key=firstBlock+by*nx+bx;
        struct Hot {uint64_t id{},key{};Pixels pixels;};
        thread_local Hot hot;
        if(hot.id==id_&&hot.key==key)return *hot.pixels;
        std::lock_guard guard(lock_);
        auto it=decoded_.find(key);
        if(it==decoded_.end()){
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
            Reclaim();
            Pixels pixels(new WorldPixels);
            if(global_){
                const WorldBlockContext context{dictionary_,key,lat,lon,w,h,bx,by,globalPlacements_};
                global_(context,data,a,b,width,height,*pixels);
            }else if(decoder_){
                decoder_(data,a,b,width,height,*pixels);
            }else if(spatial&&!b){
                Spatial::Decode(data,a,width,height,*pixels);
                ++Lean::state.packed;
            }else{
                if(pyramid&&(a<2||data[0]>=17*8))throw std::runtime_error("Invalid World50 Z3 header");
                DecodeWorldGPU(data+unsigned(pyramid),a-unsigned(pyramid),b,width,height,
                               *pixels,pyramid?data[0]:WorldLegacy);
            }
            ++Lean::state.blocks;
            age_.push_front(key);
            it=decoded_.emplace(key,Item{pixels,age_.begin()}).first;
        }else age_.splice(age_.begin(),age_,it->second.position);
        hot={id_,key,it->second.pixels};
        return *hot.pixels;
    }
};
}
