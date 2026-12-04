#pragma once
#include <array>
#include <algorithm>
#include <cstdint>

namespace OASIS {
struct GpuResourceHandle {
    uint32_t slot{0xffffffffu},generation{};
    bool Valid()const{return slot!=0xffffffffu;}
};

using GpuFenceValues=std::array<uint64_t,3>;
inline bool GpuFencesComplete(const GpuFenceValues& needed,const GpuFenceValues& completed){
    for(uint32_t q=0;q<needed.size();++q)if(completed[q]<needed[q])return false;
    return true;
}
inline void GpuFenceMerge(GpuFenceValues& destination,const GpuFenceValues& source){
    for(uint32_t q=0;q<destination.size();++q)destination[q]=std::max(destination[q],source[q]);
}
inline uint64_t GpuSubtract(uint64_t a,uint64_t b){return a>b?a-b:0;}


enum class GpuResidencyClass:uint8_t { Cacheable,Required,Pinned };
inline uint32_t GpuEvictionPriority(GpuResidencyClass value){
    return value==GpuResidencyClass::Cacheable?0u:value==GpuResidencyClass::Required?1u:2u;
}


struct GpuCacheKey {
    uint64_t content{},generation{};
    uint32_t kind{};
    constexpr bool Valid()const{return content&&generation&&kind;}
    friend constexpr bool operator==(const GpuCacheKey&,const GpuCacheKey&)=default;
};
inline constexpr bool GpuCacheMatch(const GpuCacheKey& a,const GpuCacheKey& b){return a.Valid()&&a==b;}

}
