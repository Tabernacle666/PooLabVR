#pragma once
#include "PlantView.h"
#include "ForestPartitions.h"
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
        bool cancel{},complete{};
        Pages ready;
        Clock::time_point requested;
    };
    PlantStock stock{};
    Recipe prepare;
    PlantView::Habitat habitat;
    mutable Pages pages;
    mutable PlantHandles handles;
    mutable Keys wanted,anticipated;
    mutable Pages prepared;
    mutable std::optional<GpuTileKey> last,lastAhead;
    mutable std::future<void> pending;
    // Destroy the owner before joining the future so a final wide view
    // can terminate at its next page instead of draining the whole limb.
    mutable std::shared_ptr<Batch> batch;
    mutable WorldPoint previous{},submitted{};
    mutable std::optional<PlantView> submittedView;
    mutable Clock::time_point sample{};
    mutable double latency{};

    WorldPoint Position(const Instance& plant)const{
        return stock.Center(handles.Address(plant.id).value().page)+WorldPoint{plant.x,plant.y,plant.z};
    }
    void Published(Clock::time_point requested)const{
        if(requested!=Clock::time_point{})latency=std::chrono::duration<double>(Clock::now()-requested).count();
    }
    // Only the worker touches unpublished instances. The frame thread swaps
    // whole map nodes under the lock and performs admission outside it.
    template<class Remove,class Add>
    Clock::time_point Advance(WorldPoint player,Remove remove,Add add,
        std::optional<PlantView> view={},size_t available=PartitionedPopulation::MaxBlocks)const{
        if(!prepare||!stock.step)return {};
        const auto now=Clock::now();
        const auto cell=GpuTileKey::At(player,stock.step);
        const double dt=std::chrono::duration<double>(now-sample).count();
        const auto projected=sample!=Clock::time_point{}&&dt>0?
            player+(player-previous)*(latency/dt):player;
        previous=player;sample=now;
        const auto ahead=GpuTileKey::At(projected,stock.step);
        const bool moved=last!=cell||lastAhead!=ahead;
        const bool relocated=last&&last->Cohort(PageWidth)!=cell.Cohort(PageWidth);
        if(moved){
            last=cell;lastAhead=ahead;
            const auto keys=stock.Contacts(player);
            wanted=Keys(keys.begin(),keys.end());
            anticipated.clear();
            if(ahead!=cell)for(auto key:stock.Contacts(projected))
                if(!wanted.contains(key))anticipated.insert(key);
        }
        const bool covered=view&&submittedView&&submittedView->Covers(*view,player-submitted,stock.Width()*.5);
        if(!covered)submittedView.reset();
        // One recipe page of overlap is a CPU cache, never a PTLAS admission.
        const auto reserve=covered?submittedView:view?std::optional{view->Reserve(stock.Width())}:std::nullopt;
        const auto origin=covered?submitted:player;
        const auto keep=[&](GpuTileKey k){
            return anticipated.contains(k)||(reserve&&reserve->Includes(stock.Center(k)-origin,stock.Width()*.5));
        };
        const auto needed=[&](GpuTileKey k){
            return wanted.contains(k)||(view&&view->Includes(stock.Center(k)-player,stock.Width()*.5));
        };
        if(view||moved)for(auto it=pages.begin();it!=pages.end();){
            if(needed(it->first)){++it;continue;}
            remove(it->first,it->second);
            const auto base=handles.Handle({it->first,0});
            handles.Release(it->first);
            auto node=pages.extract(it++);
            if(keep(node.key())){
                for(auto& i:node.mapped().plants)i.id-=base-1;
                prepared.insert(std::move(node));
            }
        }
        bool working=false;
        auto requested=now;
        if(pending.valid()){
            working=pending.wait_for(std::chrono::seconds(0))!=std::future_status::ready;
            if(!working)pending.get();
            Pages ready;
            {
                std::lock_guard lock(batch->mutex);
                batch->cancel|=relocated||(view&&!covered);
                requested=batch->requested;
                ready.swap(batch->ready);
            }
            prepared.merge(ready);
            if(!working){
                if(!batch->complete)submittedView.reset();
                batch.reset();
            }
        }else if(!moved&&!view&&prepared.empty())return {};
        Clock::time_point admitted{};
        constexpr size_t block=PartitionedPopulation::BlockSize;
        const auto cost=[](const PlantPage& p){return (p.plants.size()+block-1)/block;};
        // Keep prepared recipes independent of handles. A retired partition
        // cannot re-enter the free list until CollectFrame observes its fence.
        for(auto it=prepared.begin();it!=prepared.end();){
            if(!needed(it->first)){
                if(keep(it->first))++it;
                else it=prepared.erase(it);
                continue;
            }
            const auto count=cost(it->second);
            if(count>available){++it;continue;}
            available-=count;
            auto node=prepared.extract(it++);
            const auto base=handles.Admit(node.key());
            for(auto& i:node.mapped().plants)i.id+=base-1;
            auto where=pages.insert(std::move(node)).position;
            add(where->first,where->second);
            admitted=requested;
        }
        if(working||!available)return admitted;
        std::vector<GpuTileKey> missing;
        for(auto key:wanted)if(!pages.contains(key)&&!prepared.contains(key))missing.push_back(key);
        for(auto key:anticipated)if(!pages.contains(key)&&!prepared.contains(key))missing.push_back(key);
        const bool scan=view&&(!covered||!submittedView);
        if(missing.empty()&&!scan)return admitted;
        if(scan){submittedView=reserve;submitted=origin;}
        Keys known;
        if(scan){
            for(const auto& entry:pages)known.insert(entry.first);
            for(const auto& entry:prepared)known.insert(entry.first);
            known.insert(missing.begin(),missing.end());
        }
        batch=std::make_shared<Batch>();
        batch->requested=now;
        pending=std::async(std::launch::async,[grid=stock,recipe=prepare,keys=std::move(missing),
                state=batch,scan,reserve,origin,land=habitat,known=std::move(known),available,cost]() mutable{
            const auto produce=[&](GpuTileKey key){
                auto page=grid.Page(key);recipe(page,1);
                const auto count=cost(page);
                std::lock_guard lock(state->mutex);
                state->ready.emplace(key,std::move(page));
                available-=std::min(available,count);
                return !state->cancel&&available>0;
            };
            for(auto key:keys)if(!produce(key))return;
            if(scan)state->complete=reserve->Visit(grid,origin,[&](GpuTileKey key){
                if(known.contains(key))return true;
                {
                    std::lock_guard lock(state->mutex);
                    if(state->cancel||state.use_count()==1)return false;
                }
                return produce(key);
            },land);
            else state->complete=true;
        });
        return admitted;
    }
};
}
