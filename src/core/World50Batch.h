#pragma once
#include <condition_variable>
#include <exception>
#include <mutex>
#include <span>
#include <stdexcept>
#include <vector>

namespace OASIS {
// Waiting callers lend their inputs/outputs until completion. An available
// caller drains the queue immediately. No timer, speculative reads or extra
// worker threads. Each lane owns its stream and all of its staging buffers.
template<class Request,class Lane>
class WorldBatchQueue {
    struct Ticket {
        std::span<const Request> requests;
        std::exception_ptr error;
        std::condition_variable wake;
        bool done{};
        explicit Ticket(std::span<const Request> r):requests(r){}
    };
    std::mutex lock_;
    std::vector<Lane> lanes_;
    std::vector<Lane*> idle_;
    std::vector<Ticket*> waiting_;

    static void Execute(Lane& lane,const std::vector<Ticket*>& batch)noexcept{
        if(batch.size()>1){
            try{
                size_t count=0;
                for(auto* t:batch)count+=t->requests.size();
                std::vector<Request> all;
                all.reserve(count);
                for(auto* t:batch)all.insert(all.end(),t->requests.begin(),t->requests.end());
                lane(std::span<const Request>(all));
                return;
            }catch(...){
                // A corrupt block must not reject other callers or archives.
                // Retry the original requests separately on the same GPU.
            }
        }
        for(auto* t:batch){
            try{lane(t->requests);}
            catch(...){t->error=std::current_exception();}
        }
    }
public:
    explicit WorldBatchQueue(size_t lanes):lanes_(lanes){
        if(!lanes)throw std::invalid_argument("Missing World50 stream");
        idle_.reserve(lanes);
        for(auto& lane:lanes_)idle_.push_back(&lane);
    }
    size_t Waiting(){
        std::lock_guard guard(lock_);
        return waiting_.size();
    }
    void Run(std::span<const Request> requests){
        if(requests.empty())return;
        Ticket self(requests);
        std::unique_lock guard(lock_);
        waiting_.push_back(&self);
        self.wake.wait(guard,[&]{
            return self.done||(!idle_.empty()&&!waiting_.empty()&&waiting_.front()==&self);
        });
        if(!self.done){
            Lane* lane=idle_.back();idle_.pop_back();
            std::vector<Ticket*> batch;
            batch.swap(waiting_);
            guard.unlock();
            Execute(*lane,batch);
            guard.lock();
            idle_.push_back(lane);
            for(auto* t:batch){
                t->done=true;
                if(t!=&self)t->wake.notify_one();
            }
            if(!waiting_.empty())waiting_.front()->wake.notify_one();
        }
        guard.unlock();
        if(self.error)std::rethrow_exception(self.error);
    }
};
}
