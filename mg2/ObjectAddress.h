#pragma once
#include "Mg2Pages.h"
#include <optional>
#include <tuple>

namespace OASIS::MG2 {
inline constexpr int PageWidth=20;
inline constexpr uint32_t PageSlots=8192;
struct ObjectAddress {
    GpuTileKey page;
    uint32_t ordinal{};
    bool operator==(const ObjectAddress&)const=default;
    bool operator<(const ObjectAddress& b)const{
        return std::tie(page,ordinal)<std::tie(b.page,b.ordinal);
    }
};
class ObjectHandles {
    std::map<GpuTileKey,uint32_t> slots_;
    std::vector<std::optional<GpuTileKey>> keys_;
    std::vector<uint32_t> free_,generations_;
public:
    uint32_t Admit(GpuTileKey key){
        if(auto i=slots_.find(key);i!=slots_.end())return 1+i->second*PageSlots;
        if(free_.empty()){
            if(keys_.size()>=(UINT32_MAX-1)/PageSlots)throw std::overflow_error("Object handle space");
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

    uint64_t GripToken(uint32_t id)const{
        const auto slot=(id-1)/PageSlots;
        if(!id||slot>=keys_.size()||!keys_[slot])return 0;
        return (uint64_t(generations_[slot])<<32)|id;
    }
    uint32_t Handle(ObjectAddress a)const{
        auto i=slots_.find(a.page);
        return i==slots_.end()||a.ordinal>=PageSlots?0u:1+i->second*PageSlots+a.ordinal;
    }
    std::optional<ObjectAddress> Address(uint32_t id)const{
        const auto slot=(id-1)/PageSlots;
        if(!id||slot>=keys_.size()||!keys_[slot])return {};
        return ObjectAddress{*keys_[slot],(id-1)%PageSlots};
    }
};
}
