#pragma once
#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace OASIS {class EarthWorld50;struct ReliefCables;struct HydroReach;}
namespace OASIS::Lean {
enum class Surface {Legacy, World50, Spatial, Snake, Other};
enum Stage {Waiting, Missing, Copy, Pack, Check, Ready, Error};
struct Entry {
    std::string name;
    uint64_t bytes{};
    const EarthWorld50* world{};
    const ReliefCables* cables{};
    uint64_t segments{};
    Surface type=Surface::Other;
    const HydroReach* hydro{};
    bool observed{};
    std::atomic<bool> failed{};
    Entry(std::string label,uint64_t size,const EarthWorld50* atlas):
        name(std::move(label)),bytes(size),world(atlas){}
};
using List=std::vector<std::shared_ptr<Entry>>;
// The storage order stays immutable even if Spatial finishes after Snake.
// Compute the display and cycling order from the same snapshot.
inline std::vector<int> Order(const List& list){
    std::vector<int> result;
    result.reserve(list.size());
    for(auto type:{Surface::Legacy,Surface::World50,Surface::Spatial,Surface::Snake,Surface::Other})
        for(size_t i=0;i<list.size();++i)if(list[i]->type==type)result.push_back(int(i));
    return result;
}
struct Status {
    std::atomic<bool> enabled{},refreshing{};
    std::atomic<int> active{},wanted{},phase{Waiting};
    std::atomic<uint64_t> done{},total{},original{},spatial{},blocks{},packed{};
    std::atomic<unsigned> vegetation{},errors{};
    std::atomic<int> indexing{},indexPercent{},surfacePercent{};
    // Snapshots are append-only. No shared_ptr lookup on the terrain sampling path.
    std::atomic<std::shared_ptr<const List>> catalog{};
    std::atomic<const EarthWorld50*> current{};
    std::atomic<const ReliefCables*> cables{};
    std::atomic<const Entry*> reach{};
    std::atomic<int> bankDecimetres{INT32_MIN};
    void Reset(){
        reach=nullptr;bankDecimetres=INT32_MIN;
        enabled=false;current=nullptr;cables=nullptr;active=0;wanted=0;refreshing=false;errors=0;
        phase=Waiting;indexing=0;blocks=0;packed=0;done=0;total=0;original=0;spatial=0;
        auto list=std::make_shared<List>();
        list->push_back(std::make_shared<Entry>("5500 M + LIEUX",0,nullptr));
        list->front()->type=Surface::Legacy;
        catalog.store(list);enabled=true;
    }
    bool SwitchPending()const{
        return enabled&&!refreshing&&wanted!=active.load();
    }
    void Cycle(int step){
        if(!enabled)return;
        int index=wanted.load();
        auto list=catalog.load();
        auto order=Order(*list);
        const int count=int(order.size());
        int at=0;
        while(at<count&&order[at]!=index)++at;
        if(at==count)return;
        for(int i=0;i<count;++i){
            at=(at+count+(step<0?-1:1))%count;
            index=order[at];
            if(!(*list)[index]->failed){wanted=index;return;}
        }
    }
    // Called by the frame owner after outstanding terrain work is drained.
    bool Activate(int index){
        auto list=catalog.load();
        if(index<0||size_t(index)>=list->size()||(*list)[index]->failed){
            wanted=0;return false;
        }
        current=(*list)[index]->world;
        cables=(*list)[index]->cables;
        reach=(*list)[index]->hydro?(*list)[index].get():nullptr;
        bankDecimetres=INT32_MIN;
        active=index;return true;
    }
    void Reject(Entry& entry){
        if(!entry.failed.exchange(true))++errors;
        // A late vector read can fail after returning to the same Z3 ground.
        // Reject that view only. Unreadable Z3 invalidates its dependents too.
        if(entry.cables){
            if(cables==entry.cables)wanted=0;
            return;
        }
        if(entry.type==Surface::World50){
            auto list=catalog.load();
            for(const auto& item:*list)
                if((item->hydro||item->cables)&&item->world==entry.world)item->failed=true;
        }
        if(current==entry.world)wanted=0;
    }
};
inline Status state;
}
