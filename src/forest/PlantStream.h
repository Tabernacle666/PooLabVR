#pragma once
#include "PlantView.h"
#include "../core/LeanStatus.h"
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
    using Work=std::function<void(uint32_t)>;
    using Dispatch=std::function<void(uint32_t,const Work&)>;
    Dispatch dispatch;
    uint32_t workers=1;
    using Keys=std::set<GpuTileKey>;
    struct Batch {
        std::mutex mutex;
        bool cancel{},complete{};
        Pages ready;
        Keys urgent;
        Clock::time_point requested;
    };
    PlantStock stock{};
    // Explicit content-profile radius; zero keeps optical-demand streaming.
    double residentRadius{};
    Recipe prepare;
    PlantView::Habitat habitat;
    mutable Pages pages;
    mutable PlantHandles handles;
    mutable Keys wanted,anticipated,priority;
    mutable Pages prepared;
    mutable std::optional<GpuTileKey> last,lastAhead;
    mutable std::future<void> pending;
    // Destroy the owner before joining the future so a final wide view
    // can terminate at its next page instead of draining the whole limb.
    mutable std::shared_ptr<Batch> batch;
    mutable WorldPoint previous{},submitted{};
    mutable std::optional<PlantView> submittedView,returnView;
    mutable WorldPoint returnOrigin{};
    void StopPreparation()const noexcept{
        if(!pending.valid())return;
        {
            std::lock_guard lock(batch->mutex);
            batch->cancel=true;
        }
        pending.wait();
    }
    mutable Clock::time_point sample{};
    mutable double latency{};
    mutable unsigned surfaceGeneration{};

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
        std::optional<PlantView> view={},size_t available=PartitionedPopulation::MaxBlocks,
        PartitionedPopulation* pool=nullptr)const{
        if(!prepare||!stock.step)return {};
        const auto generation=Lean::state.vegetation.load();
        if(Lean::state.enabled&&surfaceGeneration!=generation){
            // Never drain an outgoing botanical worker on the render thread.
            if(pending.valid()){
                {std::lock_guard lock(batch->mutex);batch->cancel=true;}
                if(pending.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return {};
                pending.get();batch.reset();
            }
            for(auto& [key,page]:pages){remove(key,page);handles.Release(key);}
            pages.clear();prepared.clear();wanted.clear();anticipated.clear();priority.clear();
            last.reset();lastAhead.reset();submittedView.reset();returnView.reset();sample={};
            surfaceGeneration=generation;
        }
        const auto now=Clock::now();
        const auto focus=residentRadius>0.?stock.body.Surface(player):player;
        const auto cell=GpuTileKey::At(focus,stock.step);
        const double dt=std::chrono::duration<double>(now-sample).count();
        const auto projected=sample!=Clock::time_point{}&&dt>0?
            focus+(focus-previous)*(latency/dt):focus;
        previous=focus;sample=now;
        const auto ahead=residentRadius>0.?cell:GpuTileKey::At(projected,stock.step);
        const bool moved=last!=cell||lastAhead!=ahead;
        const bool relocated=last&&last->Cohort(PageWidth)!=cell.Cohort(PageWidth);
        if(moved){
            last=cell;lastAhead=ahead;
            const auto contacts=stock.Contacts(player);
            priority=Keys(contacts.begin(),contacts.end());
            const auto keys=residentRadius>0.?stock.Request(focus,residentRadius):contacts;
            wanted=Keys(keys.begin(),keys.end());
            wanted.insert(priority.begin(),priority.end());
            anticipated.clear();
            if(ahead!=cell)for(auto key:stock.Contacts(projected))
                if(!wanted.contains(key))anticipated.insert(key);
        }
        const bool covered=view&&submittedView&&submittedView->Covers(*view,player-submitted,stock.Width()*.5);
        if(relocated||!view)returnView.reset();
        if(!covered&&submittedView){
            if(!relocated&&view){
                // Keep one preceding orientation at this location. A reversal
                // reuses local ordinals even after physical leases retire.
                returnOrigin=submitted;returnView=submittedView;
            }
            submittedView.reset();
        }
        // One recipe page of overlap is a CPU cache, never a PTLAS admission.
        const auto reserve=covered?submittedView:view?std::optional{view->Reserve(stock.Width())}:std::nullopt;
        const auto origin=covered?submitted:player;
        const auto keep=[&](GpuTileKey k){
            const auto center=stock.Center(k);
            return anticipated.contains(k)||(reserve&&reserve->Includes(center-origin,stock.Width()*.5))||
                (returnView&&returnView->Includes(center-returnOrigin,stock.Width()*.5));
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
        Keys urgent;
            {
                std::lock_guard lock(batch->mutex);
                batch->cancel|=relocated||(view&&!covered);
                if(moved&&!batch->cancel){
                    batch->urgent.clear();
                    for(auto key:priority)if(!pages.contains(key)&&!prepared.contains(key)&&!batch->ready.contains(key))
                        batch->urgent.insert(key);
                }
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
        // Compute the complete ready wave before touching handles. Reserve
        // once, even when several workers finished during one display frame.
        std::vector<Pages::iterator> readyPages;
        size_t contacts=0,demand=0;
        for(auto key:priority){
            auto it=prepared.find(key);
            if(it==prepared.end())continue;
            contacts+=cost(it->second);
            readyPages.push_back(it);
        }
        demand=contacts;
        for(auto it=prepared.begin();it!=prepared.end();){
            auto current=it++;
            if(priority.contains(current->first))continue;
            if(needed(current->first)){
                demand+=cost(current->second);
                readyPages.push_back(current);
            }else if(!keep(current->first))prepared.erase(current);
        }
        size_t writable=pool?pool->ReserveAdmission(demand,contacts):available;
        for(auto it:readyPages){
            const auto count=cost(it->second);
            if(count>writable)continue; // Retain recipe and retry after CollectFrame.
            writable-=count;
            available-=count;
            auto node=prepared.extract(it);
            const auto base=handles.Admit(node.key());
            for(auto& i:node.mapped().plants)i.id+=base-1;
            auto where=pages.insert(std::move(node)).position;
            add(where->first,where->second);
            admitted=requested;
        }
        if(working||!available)return admitted;
        std::vector<GpuTileKey> missing;
        for(auto key:priority)if(!pages.contains(key)&&!prepared.contains(key))missing.push_back(key);
        const auto firstOrdinary=missing.size();
        for(auto key:wanted)if(!priority.contains(key)&&!pages.contains(key)&&!prepared.contains(key))missing.push_back(key);
        if(residentRadius>0.)std::sort(missing.begin()+firstOrdinary,missing.end(),[&](auto a,auto b){
            return PlanetSurface::Distance2(stock.Center(a)-focus)<PlanetSurface::Distance2(stock.Center(b)-focus);
        });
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
                state=batch,scan,reserve,origin,land=habitat,known=std::move(known),available,cost,
                parallel=dispatch,width=workers]() mutable{
            std::vector<PlantPage> wave;
            wave.reserve(width);
            const auto flush=[&]{
                while(!wave.empty()){
                    const auto started=Clock::now();
                    if(parallel&&wave.size()>1)
                        parallel(uint32_t(wave.size()),[&](uint32_t j){recipe(wave[j],1);});
                    else for(auto& page:wave)recipe(page,1);
                    std::lock_guard lock(state->mutex);
                    if(state->ready.empty())state->requested=started;
                    for(auto& page:wave){
                        available-=std::min(available,cost(page));
                        state->urgent.erase(page.key);
                        state->ready.emplace(page.key,std::move(page));
                    }
                    wave.clear();
                    if(state->cancel||state.use_count()==1||!available)return false;
                    while(!state->urgent.empty()&&wave.size()<width){
                        const auto key=*state->urgent.begin();
                        state->urgent.erase(state->urgent.begin());
                        if(known.insert(key).second)wave.push_back(grid.Page(key));
                    }
                }
                return true;
            };
            const auto queue=[&](GpuTileKey key){
                wave.push_back(grid.Page(key));
                return wave.size()<width||flush();
            };
            for(auto key:keys)if(!queue(key))return;
            if(!flush())return;
            if(scan&&!reserve->Visit(grid,origin,[&](GpuTileKey key){
                return known.contains(key)||queue(key);
            },land))return;
            state->complete=flush();
        });
        return admitted;
    }
};
}
