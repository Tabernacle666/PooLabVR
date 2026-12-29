#pragma once
#include "World50Gpu.h"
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
namespace OASIS {inline WorldDecoder FindDecoder(const void*){return nullptr;}}
#endif
namespace OASIS {
class World50Cache {
    WorldDecoder decoder_{};
    using Pixels=std::shared_ptr<WorldPixels>;
    using Order=std::list<const uint8_t*>;
    struct Item {Pixels pixels;Order::iterator position;};
    std::mutex lock_;
    Order age_;
    std::unordered_map<const uint8_t*,Item> decoded_;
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
    static uint32_t Checksum(const uint8_t* data,size_t size){
        static constexpr auto table=[]{
            std::array<uint32_t,256> crc{};
            for(unsigned i=0;i<256;++i){
                auto c=i;
                for(int j=0;j<8;++j)c=(c>>1)^((c&1)?0xedb88320u:0);
                crc[i]=c;
            }
            return crc;
        }();
        uint32_t crc=~0u;
        while(size--)crc=table[(crc^*data++)&255]^(crc>>8);
        return ~crc;
    }
public:
    ~World50Cache(){
#ifdef _WIN32
        if(low_)CloseHandle(low_);
#endif
    }
    void SetDecoder(WorldDecoder decoder){decoder_=decoder;}
    static constexpr size_t Entry=12;
    const WorldPixels& Get(const uint8_t* index,size_t length,unsigned w,unsigned h,unsigned x,unsigned y,bool pyramid,bool spatial=false){
        const unsigned nx=(w+WorldBlock-1)/WorldBlock,ny=(h+WorldBlock-1)/WorldBlock;
        const auto header=index+Entry*((y/WorldBlock)*nx+x/WorldBlock);
        struct Hot {uint64_t id{};const uint8_t* key{};Pixels pixels;};
        thread_local Hot hot;
        if(hot.id==id_&&hot.key==header)return *hot.pixels;
        std::lock_guard guard(lock_);
        auto it=decoded_.find(header);
        if(it==decoded_.end()){
            uint32_t offset,crc;uint16_t a,b;
            std::memcpy(&offset,header,4);std::memcpy(&a,header+4,2);
            std::memcpy(&b,header+6,2);std::memcpy(&crc,header+8,4);
            const size_t pos=Entry*nx*ny+offset;
            if(!a||(!b&&!spatial&&!decoder_)||pos+a+b>length||Checksum(index+pos,a+b)!=crc)
                throw std::runtime_error("Invalid World50 block");
            Reclaim();
            Pixels pixels(new WorldPixels);
            if(decoder_){
                decoder_(index+pos,a,b,std::min(WorldBlock,w-x/WorldBlock*WorldBlock),
                         std::min(WorldBlock,h-y/WorldBlock*WorldBlock),*pixels);
            }else if(spatial&&!b){
                Spatial::Decode(index+pos,a,std::min(WorldBlock,w-x/WorldBlock*WorldBlock),
                                std::min(WorldBlock,h-y/WorldBlock*WorldBlock),*pixels);
                ++Lean::state.packed;
            }else{
            if(pyramid&&(a<2||index[pos]>=17*8))throw std::runtime_error("Invalid World50 Z3 header");
            DecodeWorldGPU(index+pos+unsigned(pyramid),a-unsigned(pyramid),b,std::min(WorldBlock,w-x/WorldBlock*WorldBlock),
                           std::min(WorldBlock,h-y/WorldBlock*WorldBlock),*pixels,pyramid?index[pos]:WorldLegacy);
            }
            ++Lean::state.blocks;
            age_.push_front(header);
            it=decoded_.emplace(header,Item{pixels,age_.begin()}).first;
        }else age_.splice(age_.begin(),age_,it->second.position);
        hot={id_,header,it->second.pixels};
        return *hot.pixels;
    }
};
}
