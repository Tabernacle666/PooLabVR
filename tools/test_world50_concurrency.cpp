// C++20, include src/core and src/app. No driver, renderer or world file required.
#define OASIS_WORLD50_TEST
#include "World50Batch.h"
#include "World50Cache.h"
#include "SurfacePageJobs.h"
#include <cassert>
#include <barrier>
#include <latch>
#include <iostream>
using namespace OASIS;

struct MockLane {
    static inline std::latch started{2},resume{1};
    static inline std::atomic<unsigned> combined{};
    void operator()(std::span<const int> inputs){
        if(inputs.front()==0){started.count_down();resume.wait();}
        if(inputs.size()>1)++combined;
        for(int x:inputs)if(x<0)throw std::runtime_error("corrupt");
    }
};
void Batches(){
    WorldBatchQueue<int,MockLane> lanes(2);
    std::atomic<unsigned> failed{},finished{};
    auto run=[&](int x){
        try{lanes.Run({&x,1});++finished;assert(x>=0);}
        catch(const std::runtime_error&){assert(x<0);++failed;}
    };
    std::vector<std::jthread> jobs;
    for(int i=0;i<2;++i)jobs.emplace_back(run,0);
    MockLane::started.wait(); // Both streams must be active at once.
    for(int x:{1,2,-1,4,5})jobs.emplace_back(run,x);
    while(lanes.Waiting()!=5)std::this_thread::yield();
    MockLane::resume.count_down();
    jobs.clear();
    assert(MockLane::combined==1&&failed==1&&finished==6);
}

std::barrier distinct(2);
std::atomic<unsigned> calls{};
void OASIS::DecodeWorldGPU(const uint8_t* data,unsigned,unsigned,unsigned,unsigned,WorldPixels& out,unsigned){
    ++calls;
    if(data[0]<3)distinct.arrive_and_wait();
    if(data[0]==3)throw std::runtime_error("failed");
    out.height[0]=data[0];
}
void Cache(){
    World50Cache cache,other;
    auto read=[](World50Cache& source,unsigned key,uint8_t value){
        uint8_t bytes[14]={0,0,0,0,1,0,1,0,0,0,0,0,value,1};
        const auto crc=World50CRC(bytes+12,2);
        std::memcpy(bytes+8,&crc,4);
        return source.Get(bytes,sizeof(bytes),1,1,0,0,false,false,key,0,0).height[0];
    };
    // Even two keys falling in the same shard must decode independently.
    const unsigned stride=std::max(1u,std::thread::hardware_concurrency());
    std::barrier ready(12);
    std::vector<std::jthread> readers;
    for(unsigned i=0;i<12;++i)readers.emplace_back([&,i]{
        ready.arrive_and_wait();
        for(unsigned j=0;j<100;++j){
            unsigned k=(i+j)%2;
            auto z=read(cache,k*stride,uint8_t(1+k));
            assert(z==int(k+1));
        }
    });
    readers.clear();
    assert(calls==2);
    try{read(cache,2*stride,3);assert(false);}catch(const std::runtime_error&){}
    auto z=read(cache,2*stride,4);
    assert(z==4&&calls==4);
    z=read(other,2*stride,5);
    assert(z==5&&read(cache,2*stride,4)==4&&calls==5);
}
struct Pool {
    void ParallelFor(uint32_t n,uint32_t,void(*fn)(void*,uint32_t,uint32_t),void* ctx){
        std::vector<std::jthread> threads;
        while(n){--n;threads.emplace_back(fn,ctx,n,n+1);}
    }
};
void Pages(){
    Pool pool;
    std::latch last(1);
    auto output=BuildSurfacePages<int>(&pool,8,[&](size_t i){
        if(i==7)last.count_down();else last.wait();
        return int(i*i);
    });
    for(int i=0;i<8;++i)assert(output[i]==i*i);
    std::atomic<int> seen{};
    try{
        BuildSurfacePages<int>(&pool,8,[&](size_t i){
            ++seen;
            if(i==6||i==2)throw int(i);
            return int(i);
        });
        assert(false);
    }catch(int i){assert(i==2&&seen==8);}
}
int main(){
    Batches();Cache();Pages();
    std::cout<<"Overlapping lanes, batch isolation, cache sharing/retry and page ordering OK\n";
}
