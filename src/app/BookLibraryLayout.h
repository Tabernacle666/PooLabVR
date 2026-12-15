#pragma once
#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <vector>

namespace OASIS::Paper {
struct ShelfBounds {
    float y{},area{};
    float x0=std::numeric_limits<float>::infinity(),x1=-std::numeric_limits<float>::infinity();
    float z0=std::numeric_limits<float>::infinity(),z1=-std::numeric_limits<float>::infinity();
    void Add(float surface,float ax,float az,float bx,float bz,float cx,float cz){
        area+=surface;
        x0=std::min({x0,ax,bx,cx});x1=std::max({x1,ax,bx,cx});
        z0=std::min({z0,az,bz,cz});z1=std::max({z1,az,bz,cz});
    }
    bool BroadEnough(float width)const{
        return area>.08f&&x1-x0>.45f&&z1-z0>=width+.012f;
    }
};
struct SlotPoint {float x{},y{},z{};};
inline std::vector<SlotPoint> LibrarySlots(const std::map<int,ShelfBounds>& planes,
                                         float coverWidth,float coverHeight,float depth){
    struct Shelf {ShelfBounds top;float bottom;};
    std::vector<Shelf> shelves;
    // Merge the upper and lower surfaces of one authored board.
    for(const auto& [key,plane]:planes){
        (void)key;
        if(!plane.BroadEnough(coverWidth))continue;
        if(!shelves.empty()&&plane.y-shelves.back().top.y<.055f)shelves.back().top=plane;
        else shelves.push_back({plane,plane.y});
    }
    std::vector<SlotPoint> slots;
    for(size_t i=0;i+1<shelves.size();++i){
        const auto& shelf=shelves[i].top;
        if(shelf.y<.18f||shelf.y+coverHeight>1.88f||
           shelves[i+1].bottom-shelf.y<coverHeight+.012f)continue;
        const float pitch=std::max(depth+.025f,.07f);
        // The spine is the front edge of the volume, not its centre.
        // Leave margin at both ends for its full closed thickness.
        const float margin=.065f+depth;
        for(float x=shelf.x0+margin;x<=shelf.x1-margin;x+=pitch)
            slots.push_back({x,shelf.y+coverHeight*.5f,shelf.z0+.009f});
    }
    return slots;
}
// Start near a seated reader's normal reaching height, without making
// other valid shelves unavailable for later storage.
inline std::vector<size_t> InitialCopies(const std::vector<SlotPoint>& slots,size_t count){
    std::vector<size_t> order;
    for(size_t i=0;i<slots.size();++i)order.push_back(i);
    std::stable_sort(order.begin(),order.end(),[&](size_t a,size_t b){
        return std::abs(slots[a].y-.98f)<std::abs(slots[b].y-.98f);
    });
    std::vector<size_t> result;
    for(size_t i:order){
        bool adjacent=false;
        for(size_t j:result)if(std::abs(slots[i].y-slots[j].y)<.01f&&
                               std::abs(slots[i].x-slots[j].x)<.13f)adjacent=true;
        if(!adjacent)result.push_back(i);
        if(result.size()>=count)break;
    }
    return result;
}
}
