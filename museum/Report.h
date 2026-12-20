#pragma once
#include "../maree/Museum.h"
#include <future>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <ctime>
#include <cstring>

namespace OASIS::Maree {
class MuseumWriter {
    std::future<void> writing;
    // Private, version-specific restart file. Only finished rooms go in the snapshot.
    struct Checkpoint {
        uint32_t marker=0x4d555306;
        int room{};
        TourReport data{};
    };
    static_assert(std::is_trivially_copyable_v<Checkpoint>);
public:
    static void restore(Museum& m,const std::filesystem::path& folder){
        std::ifstream file(folder/"museum.resume",std::ios::binary);
        Checkpoint c;
        if(!file.read(reinterpret_cast<char*>(&c),sizeof c) || c.marker!=0x4d555306 ||
           c.room<0 || c.room>=rooms || c.data.used<0 || c.data.used>c.room*levels ||
           c.data.failed<0 || c.data.failed>c.room)return;
        for(int j=0;j<c.data.used;j++){
            auto& s=c.data.rows[j];
            if(s.room<1 || s.room>c.room || s.level<0 || s.level>=levels ||
               !std::memchr(s.result,0,sizeof s.result))return;
        }
        m.report=c.data;
        m.report.complete=false;
        auto& s=m.report.rows[m.report.used++];
        s={};s.room=c.room+1;
        std::strcpy(s.result,"restart");
        m.resumeRoom=c.room+1;
    }
    void collect(Museum& museum,const std::filesystem::path& folder){
        if(!museum.publish)return;
        bool partial=museum.fixed() && museum.exhibit();
        if(writing.valid() && partial &&
           writing.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return;
        try{
            writing=std::async(std::launch::async,[folder,report=museum.report,room=museum.visitIndex,partial,previous=std::move(writing)]{
                if(previous.valid())previous.wait();
                auto target=folder/"museum.csv", temp=folder/"museum.tmp",resume=folder/"museum.resume";
                std::error_code ec;
                if(partial){
                    Checkpoint c;
                    c.room=room;c.data=report;
                    std::ofstream state(folder/"museum.state",std::ios::binary);
                    state.write(reinterpret_cast<const char*>(&c),sizeof c);
                    state.close();
                    if(state)std::filesystem::rename(folder/"museum.state",resume,ec);
                }
                std::ofstream file(temp);
                file<<"OASIS_MUSEUM_06,unix,verdict,saturated,rooms,width,height,target_hz\n";
                file<<"tour,"<<std::time(nullptr)<<','<<(!report.complete?"INCOMPLETE":report.failed?"SATURATION":"FAILED_NO_SATURATION")
                    <<','<<report.failed<<','<<rooms<<','<<report.width<<','<<report.height<<",72\n";
                file<<"room,level,units,amount,frames,seconds,fps,late,worst_interval_ms,cpu_prepare_record_submit_ms,gpu_ms,triangles_per_view,active,base_triangles,pixels_per_view,material_passes,layers,fragments_per_view,exit\n";
                file<<std::fixed<<std::setprecision(3);
                for(int i=0;i<report.used;i++){
                    auto& s=report.rows[i];
                    auto n=std::max(1,s.frames);
                    file<<s.room<<','<<s.level<<','<<units[tourOrder[s.room-1]]<<','<<s.load<<','<<s.frames<<','<<s.elapsed<<','
                        <<(s.elapsed>0?s.frames/s.elapsed:0)<<','<<s.late<<','<<s.worst<<','<<s.cpu/n<<',';
                    if(s.gpuSamples)file<<s.gpu/s.gpuSamples;
                    file<<','<<s.triangles/n<<','<<s.workers/n<<',';
                    if(s.surface.grid){
                        file<<s.surface.baseTriangles()<<','<<s.pixels/n<<','<<s.surface.materialPasses
                            <<','<<s.surface.layers<<','<<s.pixels/n*s.surface.layers<<',';
                    }else file<<",,,,,";
                    file<<s.result<<'\n';
                }
                file.close();
                if(file)std::filesystem::rename(temp,target,ec);
                if(!partial && file && !ec)std::filesystem::remove(resume,ec);
#ifdef __ANDROID__
                QUEST_LOG("Museum CSV %s: %d/%d",file&&!ec?"ready":"failed",report.failed,rooms);
#endif
            });
            museum.publish=false;
        }catch(const std::system_error&){museum.publish=false;}
    }
};
}
