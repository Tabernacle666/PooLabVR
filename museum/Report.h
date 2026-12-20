#pragma once
#include "../maree/Museum.h"
#include <future>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <ctime>

namespace OASIS::Maree {
class MuseumWriter {
    std::future<void> writing;
public:
    void collect(Museum& museum,const std::filesystem::path& folder){
        if(!museum.publish)return;
        if(writing.valid() && writing.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return;
        try{
            writing=std::async(std::launch::async,[folder, report=museum.report]{
                auto target=folder/"museum.csv", temp=folder/"museum.tmp";
                std::ofstream file(temp);
                file<<"OASIS_MUSEUM_03,unix,verdict,saturated,rooms,width,height,target_hz\n";
                file<<"tour,"<<std::time(nullptr)<<','<<(!report.complete?"INCOMPLETE":report.failed?"SATURATION":"FAILED_NO_SATURATION")
                    <<','<<report.failed<<",5,"<<report.width<<','<<report.height<<",72\n";
                file<<"room,level,units,amount,frames,seconds,fps,late,worst_interval_ms,cpu_prepare_record_submit_ms,gpu_ms,exit\n";
                constexpr const char* labels[]={"cups","butterflies","glass","draws","harmonics"};
                file<<std::fixed<<std::setprecision(3);
                for(int i=0;i<report.used;i++){
                    auto& s=report.rows[i];
                    file<<s.room<<','<<s.level<<','<<labels[s.room-1]<<','<<s.load<<','<<s.frames<<','<<s.elapsed<<','
                        <<s.frames/s.elapsed<<','<<s.late<<','<<s.worst<<','<<s.cpu/s.frames<<',';
                    if(s.gpuSamples)file<<s.gpu/s.gpuSamples;
                    file<<','<<s.result<<'\n';
                }
                file.close();
                std::error_code ec;
                if(file)std::filesystem::rename(temp,target,ec);
#ifdef __ANDROID__
                QUEST_LOG("Museum CSV %s: %d/5",file&&!ec?"ready":"failed",report.failed);
#endif
            });
            museum.publish=false;
        }catch(const std::system_error&){museum.publish=false;}
    }
};
}
