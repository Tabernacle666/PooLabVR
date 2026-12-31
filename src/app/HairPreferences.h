#pragma once
#include "../core/HairScene.h"
#include "../core/HairColour.h"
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
            {
                std::unique_lock guard(lock);
                wake.wait(guard,[this]{return closing||!pending.empty();});
                if(pending.empty())return;
                copy.swap(pending);
            }
            if(!publish(copy))OutputDebugStringW(L"Hair02 preferences could not be saved.\n");
        }
    }
    int get(const char* key,int fallback,int lo,int hi)const{
        auto it=selected.find(key);
        if(it==selected.end()||it->second<lo||it->second>hi)return fallback;
        return it->second;
    }
public:
    int pose=0;
    HairPreferences():file(location()){
        if(file.empty())return;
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
        density=get("density",2,0,4);
        const auto saved=selected.find("clip");
        hairstyle=saved==selected.end()?HairStyle::Classic:HairStyle::fromKey(saved->second);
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
        if(file.empty())return;
        using namespace OASIS::Hair02;
        Values next{
            {"length",lengthMode.load()},{"density",int(density.load())},{"clip",HairStyle::choices[hairstyle.load()].key},
            {"grid",int(resolution.load())},{"calibre",int(gauge.load())},
            {"colour",int(colour.hue.load())},{"shade",int(colour.shade.load())},
            {"variation",int(colour.variation.load())},{"pattern",int(colour.coherence.load())},
            {"gloss",int(colour.gloss.load())},{"exposure",int(colour.exposure.load())},
            {"wind",wind.load()},{"rain",rain.load()},{"mouth",int(mouth)},{"brow",brow},
            {"breath",int(breath)},{"pose",pose},{"limits",limits}
        };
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
