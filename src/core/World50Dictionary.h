#pragma once
#include "World50Gpu.h"
#include <array>
#include <cstdint>
#include <cstring>
#include <span>
#include <memory>
#include <stdexcept>

namespace OASIS {
// Non-owning view of one immutable, memory-mapped archive. Each variant keeps
// its own view. Neither cache eviction nor switching surfaces copies this data.
class WorldDictionary {
    std::span<const uint8_t> bytes_;
public:
    WorldDictionary()=default;
    explicit WorldDictionary(std::span<const uint8_t> data):bytes_(data){}
    uint64_t Size()const noexcept{return bytes_.size();}
    std::span<const uint8_t> Slice(uint64_t offset,uint64_t size)const{
        if(offset>Size()||size>Size()-offset)throw std::runtime_error("Invalid World50 dictionary reference");
        return bytes_.subspan(size_t(offset),size_t(size));
    }
};
struct WorldBlockContext {
    WorldDictionary dictionary;
    uint64_t blockIndex; // zero based, row major within each tile, in archive order
    int latitude,longitude; // integer southwest tile corner
    unsigned tileWidth,tileHeight,blockX,blockY; // block coordinates, not pixels
    bool globalPlacements;
    // Optional cache-owned sub-metre results. Legacy decoders keep their int16 pages.
    std::unique_ptr<float[]>* precise{};
    bool singleDegree{};
};
using WorldGlobalDecoder=void(*)(const WorldBlockContext&,const uint8_t*,unsigned,unsigned,
                                 unsigned,unsigned,WorldPixels&);
inline uint32_t World50CRC(const uint8_t* data,size_t size,uint32_t previous=0){
    static constexpr auto table=[]{
        std::array<uint32_t,256> crc{};
        for(unsigned i=0;i<256;++i){
            auto c=i;
            for(int j=0;j<8;++j)c=(c>>1)^((c&1)?0xedb88320u:0);
            crc[i]=c;
        }
        return crc;
    }();
    uint32_t crc=~previous;
    while(size--)crc=table[(crc^*data++)&255]^(crc>>8);
    return ~crc;
}
}
