#pragma once
#include "../core/WorldCoordinates.h"
#include "ForestData.h"
#include "GrassTufts.h"
#include <algorithm>
#include <array>
#include <map>
#include <tuple>
#include <span>
#include <vector>

namespace OASIS::Forest {
// Species slots belong to the recipe, independent of PTLAS and dispatch widths.
inline constexpr uint32_t TreeSlotsPerCell=10u,FernSlotsPerCell=2u,FruitSlotsPerCell=4u;
struct PlantPage {
    int32_t x{},z{},width{},depth{};
    std::vector<Instance> plants;
    GpuTileKey key{};
    WorldPoint origin{}; // stored instances are offsets from this anchor
    // Only mixed banks carry a root exclusion mask. Keys are page ordinals,
    // so asynchronous page admission never rebases them.
    std::map<uint32_t,Grass::Crushed> grassExcluded;
    std::span<const Instance> Range(uint32_t first,uint32_t count)const{
        const auto less=[](const Instance& i,uint32_t id){return i.id<id;};
        auto begin=std::lower_bound(plants.begin(),plants.end(),first,less);
        auto end=std::lower_bound(begin,plants.end(),first+count,less);
        return {begin,end};
    }
};

// The original competition rule is ordered by (z,x,ordinal). Only follow
// dependencies that actually overlap. An outside candidate may itself have
// lost to an earlier neighbour, so a fixed halo alone is insufficient.
template<class Candidates,class Valid,class Young,class Earlier>
void PopulateTrees(PlantPage& page,Candidates candidates,Valid valid,Young young,Earlier earlier){
    struct Cell {
        std::array<Instance,TreeSlotsPerCell> plants;
        // Compare unquantized recipe coordinates across page boundaries.
        std::array<WorldPoint,TreeSlotsPerCell> roots;
        std::array<int8_t,TreeSlotsPerCell> accepted{};
        unsigned count{};
        bool ready{};
    };
    std::vector<Cell> cells(size_t(page.width)*page.depth);
    std::map<std::tuple<int,int,int>,Cell> neighbours;
    const auto get=[&](int x,int z,int face)->Cell&{
        const int u=x-page.x,v=z-page.z;
        auto& c=face==page.key.layer&&u>=0&&u<page.width&&v>=0&&v<page.depth?
            cells[size_t(v)*page.width+u]:neighbours[{x,z,face}];
        if(!c.ready){
            candidates(x,z,face,[&](Instance plant,WorldPoint root){
                c.roots.at(c.count)=root;
                c.plants.at(c.count++)=plant;
            });
            c.ready=true;
        }
        return c;
    };
    const auto accept=[&](auto&& self,int x,int z,int face,Cell& cell,unsigned ordinal)->bool{
        auto& state=cell.accepted[ordinal];
        if(state)return state>0;
        const auto& plant=cell.plants[ordinal];
        const bool juvenile=young(plant.species);
        const auto gapFor=[&](const Instance& other){
            const bool otherYoung=young(other.species);
            return juvenile&&otherYoung?.48f:juvenile||otherYoung?.85f:2.2f;
        };
        if(earlier(cell.roots[ordinal],face,juvenile?.85f:2.2f,[&](int i,int j,int f,WorldPoint projected){
            Cell& other=get(i,j,f);
            for(unsigned k=0;k<other.count;++k)
                if((projected-other.roots[k]).Length()<gapFor(other.plants[k])&&self(self,i,j,f,other,k))return true;
            return false;
        })){state=-1;return false;}
        for(int dz=-1;dz<=0;++dz)for(int dx=-1;dx<=-dz;++dx){
            if(!valid(x+dx,z+dz))continue;
            Cell& previous=get(x+dx,z+dz,face);
            const auto end=(dx==0&&dz==0)?ordinal:previous.count;
            for(unsigned k=0;k<end;++k){
                const auto& other=previous.plants[k];
                const float gap=gapFor(other);
                const auto delta=cell.roots[ordinal]-previous.roots[k];
                if(std::hypot(delta.x,delta.z)<gap&&
                    self(self,x+dx,z+dz,face,previous,k)){
                    state=-1;return false;
                }
            }
        }
        state=1;return true;
    };
    for(int z=page.z;z<page.z+page.depth;++z)for(int x=page.x;x<page.x+page.width;++x){
        auto& c=get(x,z,page.key.layer);
        for(unsigned k=0;k<c.count;++k)if(accept(accept,x,z,page.key.layer,c,k))page.plants.push_back(c.plants[k]);
    }
}
}
