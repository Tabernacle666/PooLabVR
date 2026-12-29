#pragma once
#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace OASIS {class EarthWorld50;struct ReliefCables;}
namespace OASIS::Lean {
enum Stage {Waiting, Missing, Copy, Pack, Check, Ready, Error};
struct Entry {
    std::string name;
    uint64_t bytes{};
    const EarthWorld50* world{};
    const ReliefCables* cables{};
    uint32_t segments{};
    std::atomic<bool> failed{};
    Entry(std::string label,uint64_t size,const EarthWorld50* atlas):
        name(std::move(label)),bytes(size),world(atlas){}
};
using List=std::vector<std::shared_ptr<Entry>>;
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
    void Reset(){
        enabled=false;current=nullptr;cables=nullptr;active=0;wanted=0;refreshing=false;errors=0;
        phase=Waiting;indexing=0;blocks=0;packed=0;done=0;total=0;original=0;spatial=0;
        auto list=std::make_shared<List>();
        list->push_back(std::make_shared<Entry>("LEGACY 5500 M",0,nullptr));
        catalog.store(list);enabled=true;
    }
    bool SwitchPending()const{
        return enabled&&!refreshing&&wanted!=active.load();
    }
    void Cycle(int step){
        if(!enabled)return;
        int index=wanted.load();
        auto list=catalog.load();
        const int count=int(list->size());
        for(int i=0;i<count;++i){
            index=step<0?(index==0?count-1:index-1):(index+1==count?0:index+1);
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
        active=index;return true;
    }
    void Reject(Entry& entry){
        if(!entry.failed.exchange(true))++errors;
        if(current==entry.world)wanted=0;
    }
};
inline Status state;
}
