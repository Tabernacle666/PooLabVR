#pragma once
#include "../core/CharacterRecipe.h"
#include <map>
#include <future>
#include <chrono>
#include <optional>

namespace OASIS::Social::Review {
// A face has no copy of the body, skin weights, hair, expression samples
// or topology. The legacy fields allow an old hand-edited face to be kept.
struct Portrait {
    using Recipe=Hair02::CharacterRecipe;
    Hair02::FaceLook look;
    std::array<int,Recipe::Count-Recipe::Jaw> legacy{};
    Portrait()=default;
    explicit Portrait(const Recipe& recipe):look(recipe.look){
        std::copy(recipe.values.begin()+Recipe::Jaw,recipe.values.end(),legacy.begin());
    }
    bool operator==(const Portrait&)const=default;
    void apply(Recipe& recipe)const{
        recipe.look=look;
        std::copy(legacy.begin(),legacy.end(),recipe.values.begin()+Recipe::Jaw);
    }
    static void write(std::ostream& out,const Hair02::FaceLook& f){
        out<<f.id<<' '<<f.iris<<' '<<f.lips<<' '<<f.skin<<' '<<f.elf<<'\n';
    }
    static bool read(std::istream& in,Hair02::FaceLook& f){
        return (in>>f.id>>f.iris>>f.lips>>f.skin>>f.elf)&&f.valid();
    }
    bool load(const std::filesystem::path& path){
        std::ifstream in(path);
        std::string version;
        if(!(in>>version)||version!="Visage.ICT1"||!read(in,look))return false;
        for(auto& v:legacy)if(!(in>>v)||v < -Recipe::range||v>Recipe::range)return false;
        return true;
    }
};
struct FaceLibrary {
    using Recipe=Hair02::CharacterRecipe;
    using Path=std::filesystem::path;
    static constexpr int slots=Hair02::FaceLook::slots;
    using Status=Hair02::FaceStatus;
    using enum Hair02::FaceStatus;
    Path root;
    std::map<int,Portrait> entries{{0,Portrait{}}};
    std::optional<Portrait> previous;
    std::mt19937 random{std::random_device{}()};
    int cursor=0,actionSlot=0;
    Status status=Idle;
    Portrait pending;
    std::future<bool> task;
    Path file(int id)const{return root/("Visage"+std::to_string(id)+".ini");}
    void open(const Path& path){
        root=path;
        for(int id=1;id<=slots;++id){
            Portrait face;
            if(face.load(file(id)))entries.emplace(id,face);
        }
    }
    int matching(const Recipe& r)const{
        Portrait face(r);
        for(auto& [id,value]:entries)if(face==value)return id;
        return -1;
    }
    void browse(Recipe& r,int step){
        int id=matching(r);
        if(id>=0)cursor=id;
        if(!step)return;
        if(id<0)previous=Portrait(r);
        auto it=entries.find(cursor);
        if(it==entries.end())it=entries.begin();
        if(step>0)it=std::next(it)==entries.end()?entries.begin():std::next(it);
        else if(id>=0)it=it==entries.begin()?std::prev(entries.end()):std::prev(it);
        cursor=it->first;
        it->second.apply(r);
    }
    void generate(Recipe& r,int step){
        if(!step)return;
        if(step<0){
            if(previous){
                auto current=Portrait(r);
                previous->apply(r);previous=current;
            }
            return;
        }
        previous=Portrait(r);
        // Keep the chosen palette and ears while auditioning new identities.
        Portrait next;
        next.look=r.look;
        do{
            next.look.id=int(random()&0x7fffffffu);
        }while(!next.look.id||next.look.id==r.look.id||
               std::any_of(entries.begin(),entries.end(),[&](auto& e){return e.second.look.id==next.look.id;}));
        next.apply(r);
    }
    void cancel(){
        if(!task.valid())status=Idle;
    }
    void save(const Recipe& r){
        if(task.valid())return;
        if(root.empty()){status=Error;return;}
        actionSlot=matching(r);
        if(actionSlot>=0){status=Already;return;}
        actionSlot=1;
        while(entries.contains(actionSlot))++actionSlot;
        if(actionSlot>slots){status=Full;return;}
        pending=Portrait(r);
        status=Saving;
        task=std::async(std::launch::async,[path=file(actionSlot),face=pending]{
            // Do not replace a file created by another session.
            std::filesystem::create_directories(path.parent_path());
            auto tmp=path;
            tmp+="."+std::to_string(std::random_device{}())+".partial";
            std::ofstream out(tmp);
            out<<"Visage.ICT1\n";
            Portrait::write(out,face.look);
            for(auto v:face.legacy)out<<v<<' ';
            out.close();
            std::error_code ec;
            bool ok=out&&std::filesystem::copy_file(tmp,path,ec);
            std::filesystem::remove(tmp,ec);
            return ok;
        });
    }
    void remove(const Recipe& r){
        if(task.valid())return;
        int id=matching(r);
        if(id<=0){status=NoSlot;return;}
        if(status!=Confirm||actionSlot!=id){actionSlot=id;status=Confirm;return;}
        status=Removing;
        task=std::async(std::launch::async,[path=file(id)]{
            return std::filesystem::remove(path);
        });
    }
    bool collect(Recipe& r){
        if(!task.valid()||task.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return false;
        try{
            if(!task.get())status=Error;
            else if(status==Saving){
                entries.emplace(actionSlot,pending);cursor=actionSlot;status=Saved;
            }else{
                const auto& erased=entries.at(actionSlot);
                if(previous&&*previous==erased)previous.reset();
                if(Portrait(r)==erased)entries.at(0).apply(r);
                entries.erase(actionSlot);
                if(cursor==actionSlot)cursor=0;
                status=Removed;
            }
        }catch(const std::exception&){status=Error;}
        return true;
    }
};
}
