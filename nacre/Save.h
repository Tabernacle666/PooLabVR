#pragma once
#include "Ride.h"
#include <future>
#include <chrono>

namespace OASIS::Nacre {
namespace fs=std::filesystem;
// One small file for the rider, one per visited tile. Replace only changed
// tiles, then the pose. Interrupted writes leave the previous file intact.
struct Save {
    using Key=Surface::Key;
    struct State {
        double x,z,yaw,phase;
        std::array<int,Ride::Count> settings;
        int cockpit;
    };
    fs::path dir;
    std::future<bool> job;
    std::set<Key> pending;
    double due{};
    static fs::path path(const fs::path& root,Key k){
        return root/(std::to_string(k.first)+"_"+std::to_string(k.second)+".mm");
    }
    template<class T> static bool read(const fs::path& name,T& value){
        std::ifstream f(name,std::ios::binary);
        return f.read(reinterpret_cast<char*>(&value),sizeof(value))&&f.peek()==EOF;
    }
    template<class T> static bool write(const fs::path& name,const T& value){
        fs::path tmp=name;tmp+=".tmp";
        std::ofstream f(tmp,std::ios::binary|std::ios::trunc);
        f.write(reinterpret_cast<const char*>(&value),sizeof(value));
        f.close();
        if(!f)return false;
        std::error_code ec;
        fs::rename(tmp,name,ec);
        return !ec;
    }
    void open(Ride& r,const fs::path& root){
        dir=root/"terra-v1";
        std::error_code ec;
        fs::create_directories(dir,ec);
        if(ec){r.saveError=true;return;}
        State s{};
        if(read(dir/"ride",s)&&s.x>=-Terra::R&&s.x<=5*Terra::stride+Terra::R&&std::abs(s.z)<=Terra::R&&
           std::abs(s.yaw)<=3.142&&std::isfinite(s.phase)){
            r.red.x=s.x;r.red.z=s.z;r.red.yaw=s.yaw;r.phase=s.phase;r.cockpit=s.cockpit==1;
            for(int i=0;i<Ride::Count;i++)r.value[i]=std::clamp(s.settings[i],Ride::dial[i].low,Ride::dial[i].high);
        }
        for(fs::directory_iterator i(dir,ec),end;i!=end&&!ec;i.increment(ec)){
            if(i->path().extension()!=".mm")continue;
            Key k;Surface::Tile tile;
            if(std::sscanf(i->path().stem().string().c_str(),"%d_%d",&k.first,&k.second)==2&&read(i->path(),tile))
                {r.ground.tiles.emplace(k,tile);r.ground.rebuild(k);}
        }
        r.support(1);
    }
    void complete(Ride& r){
        if(!job.valid())return;
        r.saveError=!job.get();
        if(r.saveError){r.ground.dirty.merge(pending);r.changed=true;}
        pending.clear();
    }
    void sync(Ride& r,double now,bool flush=false){
        if(dir.empty())return;
        if(job.valid()&&!flush&&job.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return;
        complete(r);
        if(!r.changed||(!flush&&now<due))return;
        due=now+2.;
        State state{r.red.x,r.red.z,r.red.yaw,r.phase,r.value,r.cockpit};
        pending.swap(r.ground.dirty);
        std::map<Key,Surface::Tile> edits;
        for(auto key:pending)edits.emplace(key,r.ground.tiles.at(key));
        r.changed=false;
        job=std::async(std::launch::async,[root=dir,state,edits=std::move(edits)]{
            for(auto& [k,tile]:edits)if(!write(path(root,k),tile))return false;
            return write(root/"ride",state);
        });
        if(flush)complete(r);
    }
};
}
