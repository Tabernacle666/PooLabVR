#pragma once
#include "../core/WorldCoordinates.h"
#include "Mg2Data.h"
#include <algorithm>
#include <array>
#include <map>
#include <tuple>
#include <span>
#include <vector>

namespace OASIS::MG2 {

struct ObjectPage {
    int32_t x{},z{},width{},depth{};
    std::vector<Instance> objects;
    GpuTileKey key{};
    WorldPoint origin{};
    std::span<const Instance> Range(uint32_t first,uint32_t count)const{
        const auto less=[](const Instance& i,uint32_t id){return i.id<id;};
        auto begin=std::lower_bound(objects.begin(),objects.end(),first,less);
        auto end=std::lower_bound(begin,objects.end(),first+count,less);
        return {begin,end};
    }
};

}
