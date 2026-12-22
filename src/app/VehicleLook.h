#pragma once
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <locale>

namespace OASIS::VehicleLab {
struct VehicleLook {
    static constexpr double tau=6.283185307179586;
    double yaw{},pitch{},rise{},delay{};
    bool initialized{};
    void Step(double dt,double bearing,double slope,double speed,double x,double y){
        // Store the bearing in the local geographic frame, independent of steering.
        if(!initialized){yaw=bearing;initialized=true;}
        const auto axis=[](double v){return std::abs(v)>.2?std::clamp(v,-1.,1.):0.;};
        x=axis(x);y=axis(y);
        yaw=std::remainder(yaw+1.55*dt*x,tau);
        pitch=std::clamp(pitch+1.35*dt*y,-1.2,1.35);
        rise+=(std::clamp(slope,0.,.72)-rise)*(1.-std::exp(-5.*dt));
        if(x||y||std::abs(speed)<=20./3.6){delay=0.;return;}
        const double fade=std::clamp(delay+dt-3.,0.,dt);
        delay=std::min(3.,delay+dt);
        const double blend=1.-std::exp(-fade/1.25);
        const double course=bearing+(speed<0.?tau*.5:0.);
        yaw=std::remainder(yaw+blend*std::remainder(course-yaw,tau),tau);
        pitch*=1.-blend;
    }
    float Elevation()const{return float(std::clamp(.38+pitch+rise,.05,1.52));}
};

struct SeatAdjustment {
    std::filesystem::path file;
    double forward{},height{},lateral{};
    int tiltDeg{};
    bool dirty{};
    void Load(const std::filesystem::path& path,const std::filesystem::path& legacy={}){
        file=path;
        std::ifstream in(file);
        const bool migrate=!in&&!legacy.empty()&&legacy!=path;
        if(migrate)in.open(legacy);
        in.imbue(std::locale::classic());
        double z,h,x=0.;
        int angle=0;
        if(!(in>>z>>h)||!std::isfinite(z)||!std::isfinite(h)||std::abs(z)>.30||std::abs(h)>.25)return;
        if(!(in>>x>>angle)||!std::isfinite(x)||std::abs(x)>.20||angle< -12||angle>12){x=0.;angle=0;}
        forward=z;height=h;lateral=x;tiltDeg=angle;
        dirty=migrate;
        if(dirty)Save();
    }
    bool Set(int z,int h,int x=0,int angle=0){
        z=std::clamp(z,-30,30);h=std::clamp(h,-25,25);
        x=std::clamp(x,-20,20);angle=std::clamp(angle,-12,12);
        if(std::lround(forward*100)==z&&std::lround(height*100)==h&&
           std::lround(lateral*100)==x&&tiltDeg==angle)return false;
        forward=z/100.;height=h/100.;lateral=x/100.;tiltDeg=angle;
        dirty=true;
        return true;
    }
    bool Save(){
        if(!dirty||file.empty())return true;
        std::error_code ec;
        std::filesystem::create_directories(file.parent_path(),ec);
        std::ofstream out(file);
        out.imbue(std::locale::classic());
        out<<forward<<' '<<height<<' '<<lateral<<' '<<tiltDeg<<'\n';
        out.close();
        if(!out)return false;
        dirty=false;
        return true;
    }
};
}
