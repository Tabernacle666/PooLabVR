#pragma once
#include "EarthWorld50.h"
#include "LeanStatus.h"
#include <thread>
#include <chrono>
#include <memory>
namespace OASIS {
// Both mappings are immutable and survive all frame switches and background jobs.
// Only the frame owner publishes active after draining outgoing terrain jobs.
class LeanWorld{
    std::filesystem::path dir_;
    std::unique_ptr<EarthWorld50> maps_[3];
    std::atomic<double> maximum_{};
    std::jthread reader_;
    void Open(int i){
        auto& s=Lean::state;
        if(maps_[i]||(s.failed.load()&(1<<i)))return;
        auto path=dir_/(i==1?"world50.gpu":"world50-spatial.gpu");
        if(!std::filesystem::is_regular_file(path))return;
        s.indexPercent=0;s.indexing=i;
        try{
            auto map=std::make_unique<EarthWorld50>();
            auto maximum=maximum_.load();
            map->LoadLean(path,i,maximum);
            if(i==1)s.original=std::filesystem::file_size(path);
            else s.spatial=std::filesystem::file_size(path);
            maximum_=maximum;
            maps_[i]=std::move(map);
            s.available.fetch_or(1<<i);
        }catch(...){s.Reject(i);}
        s.indexing=0;
    }
    void Run(std::stop_token stop){
        auto& s=Lean::state;
        do{
            try{
                std::ifstream status(dir_/"spatial.status");
                std::string phase;uint64_t done,total,a,b;
                if(status>>phase>>done>>total>>a>>b){
                    s.done=done;s.total=total;
                    if(a)s.original=a;
                    if(b)s.spatial=b;
                    s.phase=phase=="READY"?Lean::Ready:phase=="COPY"?Lean::Copy:
                        phase=="PACK"?Lean::Pack:phase=="CHECK"?Lean::Check:
                        phase=="MISSING"?Lean::Missing:Lean::Error;
                }
                Open(1);
                if(!stop.stop_requested())Open(2);
                if(maps_[1]&&maps_[2]){s.phase=Lean::Ready;return;}
            }catch(...){s.phase=Lean::Error;}
            std::this_thread::sleep_for(std::chrono::milliseconds(200));
        }while(!stop.stop_requested());
    }
public:
    explicit LeanWorld(const std::filesystem::path& assets){
        auto& s=Lean::state;
        s.available=1;s.active=0;s.wanted=0;s.refreshing=false;s.failed=0;
        s.phase=Lean::Waiting;s.indexing=0;s.blocks=0;s.packed=0;
        s.original=0;s.spatial=0;s.enabled=true;
        std::ifstream in(assets/"spatial.path",std::ios::binary);
        std::string path;
        if(!std::getline(in,path)||path.empty()){s.phase=Lean::Missing;return;}
        dir_=std::filesystem::path(std::u8string(path.begin(),path.end()));
        reader_=std::jthread([this](std::stop_token token){Run(token);});
    }
    ~LeanWorld(){reader_.request_stop();if(reader_.joinable())reader_.join();Lean::state.enabled=false;}
    const EarthWorld50& Current(const EarthWorld50& empty)const{
        const int mode=Lean::state.active.load();
        return mode?*maps_[mode]:empty;
    }
    double Maximum()const{return maximum_.load();}
};
}
