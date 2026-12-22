#pragma once
#include "MontrealExit.h"
#include <vector>

namespace OASIS::UrbanServices {
// Local metres from the southwest grid crossing. Extend the integer stations,
// never rephase a line at a tile boundary. A span belongs to its first pole.
constexpr double Block=ReceptionGrid::Spacing;
constexpr double Low=Block*.5-500.,High=Low+1000.;
constexpr double Pitch=Block/10.,LightPitch=Block/11.,WaterPitch=Block/3.;
constexpr double LineOffset=6.45;
constexpr double PoolX=-14.,PoolZ=20.,PoolClearance=4.65;
constexpr double LampOffset=ReceptionGrid::RoadHalf+ReceptionGrid::WalkWidth+.60,WaterOffset=-LampOffset;
constexpr double FirstPole=-6.5*Pitch,LastPole=16.5*Pitch;
constexpr double LensReach=2.947,LensHeight=8.247;
enum class Kind {Pole,Span,Lamp,Hydrant,Grate};
struct Site {
    Kind kind;
    double x,z;
    bool alongX{},transformer{};
};
inline const std::vector<Site>& Layout(){
    static const auto layout=[]{
        std::vector<Site> out;
        for(double axis:{0.,Block}){
            for(int i=-7;i<=16;++i){
                const double z=(i+.5)*Pitch;
                out.push_back({Kind::Pole,axis-LineOffset,z,false,i%4==0});
                if(i!=16)out.push_back({Kind::Span,axis-LineOffset,z+.5*Pitch});
            }
            for(bool alongX:{false,true}){
                const auto emit=[&](Kind kind,double offset,double station){
                    if(station<Low||station>=High)return;
                    out.push_back({kind,alongX?station:axis+offset,alongX?axis+offset:station,alongX});
                };
                // Half a lighting interval to each intersection, mast on
                // the positive shoulder, luminaire over the nearer lane.
                for(int i=int(std::floor(Low/LightPitch));i*LightPitch<High;++i)
                    emit(Kind::Lamp,LampOffset,(i+.5)*LightPitch);
                // PATCH-002 stays at station 64 m, across from the lamps.
                for(int i=int(std::floor((Low-64.)/WaterPitch));64.+i*WaterPitch<High;++i)
                    emit(Kind::Hydrant,WaterOffset,64.+i*WaterPitch);
                // Only the four authored curb runs have catch basins.
                for(int i=0;i<=5;++i)
                    emit(Kind::Grate,axis==0.?3.69:-3.69,11.+(Block-22.)*i/5.);
            }
        }
        if(EarthFreeRoam())std::erase_if(out,[](Site s){
            if(s.kind==Kind::Span)return s.z<Pitch*.5;
            if(s.alongX)return s.x>Block+ReceptionGrid::RoadHalf&&s.z<Block*.5;
            return s.z<0.;
        });
        return out;
    }();
    return layout;
}
// Crown envelope or new lot in the local chart. Keep the reservations local,
// including the overhang of the crossarm and the access area at hydrants.
inline bool Reserved(double left,double front,double right,double back,double radius){
    if(right+radius<Low||left-radius>High||back+radius<Low||front-radius>High)return false;
    if(std::hypot(PoolX-std::clamp(PoolX,left,right),PoolZ-std::clamp(PoolZ,front,back))
        <=PoolClearance+radius)return true;
    for(double a:{0.,Block}){
        if(left-radius<=a-LineOffset+1.4&&right+radius>=a-LineOffset-1.4&&
           front-radius<=LastPole+.5&&back+radius>=FirstPole-.5)return true;
        for(bool alongX:{false,true}){
            const auto lo=alongX?left:front,hi=alongX?right:back;
            const auto crossLo=alongX?front:left,crossHi=alongX?back:right;
            const auto intersects=[&](double offset,double start,double step,double clearance){
                const double margin=radius+clearance;
                if(crossLo>a+offset+margin||crossHi<a+offset-margin)return false;
                const auto station=start+step*std::ceil((std::max(lo-margin,Low)-start)/step);
                return station<High&&station<=hi+margin;
            };
            if(intersects(LampOffset,.5*LightPitch,LightPitch,.6)||
               intersects(WaterOffset,64.,WaterPitch,1.5))return true;
        }
    }
    return false;
}
}
