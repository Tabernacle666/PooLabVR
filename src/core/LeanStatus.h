#pragma once
#include <atomic>
#include <cstdint>
namespace OASIS::Lean {
enum Stage {Waiting, Missing, Copy, Pack, Check, Ready, Error};
struct Status {
    std::atomic<bool> enabled{},refreshing{};
    std::atomic<int> active{},wanted{},available{1},phase{Waiting},failed{};
    std::atomic<uint64_t> done{},total{},original{},spatial{},blocks{},packed{};
    std::atomic<unsigned> vegetation{};
    std::atomic<int> indexing{},indexPercent{},surfacePercent{};
    bool SwitchPending()const{
        int target=wanted.load();
        return enabled&&!refreshing&&target!=active&&(available.load()&(1<<target));
    }
    void Cycle(int step){
        if(enabled)wanted=(wanted.load()+3+step)%3;
    }
    void Reject(int mode){
        failed.fetch_or(1<<mode);
        available.fetch_and(~(1<<mode));
        if(active==mode)wanted=0;
    }
};
inline Status state;
}
