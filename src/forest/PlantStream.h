#pragma once
#include "PlantStock.h"
#include <future>
#include <set>
#include <functional>
#include <chrono>
#include <mutex>
#include <memory>

namespace OASIS::Forest {
struct PlantStream {
    using Clock=std::chrono::steady_clock;
    using Pages=std::map<GpuTileKey,PlantPage>;
    using Recipe=std::function<void(PlantPage&,uint32_t)>;
    using Keys=std::set<GpuTileKey>;
    struct Batch {
        std::mutex mutex;
        Keys needed;
        Pages ready;
        Clock::time_point requested;
    };
    PlantStock stock{};
    Recipe prepare;
    mutable Pages pages;
    mutable PlantHandles handles;
    mutable Keys wanted,anticipated;
    mutable Pages prepared;
    mutable std::optional<GpuTileKey> last,lastAhead;
    mutable std::shared_ptr<Batch> batch;
    mutable std::future<void> pending;
    mutable WorldPoint previous{};
    mutable Clock::time_point sample{};
    mutable double latency{};

    static PlantPage Empty(GpuTileKey key){
        return {int(key.x)*PageWidth,int(key.z)*PageWidth,PageWidth,PageWidth,{}};
    }
    void Published(Clock::time_point requested)const{
        if(requested!=Clock::time_point{})latency=std::chrono::duration<double>(Clock::now()-requested).count();
    }
    // Only the worker touches unpublished instances. The frame thread swaps
    // whole map nodes under the lock and performs admission outside it.
    template<class Remove,class Add>
    Clock::time_point Advance(WorldPoint player,Remove remove,Add add)const{
        if(!prepare||!stock.step)return {};
        const auto now=Clock::now();
        const auto center=stock.body.Surface(player);
        const auto cell=GpuTileKey::At(center,stock.step);
        const double dt=std::chrono::duration<double>(now-sample).count();
        const auto delta=center-previous;
        const auto projected=sample!=Clock::time_point{}&&dt>0&&delta.Length()<PlanetSurface::Stock?
            stock.body.Surface(center+delta*(latency/dt)):center;
        previous=center;sample=now;
        const auto ahead=GpuTileKey::At(projected,stock.step);
        const bool moved=last!=cell||lastAhead!=ahead;
        if(moved){
            last=cell;lastAhead=ahead;
            const auto arc=PlanetSurface::Stock+std::sqrt(3.)*stock.step;
            const auto keys=stock.Request(center,arc);
            wanted=Keys(keys.begin(),keys.end());
            anticipated.clear();
            if(ahead!=cell){
                const auto extra=stock.Request(projected,arc);
                for(auto key:extra)if(!wanted.contains(key))anticipated.insert(key);
            }
            for(auto it=pages.begin();it!=pages.end();){
                if(wanted.contains(it->first)){++it;continue;}
                remove(it->first,it->second);
                handles.Release(it->first);
                it=pages.erase(it);
            }
        }
        Clock::time_point admitted{};
        const auto publish=[&](Pages::node_type node){
            const auto base=handles.Admit(node.key());
            for(auto& i:node.mapped().plants)i.id+=base-1;
            auto where=pages.insert(std::move(node)).position;
            add(where->first,where->second);
        };
        // Prediction warms CPU recipes. Only current demand consumes PTLAS slots.
        if(moved)for(auto it=prepared.begin();it!=prepared.end();){
            if(anticipated.contains(it->first)){++it;continue;}
            auto node=prepared.extract(it++);
            if(wanted.contains(node.key())){publish(std::move(node));admitted=now;}
        }
        if(pending.valid()){
            const bool done=pending.wait_for(std::chrono::seconds(0))==std::future_status::ready;
            if(done)pending.get();
            Pages ready;
            {
                std::lock_guard lock(batch->mutex);
                if(moved&&!done)std::erase_if(batch->needed,[&](auto key){return !wanted.contains(key)&&!anticipated.contains(key);});
                ready.swap(batch->ready);
            }
            while(!ready.empty()){
                auto node=ready.extract(ready.begin());
                if(wanted.contains(node.key())){
                    publish(std::move(node));
                    admitted=batch->requested;
                }else if(anticipated.contains(node.key()))prepared.insert(std::move(node));
            }
            if(!done)return admitted;
            batch.reset();
        }else if(!moved)return {};
        std::vector<GpuTileKey> missing;
        for(auto key:wanted)if(!pages.contains(key))missing.push_back(key);
        const auto immediate=missing.size();
        for(auto key:anticipated)if(!prepared.contains(key))missing.push_back(key);
        if(missing.empty())return admitted;
        const auto distance=[&](GpuTileKey k){
            const double w=PageWidth*stock.step;
            const double dx=stock.left+(double(k.x)+.5)*w-center.x;
            const double dz=stock.front+(double(k.z)+.5)*w-center.z;
            return dx*dx+dz*dz;
        };
        std::sort(missing.begin(),missing.begin()+immediate,[&](auto a,auto b){return distance(a)<distance(b);});
        batch=std::make_shared<Batch>();
        batch->requested=now;
        batch->needed.insert(missing.begin(),missing.end());
        pending=std::async(std::launch::async,[recipe=prepare,keys=std::move(missing),state=batch]{
            for(auto key:keys){
                {
                    std::lock_guard lock(state->mutex);
                    if(!state->needed.erase(key))continue;
                }
                auto page=Empty(key);recipe(page,1);
                std::lock_guard lock(state->mutex);
                state->ready.emplace(key,std::move(page));
            }
        });
        return admitted;
    }
};
}
