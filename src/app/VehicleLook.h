#pragma once
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>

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
    double forward{},height{};
    bool dirty{};
    void Load(const std::filesystem::path& path){
        file=path;
        double z,h;
        if(std::ifstream(file)>>z>>h && std::abs(z)<=.30 && std::abs(h)<=.25){
            forward=z;height=h;
        }
    }
    void Move(double dt,double z,double h){
        const auto move=[&](double& value,double axis,double limit){
            if(std::abs(axis)<=.25)return;
            value=std::clamp(value+.12*dt*axis,-limit,limit);
            dirty=true;
        };
        move(forward,z,.30);move(height,h,.25);
    }
    bool Save(){
        if(!dirty||file.empty())return true;
        std::error_code ec;
        std::filesystem::create_directories(file.parent_path(),ec);
        std::ofstream out(file);
        out<<forward<<' '<<height<<'\n';
        out.close();
        if(!out)return false;
        dirty=false;
        return true;
    }
};
}
