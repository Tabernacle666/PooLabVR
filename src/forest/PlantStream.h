#pragma once
#include "PlantStock.h"
#include <future>
#include <set>
#include <functional>
#include <chrono>

namespace OASIS::Forest {
struct PlantStream {
    using Clock=std::chrono::steady_clock;
    using Pages=std::map<GpuTileKey,PlantPage>;
    using Recipe=std::function<void(PlantPage&,uint32_t)>;
    PlantStock stock{};
    Recipe prepare;
    mutable Pages pages;
    mutable PlantHandles handles;
    mutable std::set<GpuTileKey> wanted;
    mutable std::optional<GpuTileKey> last;
    mutable std::future<Pages> pending;

    static PlantPage Empty(GpuTileKey key){
        return {int(key.x)*PageWidth,int(key.z)*PageWidth,PageWidth,PageWidth,{}};
    }
    // The worker only owns recipes and unpublished pages. Session and GPU
    // consumers see the new handles together on the frame preparation thread.
    template<class Remove,class Add>
    void Advance(WorldPoint player,Remove remove,Add add)const{
        if(!prepare||!stock.step)return;
        const auto center=stock.body.Surface(player);
        const auto cell=GpuTileKey::At(center,stock.step);
        const bool moved=last!=cell;
        if(moved){
            last=cell;
            const auto keys=stock.Request(center,PlanetSurface::Stock+std::sqrt(3.)*stock.step);
            wanted=std::set<GpuTileKey>(keys.begin(),keys.end());
            for(auto it=pages.begin();it!=pages.end();){
                if(wanted.contains(it->first)){++it;continue;}
                remove(it->first,it->second);
                handles.Release(it->first);
                it=pages.erase(it);
            }
        }
        if(pending.valid()){
            if(pending.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return;
            auto ready=pending.get();
            for(auto& [key,page]:ready){
                if(!wanted.contains(key))continue;
                const auto base=handles.Admit(key);
                for(auto& i:page.plants)i.id+=base-1;
                auto where=pages.emplace(key,std::move(page)).first;
                add(key,where->second);
            }
        }else if(!moved)return;
        std::vector<GpuTileKey> missing;
        for(auto key:wanted)if(!pages.contains(key))missing.push_back(key);
        if(missing.empty())return;
        pending=std::async(std::launch::async,[recipe=prepare,keys=std::move(missing)]{
            Pages result;
            for(auto key:keys){
                auto& page=result[key];page=Empty(key);recipe(page,1);
            }
            return result;
        });
    }
};
}
