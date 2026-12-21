#pragma once
#include "Portal.h"
#include <future>
#include <chrono>
#include <filesystem>
#include <fstream>

namespace OASIS::Strates {
struct Journal {
    std::filesystem::path dir;
    std::future<bool> pending;
    double next{};
    bool wroteMine{},wroteBench{};
    unsigned published{};
    static bool save(const std::filesystem::path& file,const char* bytes,size_t n){
        auto tmp=file;tmp+=".tmp";
        std::ofstream out(tmp,std::ios::binary|std::ios::trunc);
        out.write(bytes,std::streamsize(n));out.close();
        if(!out)return false;
        std::error_code ec;std::filesystem::rename(tmp,file,ec);
        return !ec;
    }
    void open(Portal& portal,const std::filesystem::path& root){
        dir=root;portal.start();
        std::ifstream f(root/"strates-2.mine",std::ios::binary);
        if(!f)f.open(root/"strates-1.mine",std::ios::binary);
        if(!f)return;
        static_assert(sizeof(Edit)==20);
        Edit e;
        while(f.read(reinterpret_cast<char*>(&e),sizeof e)){
            if(!Matter::valid(e)){portal.saveError=true;break;}
            portal.mine->set(e);
        }
        if(f.gcount()!=0)portal.saveError=true;
        portal.mine->rebuild();portal.recover();
    }
    void sync(Portal& p,double now,bool flush=false){
        if(dir.empty())return;
        if(pending.valid()){
            if(!flush&&pending.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return;
            if(!pending.get()){
                p.saveError=true;if(wroteMine)p.changed=true;if(wroteBench)published=0;
            }
        }
        wroteMine=p.changed&&(flush||now>=next||p.mode!=Portal::Free);
        wroteBench=p.reportRevision!=published;
        if(!wroteMine&&!wroteBench)return;
        std::vector<Edit> snapshot;
        if(wroteMine){
            snapshot.reserve(p.mine->history.size());
            for(auto& change:p.mine->history)snapshot.push_back(change.edit);
            p.changed=false;next=now+2;
        }
        published=p.reportRevision;
        pending=std::async(std::launch::async,[root=dir,writeMine=wroteMine,edits=std::move(snapshot),
                           csv=wroteBench?p.report:std::string{}]{
            bool ok=csv.empty()||save(root/"strates.csv",csv.data(),csv.size());
            if(writeMine)ok=save(root/"strates-2.mine",reinterpret_cast<const char*>(edits.data()),edits.size()*sizeof(Edit))&&ok;
            return ok;
        });
        if(flush&&!pending.get())p.saveError=true;
    }
};
}
