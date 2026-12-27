#pragma once
#include "EarthTourCamera.h"
#include "EarthTourPng.h"
#include "EarthAtlas.h"
#include "LocalProfile.h"
#include "VrInputMapping.h"
#include "Graphics.h"
#include <cstdio>
#include <future>
#include <deque>
#include <chrono>

namespace OASIS::Tour {
inline const char* BedName(EarthBed bed){
    switch(bed){
        case EarthBed::Sable:return "sable";
        case EarthBed::Neige:return "neige";
        case EarthBed::Eau:return "eau";
        case EarthBed::Terre:return "terre";
        case EarthBed::BoueAmusante:return "boue_amusante";
        case EarthBed::BoueFatale:return "boue_fatale";
        case EarthBed::Herbe:return "herbe";
        case EarthBed::Mousse:return "mousse";
        case EarthBed::Strand:return "berge";
        case EarthBed::Scree:return "eboulis";
        case EarthBed::Outcrop:return "affleurement";
    }
    return "inconnu";
}

class Album {
    using Path=std::filesystem::path;
    struct Shot {
        Path profile,png,staging;
        std::string notes,pose;
    };
    Path folder_;
    std::optional<Shot> pending_;
    std::deque<std::shared_future<bool>> jobs_;
    unsigned sequence_{};
public:
    explicit Album(Path root):folder_(std::move(root)){}
    template<class Sky>
    void Prepare(Graphics& graphics,StandardVrInput& input,XRFrame& frame,const Planet& body,
                 const EarthAtlas& atlas,const Sky& sky){
        const auto* choice=input.TourPhoto();
        if(!choice||pending_||graphics.CapturePending()||!frame.worldEyesValid||
           !frame.viewCount||frame.input.pauseFrame)return;
        const auto& site=*choice->Site();
        const auto key=Key(site);
        // The VP clip-w column is the world-space optical axis. Use the
        // stereo centre for replay, and retain the exact left eye for review.
        WorldPoint head{},ray{};
        for(unsigned i=0;i<frame.viewCount;++i){
            head=head+frame.worldEyes[i];
            const auto& m=frame.vp[i];
            ray=ray+WorldPoint{m._14,m._24,m._34};
        }
        head=head*(1./frame.viewCount);
        const auto up=body.Up(head);
        const double vertical=Inner(up,ray);
        auto tangent=ray-up*vertical;
        const double length=tangent.Length();
        const auto where=EarthGeo::Geographic(up);
        if(length>0.)tangent=tangent*(1./length);
        else tangent=EarthGeo::Direction(where.lat+90.,where.lon);
        Camera camera{up,tangent,body.Altitude(head),std::atan2(-vertical,length)};
        const auto east=EarthGeo::LongitudeEast(where.lon);
        const auto north=EarthGeo::Direction(where.lat+90.,where.lon);
        const double bearing=std::atan2(Inner(tangent,east),Inner(tangent,north))/EarthGeo::Rad;
        const auto stop=choice->Current();
        const auto metrics=graphics.GetMetrics();
        const auto& f=frame.fov[0];
        const auto& eye=frame.worldEyes[0];
        const auto& m=frame.vp[0];
        SYSTEMTIME utc{};GetSystemTime(&utc);
        char stamp[96]{};
        std::snprintf(stamp,sizeof(stamp),"%04u%02u%02uT%02u%02u%02u_%03uZ_%lu_%u",
            unsigned(utc.wYear),unsigned(utc.wMonth),unsigned(utc.wDay),unsigned(utc.wHour),
            unsigned(utc.wMinute),unsigned(utc.wSecond),unsigned(utc.wMilliseconds),GetCurrentProcessId(),++sequence_);
        Shot shot;
        shot.profile=folder_/"views"/(key+".view");
        shot.png=folder_/"captures"/(key+"_"+stamp+".png");
        shot.staging=shot.png;shot.staging+=".pending";
        shot.pose=camera.Encode();
        std::ostringstream out;
        out.imbue(std::locale::classic());
        out<<std::setprecision(17)<<"site="<<site.title<<"\nregion="<<site.region
           <<"\ncategory="<<groups[stop.group].title<<"\nslot="<<stop.slot<<"\nauto_step="<<(choice->Auto()?choice->slot:0)
           <<"\nshot="<<stamp<<"\nframe="<<frame.input.frameId<<"\natlas="<<atlas.Fingerprint()
           <<"\nsite_lat_lon="<<site.lat<<","<<site.lon<<"\nspan_m="<<site.widthMetres
           <<"\ncamera_lat_lon="<<where.lat<<","<<where.lon<<"\naltitude_m="<<camera.altitude
           <<"\ncamera_above_atlas_m="<<camera.altitude-atlas.At(head-body.center).height
           <<"\nbearing_east_of_north_deg="<<bearing<<"\npitch_down_deg="<<camera.pitch/EarthGeo::Rad
           <<"\nview="<<shot.pose<<"\nleft_eye_xyz_m="<<eye.x<<","<<eye.y<<","<<eye.z
           <<"\nleft_vp_row_major=";
        for(const auto& row:m.m)for(float v:row)out<<v<<" ";
        out<<"\nfov_left_right_up_down_rad="<<f.angleLeft<<","<<f.angleRight<<","<<f.angleUp<<","<<f.angleDown
           <<"\nsize_px="<<metrics.width<<"x"<<metrics.height<<"\nmg2_px="<<sky.mg2PixelError
           <<"\nsky_hour="<<sky.skyHour<<"\nfog_density="<<sky.density<<"\nweather_time_s="<<frame.input.weatherTime
           <<"\nrain="<<frame.input.weatherRainEffective<<"\nstorm="<<frame.input.weatherStorm
           <<"\nintensity="<<frame.input.weatherPhysicalIntensity<<"\ngust="<<frame.input.earthGust;
        auto sample=[&](const char* label,WorldPoint axis){
            const auto s=atlas.At(axis);
            out<<"\n"<<label<<"_atlas_height_m="<<s.height<<"\n"<<label<<"_biome="<<int(s.biome)
               <<"\n"<<label<<"_bed="<<BedName(s.Bed())<<"\n"<<label<<"_water="<<s.Water()
               <<"\n"<<label<<"_river_axis="<<s.riverAxis<<"\n"<<label<<"_tree_weight="<<s.TreeWeight();
        };
        sample("site",EarthGeo::Direction(site.lat,site.lon)*Planet::Radius);
        sample("camera",head-body.center);
        out<<"\n";
        shot.notes=out.str();
        frame.tourSign.visible=false;
        graphics.RequestCapture(shot.staging.wstring());
        pending_=std::move(shot);
        input.RememberCamera(camera);
    }

    void Submitted(Graphics& graphics){
        if(!pending_||!graphics.CaptureDone())return;
        auto image=graphics.FinishCaptureAsync();
        if(!image.valid())return;
        // Serialize profile replacements, even for two rapid saves of one view.
        auto previous=jobs_.empty()?std::shared_future<bool>{}:jobs_.back();
        auto job=std::async(std::launch::async,[shot=std::move(*pending_),previous,image=std::move(image)]()mutable{
            if(previous.valid())previous.wait();
            const bool view=WriteLocalProfile(shot.profile,[&](auto& file){file<<shot.pose<<'\n';});
            auto info=shot.png;info.replace_extension(".txt");
            const bool text=WriteLocalProfile(info,[&](auto& file){file<<shot.notes;});
            if(!image.get()||!TagPng(shot.staging,shot.notes))return false;
            std::error_code error;
            std::filesystem::rename(shot.staging,shot.png,error);
            return view&&text&&!error;
        });
        jobs_.push_back(job.share());
        pending_.reset();
    }
    bool Idle()const{return jobs_.empty()&&!pending_;}
    std::optional<bool> Poll(bool drain=false){
        if(jobs_.empty()||(!drain&&jobs_.front().wait_for(std::chrono::seconds(0))!=std::future_status::ready))return {};
        auto task=std::move(jobs_.front());jobs_.pop_front();
        try{return task.get();}catch(...){return false;}
    }
};
}
