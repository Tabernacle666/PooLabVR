#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <limits>

namespace OASIS::GT94 {
enum Tile { Weather, Drive, Clock, Rescue, Lights, Wheels, Windows, MapTile };
enum class Opening { None, Side, TTop, All };
struct Cruise {
    double mechanicalKmh;
    double travelFactor;
    double EffectiveKmh()const{return mechanicalKmh*travelFactor;}
};
struct Console {
    // Panels on the CRT: weather, drive, clock, windows / rescue, lights, wheels, map.
    // Respect the original indices of the first six commands.
    std::array<int,7> state{};
    Tile selected=Weather;
    bool neutral=true,held=false;
    bool mapOpen{},details{};
    int mapX{},mapY{};
    // Bottom right CRT tile. Every command is sequential, including repeat.
    enum Option { SeatDepth, EyeHeight, EyeSide, ColumnTilt, Navigation, Structures, Fog, Transmission, RoadSurface, Return, OptionCount };
    bool optionsOpen{},fog{},manual{},wheelPresent{},jump{},switchMode{};
    int structure=-1,step{},surfaceStep{};
    bool stopped{};
    int option=SeatDepth,forwardCm{},heightCm{},lateralCm{},tiltDeg{},repeatDirection{};
    double repeatTime{};
    bool PanelOpen()const{return mapOpen||optionsOpen;}
    void Options(double x,double y,bool edge,bool back,double dt){
        if(edge&&!back){
            if(option==RoadSurface){surfaceStep=1;return;}
            if(option==Fog){fog=!fog;return;}
            if(option==Transmission){switchMode=wheelPresent;return;}
            if(option==Structures){jump=stopped;return;}
        }
        if(back||edge){
            mapOpen=!back&&option==Navigation;
            optionsOpen=false;neutral=false;repeatDirection=0;
            return;
        }
        const double magnitude=std::max(std::abs(x),std::abs(y));
        if(magnitude<.32){neutral=true;repeatDirection=0;return;}
        const bool horizontal=std::abs(x)>std::abs(y);
        const int direction=x>0?1:-1;
        if(neutral&&magnitude>.55){
            neutral=false;
            if(!horizontal){
                option=(option+(y>0?-1:1)+OptionCount)%OptionCount;
                return;
            }
            if(option==RoadSurface){surfaceStep=direction;repeatDirection=0;return;}
            if(option==Structures){step=direction;repeatDirection=0;return;}
            repeatDirection=direction;
            repeatTime=.47;
        }else{
            if(!horizontal||direction!=repeatDirection||magnitude<.45){repeatDirection=0;return;}
            repeatTime-=dt;
            if(repeatTime>0.)return;
            repeatTime=.105;
        }
        if(option==SeatDepth)forwardCm=std::clamp(forwardCm+direction,-55,55);
        if(option==EyeHeight)heightCm=std::clamp(heightCm+direction,-45,45);
        if(option==EyeSide)lateralCm=std::clamp(lateralCm+direction,-40,40);
        if(option==ColumnTilt)tiltDeg=std::clamp(tiltDeg+direction,-35,35);
    }
    Opening Glass()const{return static_cast<Opening>(state[Windows]);}
    bool SidesOpen()const{return Glass()==Opening::Side||Glass()==Opening::All;}
    bool RoofOpen()const{return Glass()==Opening::TTop||Glass()==Opening::All;}
    // x,y: left stick. aDown: physical A, sampled once per input frame.
    // Only a rising A edge activates a tile. A true return is a rescue request.
    bool Input(double x,double y,bool aDown,bool back=false,double dt=0.) {
        mapX=mapY=0;
        const bool edge=aDown&&!held;
        held=aDown;
        if(optionsOpen){Options(x,y,edge,back,dt);return false;}
        if(mapOpen&&back){mapOpen=details=false;neutral=false;return false;}
        const double magnitude=std::max(std::abs(x),std::abs(y));
        if(magnitude<.32)neutral=true;
        if(neutral && magnitude>.68){
            neutral=false;
            if(mapOpen){
                if(std::abs(x)>std::abs(y))mapX=x>0?1:-1;
                else mapY=y>0?1:-1;
                details=false;
                return false;
            }
            constexpr Tile next[]={Drive,Clock,Windows,Lights,Wheels,MapTile,Weather,Rescue};
            constexpr Tile prev[]={Windows,Weather,Drive,MapTile,Rescue,Lights,Clock,Wheels};
            constexpr Tile vertical[]={Rescue,Lights,Wheels,Weather,Drive,Clock,MapTile,Windows};
            if(std::abs(x)>std::abs(y))selected=(x>0?next:prev)[selected];
            else selected=vertical[selected];
        }
        if(!edge)return false;
        if(selected==MapTile){
            if(mapOpen)details=!details;
            else{optionsOpen=true;option=SeatDepth;neutral=false;repeatDirection=0;}
            return false;
        }
        if(selected==Rescue){state[Drive]=0;return true;}
        constexpr int count[]={4,4,5,1,4,2,4};
        state[selected]=(state[selected]+1)%count[selected];
        return false;
    }
    Cruise Command(double metresLeft,bool brake,bool steeringOverride){
        if(brake||steeringOverride||metresLeft<=0.)state[Drive]=0;
        constexpr double factors[]={1.,1.,4.,8.};
        if(!state[Drive])return {0.,1.};
        // Scale route advancement only. Shed the multiplier before terminal braking.
        const double limit=3.6*std::sqrt(10.*metresLeft);
        return {std::min(100.,limit),std::clamp(limit/100.,1.,factors[state[Drive]])};
    }
    double TargetKmh(double metresLeft,bool brake,bool steeringOverride){
        return Command(metresLeft,brake,steeringOverride).EffectiveKmh();
    }
};
struct Trip {
    double progress{},seconds{};
    void Sample(double signedStationDelta,double simDt){
        if(simDt<=0.)return;
        const double keep=std::exp(-simDt/120.);
        progress=progress*keep+signedStationDelta;
        seconds=seconds*keep+simDt;
    }
    double Hours(double metresLeft)const{
        if(metresLeft<=0.)return 0.;
        return progress>0.?metresLeft*seconds/progress/3600.:std::numeric_limits<double>::infinity();
    }
};
// Accept Canada::Spine() or a test profile. Input is a planet-centred
// point. Scan only on rescue, including outside the Canada::At corridor.
template<class Path,class Point>
double NearestStation(const Path& path,Point position){
    double best=std::numeric_limits<double>::infinity(),result=0.;
    for(size_t i=1;i<path.size();++i){
        const auto& a=path[i-1];const auto& b=path[i];
        const auto d=b.p-a.p,r=position-a.p;
        const double norm=d.x*d.x+d.y*d.y+d.z*d.z;
        if(norm<=0.)continue;
        const double u=std::clamp((r.x*d.x+r.y*d.y+r.z*d.z)/norm,0.,1.);
        const auto v=r-d*u;
        const double dist=v.x*v.x+v.y*v.y+v.z*v.z;
        if(dist<best){best=dist;result=std::lerp(a.station,b.station,u);}
    }
    return result;
}
template<class Point>struct Pose{Point position,forward;};
// Path must contain at least two distinct knots ordered toward Vancouver.
// EarthGeo axes are east, up, north. Right is up cross forward.
template<class Path>
auto RightLane(const Path& path,double station,double offset=2.75){
    auto it=std::upper_bound(path.begin()+1,path.end()-1,station,
        [](double s,const auto& k){return s<k.station;});
    const auto& a=it[-1];const auto& b=*it;
    const double u=std::clamp((station-a.station)/(b.station-a.station),0.,1.);
    auto p=a.p+(b.p-a.p)*u;
    // Continuous heading and lane offset across the survey vertices.
    const auto tangent=[&](auto k){
        const auto before=k==path.begin()?k:k-1;
        const auto after=k+1==path.end()?k:k+1;
        auto dir=after->p-before->p;
        return dir*(1./std::max(.0001,double(dir.Length())));
    };
    auto d=tangent(it-1)*(1.-u)+tangent(it)*u;
    if(d.Length()<.01)d=b.p-a.p;
    d=d*(1./d.Length());
    auto side=d;
    side.x=d.y*p.z-d.z*p.y;side.y=d.z*p.x-d.x*p.z;side.z=d.x*p.y-d.y*p.x;
    p=p-side*(offset/side.Length());
    return Pose<decltype(p)>{p*((a.p.Length()+std::lerp(a.height,b.height,u))/p.Length()),d*(1./d.Length())};
}
}
