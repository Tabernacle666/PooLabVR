#pragma once
#include "BetaVehicleManager.h"
#include "Graphics.h"
#include <filesystem>
#include <future>
#include <sstream>

namespace OASIS {
// One readback at a time. Only the camera frame uses the XR capture-only
// path, so its view is never presented to the driver's headset.
class Inspection94 {
    std::filesystem::path folder;
    std::future<bool> writer;
    XRCaptureView view{};
    int point=-1;
    bool manual{},aerial{},armed{};
    unsigned long long ticket{};
    unsigned sequence{};
    double cpu=-1.,gpu=-1.;
    static std::string Stamp(){
        SYSTEMTIME t{};GetSystemTime(&t);
        char s[48]{};
        std::snprintf(s,sizeof s,"%04d%02d%02dT%02d%02d%02d_%03dZ",int(t.wYear),int(t.wMonth),
            int(t.wDay),int(t.wHour),int(t.wMinute),int(t.wSecond),int(t.wMilliseconds));
        return s;
    }
public:
    Inspection94(std::filesystem::path root,BetaVehicleManager* vehicles){
        if(!vehicles||!Canada::touring)return;
        auto& album=vehicles->InspectionAlbum();
        if(album.empty())album=Stamp()+"_"+std::to_string(GetCurrentProcessId());
        folder=root/"RoadTrip94"/album;
    }
    void Queue(){manual=true;}
    void Timing(double ms,double span){cpu=ms;gpu=span;}
    void Poll(BetaVehicleManager& vehicles){
        if(!writer.valid()||writer.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return;
        bool ok=false;
        try{ok=writer.get();}catch(...){}
        if(!ok)DiagnosticLine("RoadTrip94 image or CSV write failed\r\n");
        if(point>=0)if(auto* gt=vehicles.TourCar()){
            auto& d=gt->Inspection();
            if(ticket==d.arrivalId&&point==d.paused){
                d.shotPending=false;d.saved=ok;
                if(ok)vehicles.PersistInspection();
                else d.confirmQueued=false;
            }
        }
        point=-1;
    }
    const XRCaptureView* Camera(Graphics& graphics,BetaVehicleManager& vehicles,const Planet& body){
        aerial=false;
        auto* gt=vehicles.RiderGT();
        if(!gt||manual||armed||writer.valid()||graphics.CapturePending())return nullptr;
        auto& d=gt->Inspection();
        if(!d.shotDue||d.paused<0||d.settle<.85)return nullptr;
        const auto& check=Canada::network.checks.at(size_t(d.paused));
        const auto car=gt->RoadOrigin(),up=body.Up(car);
        const double length=std::max(0.,check.exit-d.station);
        const double h=std::clamp(14.+1.5*std::sqrt(length),18.,115.);
        const auto lane=GT94::RightLane(Canada::Spine(),d.station+std::min(240.,length*.7+35.));
        const auto ahead=body.center+lane.position-car;
        const auto front=Canada::UnitVector(ahead-up*EarthGeo::Dot(ahead,up));
        const auto side=Canada::Across(front,up);
        const auto back=Canada::UnitVector(front*(-1.)+side*.38);
        const auto eye=car+back*(h*.95)+up*h;
        const auto direction=back*(-1.)-up*.44;
        const auto v=[](WorldPoint p){return XMVectorSet(float(p.x),float(p.y),float(p.z),0.f);};
        view.eye=FromMatrix(XMMatrixInverse(nullptr,XMMatrixLookToLH(XMVectorZero(),v(direction),v(up))));
        view.eye.p={float(eye.x),float(eye.y),float(eye.z)};
        view.fov={-.80f,.80f,.75f,-.75f};
        aerial=true;return &view;
    }
    void Request(Graphics& graphics,BetaVehicleManager& vehicles,const Planet& body,const XRFrame& frame){
        if((!manual&&!aerial)||armed||writer.valid()||graphics.CapturePending())return;
        auto* gt=vehicles.TourCar();
        if(!gt)return;
        auto& d=gt->Inspection();
        const auto& points=Canada::network.checks;
        const auto car=gt->RoadOrigin();
        const auto eye=frame.eyes[0];
        const WorldPoint pos=frame.worldEyesValid?frame.worldEyes[0]:WorldPoint{eye.x,eye.y,eye.z};
        const auto ll=EarthGeo::Geographic(pos-body.center);
        const auto q=frame.leftCameraQ;
        const auto site=Canada::At(pos-body.center);
        point=aerial?d.paused:-1;
        const auto* check=point>=0?&points.at(size_t(point)):nullptr;
        const double km=check?d.station*.001:site.Distance()<1000.?site.station*.001:-1.;
        const double begin=check&&check->type?Canada::Spine()[check->index].station*.001:km;
        const double end=check&&check->type?check->exit*.001:km;
        const auto label=check?check->label:"Y";
        const auto at=EarthGeo::Geographic(car-body.center);
        const auto utc=Stamp();
        constexpr int speed[]={0,120,240,320};
        const int mode=speed[d.console.state[GT94::Drive]];
        char base[120]{},legend[960]{};
        std::snprintf(base,sizeof base,"%03d_%s_%s_%04u.jpg",point+1,label,utc.c_str(),++sequence);
        std::snprintf(legend,sizeof legend,
            "ROADTRIP94  1/7   %03d/137  %s   KM %.3f   OUVRAGE %.3f - %.3f   %s\n"
            "CAM GPS %.7f  %.7f   ALT %.2f m   XYZ %.2f %.2f %.2f\n"
            "GT GPS %.7f %.7f  ALT %.2f   CAM Q %.5f %.5f %.5f %.5f\n"
            "CPU PREP+RENDU %.2f ms   GPU %.2f ms   AUTO %d km/h   IMAGE %llu",
            point+1,label,km,begin,end,utc.c_str(),ll.lat,ll.lon,body.Altitude(pos),pos.x,pos.y,pos.z,
            at.lat,at.lon,body.Altitude(car),q.x,q.y,q.z,q.w,cpu,gpu,mode,static_cast<unsigned long long>(frame.input.frameId));
        std::ostringstream row;row.imbue(std::locale::classic());
        row<<std::setprecision(15)<<utc<<','<<point+1<<','<<label<<','<<km<<','<<ll.lat<<','<<ll.lon<<','
            <<body.Altitude(pos)<<','<<pos.x<<','<<pos.y<<','<<pos.z<<','<<q.x<<','<<q.y<<','<<q.z<<','<<q.w
            <<','<<car.x<<','<<car.y<<','<<car.z<<','<<at.lat<<','<<at.lon<<','<<body.Altitude(car)<<','<<begin<<','<<end<<','<<mode<<','<<cpu<<','<<gpu<<','<<frame.input.frameId;
        graphics.RequestCapture((folder/base).wstring(),legend,row.str());
        if(check){ticket=d.arrivalId;d.shotDue=false;d.shotPending=true;}
        armed=true;manual=aerial=false;
    }
    void Submitted(Graphics& graphics){
        if(!armed||!graphics.CaptureDone())return;
        writer=graphics.FinishCaptureAsync();
        if(writer.valid())armed=false;
    }
    void Finish(Graphics& graphics,BetaVehicleManager& vehicles){
        Submitted(graphics);
        if(writer.valid()){writer.wait();Poll(vehicles);}
    }
};
}
