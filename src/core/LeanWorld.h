#pragma once
#include "EarthWorld50.h"
#include "LeanStatus.h"
#include <thread>
#include <chrono>
#include <map>
#include <set>
#include <memory>
namespace OASIS {
// Background publication only appends validated mappings. Old views remain valid
// until terrain workers have stopped, even when a new file arrives during play.
class LeanWorld{
    using Path=std::filesystem::path;
    Path dir_;
    std::vector<std::unique_ptr<EarthWorld50>> maps_;
    std::set<Path> published_;
    std::map<Path,std::pair<uintmax_t,std::filesystem::file_time_type>> seen_;
    std::atomic<double> maximum_{};
    std::jthread reader_;

    std::string Label(const Path& path)const{
        if(path==dir_/"world50.gpu")return "WORLD50 50 M";
        auto raw=path.stem().u8string();
        std::string label;
        for(auto c:raw){
            if(c>='a'&&c<='z')c-=32;
            if((c>='A'&&c<='Z')||(c>='0'&&c<='9'))label+=char(c);
            else if(!label.empty()&&label.back()!=' ')label+=' ';
        }
        if(label.starts_with("WORLD50 "))label.erase(0,8);
        if(label.empty())label="VARIANTE";
        if(path.parent_path().parent_path().parent_path().filename()=="variants"){
            auto key=path.parent_path().filename().u8string();
            if(key.size()>=6){
                label=label.substr(0,8)+" ";
                for(size_t i=0;i<6;++i)label+=char(key[i]>='a'&&key[i]<='z'?key[i]-32:key[i]);
            }
        }
        return label;
    }
    void Open(const Path& path,std::stop_token stop,bool reference=false){
        if(published_.contains(path))return;
        // Keep the cancelled Strates experiment on disk, outside the cycle.
        if(!reference&&path.parent_path().filename()=="8c611df25182ea4d60ce805822e7fc013cb560a3"&&
           path.parent_path().parent_path().filename()=="strates")return;
        auto& s=Lean::state;
        try{
            std::error_code ec;
            const auto size=std::filesystem::file_size(path,ec);
            if(ec||size<56)return;
            const auto stamp=std::make_pair(size,std::filesystem::last_write_time(path));
            auto it=seen_.find(path);
            if(it!=seen_.end()&&it->second==stamp)return;
            std::ifstream f(path,std::ios::binary);
            char tag[8]{},footer[8]{};
            if(!f.read(tag,8)||!f.seekg(-20,std::ios::end)||!f.read(footer,8))return;
            seen_[path]=stamp;
            // Only complete World50 containers enter the catalogue. No extension filter.
            if(std::memcmp(footer,"W50READY",8))return;
            if(!std::memcmp(tag,"W50DICT1",8)){
                char codec[8]{};
                if(f.seekg(8)&&f.read(codec,8)&&!std::memcmp(codec,"OASW50C1",8))return;
            }
            if(!EarthWorld50::Supports(tag)){++s.errors;return;}
            auto list=std::make_shared<Lean::List>(*s.catalog.load());
            s.indexPercent=0;s.indexing=int(list->size());
            auto map=std::make_unique<EarthWorld50>();
            auto entry=std::make_shared<Lean::Entry>(Label(path),size,map.get());
            if(reference)entry->type=Lean::Surface::World50;
            else if(path==dir_/"world50-spatial.gpu")entry->type=Lean::Surface::Spatial;
            auto maximum=maximum_.load();
            map->LoadLean(path,*entry,maximum,reference?nullptr:maps_.front().get(),stop);
            list->push_back(entry);
            if(entry->hydro){
                auto control=std::make_shared<Lean::Entry>("VALJ LIDAR",size,entry->world);
                control->hydro=entry->hydro;control->observed=true;
                list->push_back(control);
            }
            maps_.push_back(std::move(map));
            published_.insert(path);
            if(reference)s.original=size;
            maximum_=maximum;
            s.catalog.store(list);
        }catch(...){++s.errors;}
        s.indexing=0;
    }
    void Progress(){
        auto& s=Lean::state;
        int phase=maps_.empty()?Lean::Waiting:Lean::Ready;
        bool error=false;
        for(const auto& file:std::filesystem::directory_iterator(dir_)){
            if(file.path().extension()!=".status"||!file.is_regular_file())continue;
            if(file.path().filename()=="variant-cables-4621beb5d98651efa459d639ab22db5a09ed96cf.status")continue;
            std::ifstream status(file.path());
            std::string key;uint64_t done,total,a,b;
            if(!(status>>key>>done>>total>>a>>b))continue;
            if(key=="ERROR"||key=="MISSING"){error=true;continue;}
            if(key=="READY")continue;
            s.done=done;s.total=total;
            if(a)s.original=a;
            s.spatial=b;
            phase=key=="COPY"?Lean::Copy:key=="CHECK"?Lean::Check:Lean::Pack;
            s.phase=phase;return;
        }
        s.phase=error?Lean::Error:phase;
    }
    void Run(std::stop_token stop){
        do{
            try{
                Progress();
                Open(dir_/"world50.gpu",stop,true);
                if(!maps_.empty()){
                    std::vector<Path> files;
                    auto collect=[&](const auto& f){
                        if(f.is_regular_file()&&!f.is_symlink()&&!published_.contains(f.path()))
                            files.push_back(f.path());
                    };
                    for(const auto& f:std::filesystem::directory_iterator(dir_)){
                        const auto ext=f.path().extension();
                        if(ext!=".part"&&ext!=".partial"&&ext!=".status"&&ext!=".log"&&ext!=".lock")collect(f);
                    }
                    auto scan=[&](const Path& variants){
                        std::error_code ec;
                        std::filesystem::recursive_directory_iterator it(variants,
                            std::filesystem::directory_options::skip_permission_denied,ec),end;
                        for(;!ec&&it!=end;it.increment(ec)){
                            if(!it->is_symlink(ec)&&it->is_regular_file(ec)&&!published_.contains(it->path()))
                                files.push_back(it->path());
                        }
                    };
                    scan(dir_/"variants");
                    // Other teams explicitly publish in their own variants folder.
                    // Do not open their work files, executables or original world50.gpu.
                    if(dir_.parent_path().filename()==".oasis-local"){
                        const auto repo=dir_.parent_path().parent_path();
                        std::error_code ec;
                        std::filesystem::directory_iterator it(repo.parent_path(),ec),end;
                        for(;!ec&&it!=end;it.increment(ec)){
                            auto path=it->path();
                            if(!path.filename().u8string().starts_with(u8"OASIS-")||
                               !it->is_directory(ec)||it->is_symlink(ec)||std::filesystem::equivalent(repo,path,ec))continue;
                            scan(path/".oasis-local"/"world50"/"variants");
                        }
                    }
                    std::sort(files.begin(),files.end());
                    for(const auto& path:files){
                        if(stop.stop_requested())return;
                        Open(path,stop);
                    }
                }
            }catch(...){Lean::state.phase=Lean::Error;}
            std::this_thread::sleep_for(std::chrono::milliseconds(200));
        }while(!stop.stop_requested());
    }
public:
    explicit LeanWorld(const Path& assets){
        auto& s=Lean::state;
        s.Reset();
        std::ifstream in(assets/"world50.directory",std::ios::binary);
        if(!in)in.open(assets/"spatial.path",std::ios::binary);
        std::string path;
        if(!std::getline(in,path)||path.empty()){s.phase=Lean::Missing;return;}
        dir_=Path(std::u8string(path.begin(),path.end()));
        reader_=std::jthread([this](std::stop_token token){Run(token);});
    }
    ~LeanWorld(){
        reader_.request_stop();if(reader_.joinable())reader_.join();
        Lean::state.enabled=false;Lean::state.reach=nullptr;Lean::state.current=nullptr;Lean::state.cables=nullptr;
    }
    const EarthWorld50& Current(const EarthWorld50& empty)const{
        const auto* map=Lean::state.current.load();
        return map?*map:empty;
    }
    double Maximum()const{return maximum_.load();}
};
}
