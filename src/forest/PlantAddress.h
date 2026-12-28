#pragma once
#include "ForestPages.h"
#include "GrassLayout.h"
#include <optional>
#include <tuple>

namespace OASIS::Forest {
inline constexpr int PageWidth=20;
inline constexpr uint32_t PageArea=PageWidth*PageWidth;
inline constexpr uint32_t FernStart=TreeSlotsPerCell*PageArea;
inline constexpr uint32_t FruitStart=FernStart+FernSlotsPerCell*PageArea;
inline constexpr uint32_t GrassStart=FruitStart+FruitSlotsPerCell*PageArea;
inline constexpr uint32_t PageSlots=GrassStart+PageArea*Grass::Patches;
static_assert(PageWidth%2==0);

inline int PageAxis(int cell){return cell/PageWidth-int(cell%PageWidth<0);}
inline GpuTileKey CreationPage(int x,int z,int64_t y=0){return {PageAxis(x),PageAxis(z),0,y};}
inline uint32_t LocalCell(int x,int z){
    return uint32_t((z-PageAxis(z)*PageWidth)*PageWidth+(x-PageAxis(x)*PageWidth));
}
inline uint32_t PlantSeed(int x,int z,uint32_t salt){
    uint32_t n=uint32_t(x)*0x9e3779b9u^uint32_t(z)*0x85ebca6bu^salt;
    n^=n>>16;n*=0x7feb352du;n^=n>>15;n*=0x846ca68bu;n^=n>>16;
    return n;
}
inline unsigned LowQuadrant(int x,int z){
    return PlantSeed(x&~1,z&~1,0x47524153u)%4u;
}
struct PlantAddress {
    GpuTileKey page;
    uint32_t ordinal{};
    bool operator==(const PlantAddress&)const=default;
    bool operator<(const PlantAddress& b)const{
        return std::tie(page,ordinal)<std::tie(b.page,b.ordinal);
    }
};
// Decode the original campus layout, including the separate low stand bank.
inline std::optional<PlantAddress> CampusAddress(uint32_t id){
    if(!id||id>17000000u)return {};
    auto i=id-1;
    if(i<16000000u){
        const auto start=i<10000000u?0u:i<12000000u?10000000u:12000000u;
        const auto slots=start==0?10u:start==10000000u?2u:4u;
        const auto cell=(i-start)/slots;
        const int x=int(cell%1000),z=int(cell/1000);
        return PlantAddress{CreationPage(x,z),start/1000000u*PageArea+LocalCell(x,z)*slots+(i-start)%slots};
    }
    const bool low=i>=16750000u;
    const auto block=low?i-16750000u:(i-16000000u)/3;
    int x=int(block%500)*2,z=int(block/500)*2;
    const auto shortStand=LowQuadrant(x,z);
    unsigned q=low?shortStand:(i-16000000u)%3;
    if(!low&&q>=shortStand)++q;
    x+=int(q%2);z+=int(q/2);
    return PlantAddress{CreationPage(x,z),GrassStart+LocalCell(x,z)};
}

// Only resident pages need 32-bit handles. Slot zero starts at handle one.
class PlantHandles {
    std::map<GpuTileKey,uint32_t> slots_;
    std::vector<std::optional<GpuTileKey>> keys_;
    std::vector<uint32_t> free_,generations_;
public:
    uint32_t Admit(GpuTileKey key){
        if(auto i=slots_.find(key);i!=slots_.end())return 1+i->second*PageSlots;
        if(free_.empty()){
            if(keys_.size()>=(UINT32_MAX-1)/PageSlots)throw std::overflow_error("Botanical handle space");
            free_.push_back(uint32_t(keys_.size()));keys_.emplace_back();generations_.push_back(0);
        }
        auto slot=free_.back();free_.pop_back();
        ++generations_[slot];
        keys_[slot]=key;slots_.emplace(key,slot);
        return 1+slot*PageSlots;
    }
    void Release(GpuTileKey key){
        auto i=slots_.find(key);if(i==slots_.end())return;
        free_.push_back(i->second);keys_[i->second].reset();slots_.erase(i);
    }
    // A saved grip may outlive the physical handle at its creation site.
    uint64_t GripToken(uint32_t id)const{
        const auto slot=(id-1)/PageSlots;
        if(!id||slot>=keys_.size()||!keys_[slot])return 0;
        return (uint64_t(generations_[slot])<<32)|id;
    }
    uint32_t Handle(PlantAddress a)const{
        auto i=slots_.find(a.page);
        return i==slots_.end()||a.ordinal>=PageSlots?0u:1+i->second*PageSlots+a.ordinal;
    }
    std::optional<PlantAddress> Address(uint32_t id)const{
        const auto slot=(id-1)/PageSlots;
        if(!id||slot>=keys_.size()||!keys_[slot])return {};
        return PlantAddress{*keys_[slot],(id-1)%PageSlots};
    }
};
}
