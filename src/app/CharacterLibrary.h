#pragma once
#include "../core/HairScene.h"
#include "FaceLibrary.h"
#include <charconv>
#include <map>

namespace OASIS::Social::Review {
struct CharacterLibrary {
    using Recipe=Hair02::CharacterRecipe;
    using Mesh=Hair02::CharacterMesh;
    using Path=std::filesystem::path;
    static constexpr int base=17;
    std::map<int,Recipe> entries{{base,Recipe{}}};
    Path root;
    static std::string name(int id){return "Lara"+std::to_string(id);}
    void open(const Path& folder){
        root=folder;
        std::error_code ec;
        for(std::filesystem::directory_iterator it(root,ec),end;!ec&&it!=end;it.increment(ec)){
            auto text=it->path().filename().u8string();
            if(!text.starts_with(u8"Lara"))continue;
            int id=0;
            auto p=reinterpret_cast<const char*>(text.data());
            auto parsed=std::from_chars(p+4,p+text.size(),id);
            if(parsed.ec!=std::errc{}||parsed.ptr!=p+text.size()||id<=base)continue;
            std::ifstream file(it->path()/"recipe.ini");
            std::string line;
            if(!std::getline(file,line)||(line!="Lara17.v1"&&line!="Lara17.v2"&&line!="Lara17.v3"))continue;
            bool hasLook=line=="Lara17.v3";
            const int fields=line=="Lara17.v1"?int(Recipe::EyeSize):int(Recipe::Count);
            Recipe recipe;
            int k=0;
            while(k<fields&&std::getline(file,line)){
                auto key=std::string(Recipe::fields[k].key)+"=";
                if(!line.starts_with(key))break;
                int v;
                auto result=std::from_chars(line.data()+key.size(),line.data()+line.size(),v);
                if(result.ec!=std::errc{}||result.ptr!=line.data()+line.size()||v<Recipe::low(k)||v>Recipe::high(k))break;
                recipe.values[k++]=v;
            }
            if(k==fields&&(!hasLook||Portrait::read(file,recipe.look)))entries.emplace(id,recipe);
        }
    }
    int adjacent(int id,int direction)const{
        auto i=entries.find(id);
        if(direction>0&&std::next(i)!=entries.end())++i;
        if(direction<0&&i!=entries.begin())--i;
        return i->first;
    }
    // Publish only a complete directory. Never overwrite Lara17 or a previous character.
    int write(const Mesh& mesh,const Recipe& recipe,const std::vector<Mesh::Packed>& data)const{
        if(root.empty())throw std::runtime_error("No character directory");
        std::filesystem::create_directories(root);
        int id=base+1;
        Path folder,tmp;
        for(;;++id){
            folder=root/name(id);tmp=root/(name(id)+".partial");
            if(!std::filesystem::exists(folder)&&std::filesystem::create_directory(tmp))break;
        }
        try{
            auto duplicate=[&](const std::string& extension){
                auto path=tmp/(name(id)+extension);
                auto input=mesh.source;input.replace_extension(extension);
                std::filesystem::copy_file(input,path);
                return path;
            };
            for(bool face:{false,true}){
                std::fstream out;
                out.exceptions(std::ios::badbit|std::ios::failbit);
                out.open(duplicate(face?".face":".bin"),std::ios::binary|std::ios::out|std::ios::in);
                for(auto& b:mesh.blocks)if(b.facial==face){
                    out.seekp(b.fileOffset);
                    out.write(reinterpret_cast<const char*>(data.data()+b.first),
                              std::streamsize(b.count)*b.samples*sizeof(Mesh::Packed));
                }
                out.close();
            }
            for(auto ext:{".rig",".roots",".clips",".morph",".identity"})duplicate(ext);
            auto license=mesh.source.parent_path()/"ICT-FaceKit-LICENSE.txt";
            std::filesystem::copy_file(license,tmp/license.filename());
            for(unsigned k=1;k<=Hair02::GuideBank::levels;k++)duplicate(".guides"+std::to_string(k));
            std::ofstream out;
            out.exceptions(std::ios::badbit|std::ios::failbit);
            out.open(tmp/"recipe.ini");out<<"Lara17.v3\n";
            for(int i=0;i<Recipe::Count;i++)out<<Recipe::fields[i].key<<'='<<recipe.values[i]<<'\n';
            Portrait::write(out,recipe.look);
            out.close();
            std::filesystem::rename(tmp,folder);
        }catch(...){
            std::error_code ec;std::filesystem::remove_all(tmp,ec);throw;
        }
        return id;
    }
};
}
