#include "../src/forest/PlantStream.h"
#include "../src/forest/ForestPartitions.h"
#include <cassert>
#include <thread>

using namespace OASIS;
using namespace OASIS::Forest;
int main(){
    PlantStream stream;
    stream.stock={{},-5000.,-5000.,10.};
    stream.prepare=[](PlantPage& p,uint32_t base){
        p.plants.push_back(Instance{float(p.x),float(p.z),1,0,0,base});
    };
    size_t added=0,removed=0;
    auto add=[&](GpuTileKey k,const PlantPage& p){
        assert(stream.handles.Address(p.plants.front().id)->page==k);++added;
    };
    auto drop=[&](GpuTileKey k,const PlantPage& p){
        assert(stream.handles.Address(p.plants.front().id)->page==k);++removed;
    };
    auto drain=[&](WorldPoint pos){
        do{
            stream.Advance(pos,drop,add);
            if(stream.pending.valid())stream.pending.wait();
        }while(stream.pending.valid());
        assert(stream.pages.size()==stream.wanted.size());
        assert(added-removed==stream.pages.size());
    };
    drain({});
    const auto original=added;
    const auto stable=stream.handles.Handle({{25,25},0});
    drain({200,0,0});
    assert(removed&&added>original&&added<original*2);
    assert(stable&&stable==stream.handles.Handle({{25,25},0}));
    stream.Advance({-30000,0,0},drop,add);
    drain({30000,0,0});
    assert(!stream.handles.Handle({{25,25},0}));
    for(auto& [key,page]:stream.pages)assert(key.x>100);
    drain({});
    assert(stream.pages.size()==original);

    struct Model {Bounds bounds;};
    std::array<Model,1> models{};
    PartitionedPopulation gpu;
    auto page=[](uint32_t base,int n){
        PlantPage p;
        for(int i=0;i<n;++i)p.plants.push_back({-203.f,15.f,1,0,0,base+uint32_t(i)});
        return p;
    };
    auto a=page(1,700),b=page(1+PageSlots,7);
    gpu.Add(a,models);gpu.Add(b,models);
    assert(gpu.live==707&&gpu.blocks==4);
    auto retained=gpu.SortedIndex(b.plants.front());
    for(const auto& plant:a.plants){
        auto index=gpu.SortedIndex(plant);
        assert(index!=Invalid&&gpu.instances[index].id==plant.id);
        const auto& i=gpu.instances[index];
        assert(i.x+gpu.centers[i.partition].x==plant.x);
    }
    std::vector<uint32_t> retired;
    gpu.changed.clear();gpu.Remove(a,retired);
    assert(gpu.freeBlocks.empty()&&retired.size()==3);
    assert(gpu.changed.size()==3&&gpu.SortedIndex(a.plants.front())==Invalid);
    for(auto id:gpu.changed)for(auto i:std::span(gpu.instances).subspan(id*gpu.BlockSize,gpu.BlockSize))
        assert(!i.id&&i.partition==id);
    gpu.Recycle(retired);
    gpu.Add(page(1,18),models);
    assert(gpu.SortedIndex(b.plants.front())==retained&&gpu.live==25&&gpu.blocks==4);
    assert(gpu.SortedIndex(a.plants.back())==Invalid);
}
