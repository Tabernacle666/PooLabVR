#include "ForestTelemetry.h"
#include "VulkanRenderer.h"
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <locale>
#include <system_error>
#include <stdexcept>
#include <iterator>

namespace OASIS {
void ForestTelemetry::Configure(uint32_t population,uint32_t assetClusters,uint32_t groups,uint64_t residentBytes){
    population_=population;assetClusters_=assetClusters;groups_=groups;residentBytes_=residentBytes;
    records_.reserve(3600);
}
void ForestTelemetry::CloseWindow(double now){
    current_.elapsed=now-start_;current_.duration=now-windowStart_;
    if(current_.frames&&current_.duration>0){
        records_.push_back(current_);display_=current_;
    }
    const auto presence=current_.presence;
    current_={};current_.presence=presence;windowStart_=now;
}
bool ForestTelemetry::Observe(const XRFrame& f,const RenderMeasurement& m,const ScenePresence& presence){
    const double now=QpcNowSeconds();
    if(!start_){start_=windowStart_=last_=now;current_.presence=presence;return false;}
    const bool changed=current_.presence!=presence;
    if(changed){
        // Keep measurements from different presence configurations apart.
        CloseWindow(last_);
        current_.presence=presence;
        display_={};
    }
    last_=now;
    ++current_.frames;current_.requested+=f.render?1u:0u;
    if(f.displayPeriod>0)current_.xrHz=float(1e9/double(f.displayPeriod));
    if(f.tracked){
        current_.position={(f.eyePixels[0].x+f.eyePixels[1].x)*.5f,(f.eyePixels[0].y+f.eyePixels[1].y)*.5f,(f.eyePixels[0].z+f.eyePixels[1].z)*.5f};
    }
    if(f.submitted){
        ++current_.submitted;current_.cpuSum+=m.recordMs;current_.cpuPeak=std::max(current_.cpuPeak,m.recordMs);
        current_.oasisTriangles=m.oasisTriangles;current_.groundTriangles=m.groundTriangles;
        current_.clusters=m.selected;current_.clusterPeak=std::max(current_.clusterPeak,m.selected);
        current_.residentGroups=m.residentGroups;current_.loadedGroups+=m.loadedGroups;current_.unloadedGroups+=m.unloadedGroups;
        current_.residentPayloadBytes=m.residentPayloadBytes;current_.uploadedGroupBytes+=m.uploadedGroupBytes;
        current_.residentClas=m.residentClas;current_.builtClas+=m.builtClas;current_.clasAllocationBytes=m.clasAllocationBytes;current_.clasUsedBytes=m.clasUsedBytes;current_.clasVirtualBytes=m.clasVirtualBytes;current_.deviceAllocationBytes=m.deviceAllocationBytes;
        current_.residentBlas=m.residentBlas;current_.builtBlas+=m.builtBlas;current_.blasAllocationBytes=m.blasAllocationBytes;
        current_.residentMerged=m.residentMerged;current_.builtMerged+=m.builtMerged;
        current_.tlasAllocationBytes=m.tlasAllocationBytes;current_.tlasInstances=m.tlasInstances;current_.tlasBuilds+=m.tlasBuilds;current_.ptlasUpdates+=m.ptlasUpdates;current_.partitions=m.partitions;current_.activePartitions=m.activePartitions;current_.activeInstances=m.activeInstances;current_.hitGroups=m.hitGroups;current_.hitEligibleGroups=m.hitEligibleGroups;
        if(m.gpuMs>=0&&m.selectMs>=0){
            ++current_.timed;current_.gpuSum+=m.gpuMs;current_.selectSum+=m.selectMs;
            current_.gpuPeak=std::max(current_.gpuPeak,m.gpuMs);current_.selectPeak=std::max(current_.selectPeak,m.selectMs);
            if(m.curveChanged)current_.switchGpu=m.gpuMs;
            else{
                current_.lastGpu=m.gpuMs;
                current_.lastSelect=m.selectMs;
                current_.timedPosition=current_.position;
                current_.timedForward=f.viewForward;
            }
        }
    }
    if(now-windowStart_>=1.){CloseWindow(now);return true;}return changed;
}
ForestTelemetry::Text ForestTelemetry::Lines()const{
    Text out{};
    auto line=[&](size_t row,const char* fmt,auto... args){
        if constexpr(sizeof...(args)==0)std::snprintf(out[row].data(),out[row].size(),"%s",fmt);
        else std::snprintf(out[row].data(),out[row].size(),fmt,args...);
    };
    const auto& s=display_;
    line(0,"BLAS %u MERGE %u",s.residentBlas,s.residentMerged);
    if(s.duration>0){
        line(1,"FPS %.1F / XR %.0F",s.submitted/s.duration,double(s.xrHz));
        if(s.timed){
            line(2,"GPU %.2F MS",s.gpuSum/s.timed);
            line(3,"SEL %.2F MS",s.selectSum/s.timed);
        }else{line(2,"GPU - MS");line(3,"SEL - MS");}
        if(s.submitted)line(4,"CPU REC %.2F MS",s.cpuSum/s.submitted);else line(4,"CPU REC - MS");
        line(5,"PART %u/%u",s.activePartitions,s.partitions);
        line(7,"ALT %.1F M",double(s.position.y));
    }else{
        line(1,"FPS - / XR -");line(2,"GPU - MS");line(3,"SEL - MS");line(4,"CPU REC - MS");line(5,"TLAS -");line(7,"ALT - M");
    }
    line(6,"RES %u/%u",s.residentGroups,groups_);
    return out;
}
ForestTelemetry::Text ForestTelemetry::CurvatureLines()const{
    Text out{};
    const auto& s=display_;
    if(s.lastGpu>=0.f){
        std::snprintf(out[3].data(),out[3].size(),"GPU %.2F MS (IMAGE)",double(s.lastGpu));
        std::snprintf(out[4].data(),out[4].size(),"SEL %.2F MS",double(s.lastSelect));
        std::snprintf(out[5].data(),out[5].size(),"SOL %u TRI/OEIL",s.groundTriangles);
    }else std::snprintf(out[3].data(),out[3].size(),"GPU - MS (IMAGE)");
    return out;
}
void ForestTelemetry::Save(){
    if(saved_)return;saved_=true;
    if(current_.frames&&last_>windowStart_)CloseWindow(last_);
    if(records_.empty())return;
    try{
        wchar_t dir[32768]{};
        const DWORD n=GetEnvironmentVariableW(L"OASIS_LOG_DIR",dir,DWORD(std::size(dir)));
        auto folder=n&&n<std::size(dir)?std::filesystem::path(dir):RuntimeFile(L"logs");
        std::filesystem::create_directories(folder);
        SYSTEMTIME t{};GetLocalTime(&t);
        wchar_t name[96]{};
        swprintf_s(name,L"forest_%04u%02u%02u_%02u%02u%02u_%03u.csv",unsigned(t.wYear),unsigned(t.wMonth),unsigned(t.wDay),unsigned(t.wHour),unsigned(t.wMinute),unsigned(t.wSecond),unsigned(t.wMilliseconds));
        std::ofstream file(folder/name,std::ios::binary|std::ios::trunc);
        if(!file)throw std::runtime_error("telemetry log open");
        file.imbue(std::locale::classic());file<<std::fixed<<std::setprecision(3);
        file<<"elapsed_s,window_s,xr_frames,requested_frames,submitted_frames,missed_requested_frames,submitted_fps,xr_hz,cpu_record_mean_ms,cpu_record_peak_ms,gpu_timed_frames,gpu_mean_ms,gpu_peak_ms,selection_mean_ms,selection_peak_ms,cluster_refs_last,cluster_refs_peak,x_m,y_m,z_m,population,asset_clusters,asset_groups,forest_device_allocation_bytes,resident_groups,loaded_groups,unloaded_groups,resident_payload_bytes,uploaded_group_bytes,resident_clas,built_clas,clas_allocation_bytes,clas_used_bytes,clas_virtual_bytes,resident_blas,built_blas,blas_allocation_bytes,tlas_instances,tlas_builds,tlas_allocation_bytes,ptlas_partitions,ptlas_updated_instances,resident_merged_blas,built_merged_blas,active_partitions_last,active_instances_last,hit_groups_last,hit_eligible_groups_last,forest_enabled,oasis_enabled,oasis_triangles_per_eye,curvature_enabled,ground_triangles_per_eye,gpu_last_ms,selection_last_ms,curve_switch_gpu_ms,gpu_view_x_m,gpu_view_y_m,gpu_view_z_m,gpu_view_forward_x,gpu_view_forward_y,gpu_view_forward_z,fog_enabled,forest_shadows_enabled,bike_enabled,bigred_enabled,shuttle_enabled\n";
        for(const auto& s:records_){
            file<<s.elapsed<<','<<s.duration<<','<<s.frames<<','<<s.requested<<','<<s.submitted<<','<<(s.requested-s.submitted)<<','<<s.submitted/s.duration<<','<<s.xrHz<<','
                <<(s.submitted?s.cpuSum/s.submitted:-1.)<<','<<(s.submitted?s.cpuPeak:-1.f)<<','<<s.timed<<','
                <<(s.timed?s.gpuSum/s.timed:-1.)<<','<<(s.timed?s.gpuPeak:-1.f)<<','<<(s.timed?s.selectSum/s.timed:-1.)<<','<<(s.timed?s.selectPeak:-1.f)<<','
                <<s.clusters<<','<<s.clusterPeak<<','<<s.position.x<<','<<s.position.y<<','<<s.position.z<<','<<population_<<','<<assetClusters_<<','<<groups_<<','<<s.deviceAllocationBytes<<','<<s.residentGroups<<','<<s.loadedGroups<<','<<s.unloadedGroups<<','<<s.residentPayloadBytes<<','<<s.uploadedGroupBytes<<','<<s.residentClas<<','<<s.builtClas<<','<<s.clasAllocationBytes<<','<<s.clasUsedBytes<<','<<s.clasVirtualBytes<<','<<s.residentBlas<<','<<s.builtBlas<<','<<s.blasAllocationBytes<<','<<s.tlasInstances<<','<<s.tlasBuilds<<','<<s.tlasAllocationBytes<<','<<s.partitions<<','<<s.ptlasUpdates<<','<<s.residentMerged<<','<<s.builtMerged<<','<<s.activePartitions<<','<<s.activeInstances<<','<<s.hitGroups<<','<<s.hitEligibleGroups<<','
                <<s.presence.Has(SceneSet::Forest)<<','<<s.presence.Has(SceneSet::Oasis)<<','<<s.oasisTriangles<<','<<s.presence.Has(SceneSet::Curvature)<<','<<s.groundTriangles<<','<<s.lastGpu<<','<<s.lastSelect<<','<<s.switchGpu<<','
                <<s.timedPosition.x<<','<<s.timedPosition.y<<','<<s.timedPosition.z<<','
                <<s.timedForward.x<<','<<s.timedForward.y<<','<<s.timedForward.z<<','
                <<s.presence.Has(SceneSet::Fog)<<','<<s.presence.Has(SceneSet::Shadows)<<','
                <<s.presence.Has(SceneSet::Bike)<<','<<s.presence.Has(SceneSet::BigRed)<<','<<s.presence.Has(SceneSet::Shuttle)<<'\n';
        }
        file.close();if(!file)throw std::runtime_error("telemetry log write");
    }catch(const std::exception&){OutputDebugStringA("OASIS: forest telemetry could not be saved\n");}
}
}
