#pragma once
#include "../core/HairScene.h"
#include "../core/LaraPanel.h"
#include "CharacterLibrary.h"
#include <windows.h>
#include <condition_variable>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>

namespace OASIS::Social::Review {
// One profile per Windows user, independent of the build and checkout.
// Only explicit choices are recorded. Transient gestures, tracked poses
// and the current dynamics never become preferences.
class HairPreferences {
    using Values=std::map<std::string,int>;
    std::filesystem::path file;
    Values selected,pending;
    std::mutex lock;
    std::condition_variable wake;
    bool closing=false;
    using Recipe=Hair02::CharacterRecipe;
    std::shared_ptr<Hair02::Layout> scene=Hair02::model;
    Recipe requested,exportRecipe;
    std::optional<Recipe> rebuild,archive;
    std::atomic_int completed{0};
    std::thread writer;
    static std::filesystem::path location(){
        DWORD size=GetEnvironmentVariableW(L"LOCALAPPDATA",nullptr,0);
        if(!size)return {};
        std::wstring dir(size,L'\0');
        DWORD n=GetEnvironmentVariableW(L"LOCALAPPDATA",dir.data(),size);
        if(!n||n>=size)return {};
        dir.resize(n);
        return std::filesystem::path(dir)/L"OASIS"/L"Hair02"/L"preferences.ini";
    }
    bool publish(const Values& values)const{
        std::error_code error;
        std::filesystem::create_directories(file.parent_path(),error);
        if(error)return false;
        auto temporary=file;
        temporary+=L"."+std::to_wstring(GetCurrentProcessId())+L".tmp";
        std::ofstream out(temporary,std::ios::trunc);
        for(auto& [key,value]:values)out<<key<<"="<<value<<'\n';
        out.close();
        if(out&&MoveFileExW(temporary.c_str(),file.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))return true;
        std::filesystem::remove(temporary,error);
        return false;
    }
    void writeLoop(){
        for(;;){
            Values copy;
            std::optional<Recipe> build,write;
            {
                std::unique_lock guard(lock);
                wake.wait(guard,[this]{return closing||!pending.empty()||rebuild||archive;});
                if(closing&&pending.empty()&&!archive)return;
                copy.swap(pending);build.swap(rebuild);write.swap(archive);
            }
            if(build)try{
                auto& mesh=scene->character;
                auto shape=mesh.preview(*build,mesh.bake(*build));
                mesh.ready.store(std::move(shape));
            }catch(const std::exception&){OutputDebugStringW(L"Character preview failed.\n");}
            if(write)try{
                auto& mesh=scene->character;
                completed=library.write(mesh,*write,mesh.bake(*write));
            }catch(const std::exception&){completed=-2;}
            if(!copy.empty()&&!file.empty()&&!publish(copy))OutputDebugStringW(L"Hair02 preferences could not be saved.\n");
        }
    }
    int get(const char* key,int fallback,int lo,int hi)const{
        auto it=selected.find(key);
        if(it==selected.end()||it->second<lo||it->second>hi)return fallback;
        return it->second;
    }
public:
    CharacterLibrary library;
    FaceLibrary faces;
    Recipe recipe;
    Hair02::Page personRow=Hair02::Page::Shape,faceRow=Hair02::Page::Generate;
    int pose=0;
    void exportCharacter(){
        if(Hair02::exportStatus.load()==-1)return;
        Hair02::exportStatus=-1;
        exportRecipe=recipe;
        {
            std::lock_guard guard(lock);archive=recipe;
        }
        wake.notify_one();
    }
    void collectCharacter(){
        int id=completed.exchange(0);
        if(!id)return;
        if(id>0){
            library.entries[id]=exportRecipe;
            Hair02::selectedCharacter=id;
        }
        Hair02::exportStatus=id;
    }
    void schedule(){
        Hair02::faceColour=recipe.look.colour();
        if(requested==recipe)return;
        if(Hair02::exportStatus.load()!=-1)Hair02::exportStatus=0;
        if(requested.sameGeometry(recipe)){requested=recipe;return;}
        requested=recipe;
        {
            std::lock_guard guard(lock);rebuild=recipe;
        }
        wake.notify_one();
    }
    Hair02::Page row=Hair02::Page::Style;
    HairPreferences():file(location()){
        Hair02::exportStatus=0;Hair02::selectedCharacter=CharacterLibrary::base;
        if(!file.empty()){
            library.open(file.parent_path()/L"Characters");
            faces.open(file.parent_path()/L"Faces");
        }
        std::ifstream in(file);
        for(std::string row;std::getline(in,row);){
            auto equal=row.find('=');
            if(equal==std::string::npos)continue;
            std::istringstream input(row.substr(equal+1));
            int value;char extra;
            if((input>>value)&&!(input>>extra))selected[row.substr(0,equal)]=value;
        }
        writer=std::thread([this]{writeLoop();});
    }
    ~HairPreferences(){
        if(!writer.joinable())return;
        {
            std::lock_guard guard(lock);
            closing=true;
        }
        wake.notify_one();
        writer.join();
    }
    void restore(unsigned& mouth,int& brow,unsigned& breath,bool& limits,int poseCount,int profileCount){
        using namespace OASIS::Hair02;
        const int n=model->hair.cutRange();
        lengthMode=get("length",0,-n,n);
        // New keys: the old maximum becomes the centre. Neither the
        // legacy infill length nor the lock wave defines a fibre shape.
        guideLevel=get("guides",GuideBank::middle,0,GuideBank::levels-1);
        density=get("density7",Scalp::middle,0,Scalp::levels-1);
        const int clip=get("clip",1,0,13);
        hairstyle=HairStyle::fromKey(clip);
        chaos=get("chaos",HairStyle::Smooth,0,HairStyle::Storm2);
        constexpr int steps=HairStyle::steps;
        curlCorrection=get("curlCorrection",0,0,steps);
        // All old positions are at or below the new minimum, including
        // the saved former maximum. Only the new key can select >2x.
        relief=get("relief2x",0,0,steps);
        puff=get("puff",steps-get("softness",steps/2,0,steps),0,steps);
        // The separate lock wave row was removed before Relief.
        const int oldRow=get("row",0,0,int(Page::Shape)-2);
        const int initial=oldRow==2?int(Page::Chaos):oldRow-int(oldRow>2);
        const int prior=get("panelRow",initial,0,int(Page::Shape)-3);
        // Guides was inserted before Length, then CORR CRANE before Density.
        const int guided=get("guideRow",prior+int(prior>=int(Page::Guides)-1),0,int(Page::Shape)-2);
        int old=get("correctionRow",guided+int(guided>=int(Page::CurlCorrection)),0,int(Page::Shape)-1);
        row=Page(old<int(Page::Mouth)?old:0);
        showDetails=get("details",0,0,1)!=0;
        faceRow=Page(int(Page::Generate)+get("faceRow",0,0,int(Page::Count)-int(Page::Generate)-1));
        int priorPerson=get("personRow",old<int(Page::Mouth)?int(Page::Shape):old,int(Page::Mouth),int(Page::Shape)+Recipe::EyeSize-1);
        personRow=Page(get("personRow2",priorPerson,int(Page::Mouth),int(Page::Details)));
        if(personRow>=Page::Shape&&personRow<Page::Export){
            int k=int(personRow)-int(Page::Shape);
            if(k>=Recipe::Jaw||(!showDetails&&!Recipe::primary(k)))personRow=Page::Shape;
        }
        // An explicitly loaded baked character already has these coordinates.
        // The standard Hair02 launcher always edits the Lara17 source.
        auto baked=scene->character.source.parent_path()/"recipe.ini";
        if(!std::filesystem::exists(baked)){
            for(int k=0;k<Recipe::Count;k++)
                recipe.values[k]=get(Recipe::fields[k].key,recipe.values[k],Recipe::low(k),Recipe::high(k));
            using Look=Hair02::FaceLook;
            recipe.look={get("identity",0,0,std::numeric_limits<int>::max()),get("iris",0,0,Look::lastEye),
                         get("lips",0,0,Look::lastLip),get("skinTone",0,0,Look::lastSkin),get("elf",0,0,100)};
        }else{
            std::ifstream input(baked);
            std::string line;
            Hair02::FaceLook look;
            if(std::getline(input,line)&&line=="Lara17.v3"){
                for(int k=0;k<Recipe::Count;++k)std::getline(input,line);
                if(Portrait::read(input,look))recipe.look={0,look.iris,look.lips,look.skin,0};
            }
        }
        schedule();
        candleSettings.store({uint8_t(get("candles",CandleSettings::Ballet,0,CandleSettings::Count-1)),
                              uint8_t(get("light",CandleSettings::neutral,0,2*CandleSettings::neutral))});
        resolution=get("grid",0,0,int(std::size(Scalp::grids))-1);
        gauge=get("calibre",Scalp::normalGauge,0,int(std::size(Scalp::gauges))-1);
        colour.hue=get("colour",0,0,int(std::size(HairColour::ramps))-1);
        colour.shade=get("shade",HairColour::neutral,0,HairColour::steps);
        colour.variation=get("variation",0,0,HairColour::steps);
        colour.coherence=get("pattern",0,0,HairColour::steps);
        colour.gloss=get("gloss",0,0,HairColour::steps);
        colour.exposure=get("exposure",HairColour::zeroEV,0,2*HairColour::zeroEV);
        wind=get("wind",0,0,1)!=0;rain=get("rain",0,0,1)!=0;
        mouth=get("mouth",0,0,13);brow=get("brow",0,0,4);
        breath=get("breath",2,0,profileCount);
        limits=get("limits",1,0,1)!=0;
        pose=get("pose",0,0,poseCount-1);
    }
    void save(unsigned mouth,int brow,unsigned breath,bool limits){
        schedule();
        if(file.empty())return;
        using namespace OASIS::Hair02;
        auto light=candleSettings.load();
        Values next{
            {"chaos",int(chaos.load())},{"relief2x",int(relief.load())},
            {"curlCorrection",int(curlCorrection.load())},{"correctionRow",int(row)},
            {"puff",int(puff.load())},{"guides",int(guideLevel.load())},{"candles",light.mode},{"light",light.level},
            {"length",lengthMode.load()},{"density7",int(density.load())},{"clip",HairStyle::choices[hairstyle.load()].key},
            {"grid",int(resolution.load())},{"calibre",int(gauge.load())},
            {"colour",int(colour.hue.load())},{"shade",int(colour.shade.load())},
            {"variation",int(colour.variation.load())},{"pattern",int(colour.coherence.load())},
            {"gloss",int(colour.gloss.load())},{"exposure",int(colour.exposure.load())},
            {"wind",wind.load()},{"rain",rain.load()},{"mouth",int(mouth)},{"brow",brow},
            {"breath",int(breath)},{"pose",pose},{"limits",limits}
        };
        next["identity"]=recipe.look.id;next["iris"]=recipe.look.iris;
        next["lips"]=recipe.look.lips;next["skinTone"]=recipe.look.skin;next["elf"]=recipe.look.elf;
        next["faceRow"]=int(faceRow)-int(Page::Generate);
        next["personRow2"]=int(personRow);next["details"]=showDetails.load();
        for(int k=0;k<Recipe::Count;k++)next[Recipe::fields[k].key]=recipe.values[k];
        if(next==selected)return;
        selected=next;
        {
            std::lock_guard guard(lock);
            pending.swap(next);
        }
        wake.notify_one();
    }
};
}
