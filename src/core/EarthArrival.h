#pragma once
#include "EarthAtlas.h"
#include <optional>

namespace OASIS {
// Vehicle policy is independent of the descent and the VR seat controller.
enum class ArrivalVehicle { FourTrax };
struct EarthArrival {
    WorldPoint site,parking,right;
    ArrivalVehicle vehicle;
    static ArrivalVehicle VehicleFor(EarthSample /*biome*/){return ArrivalVehicle::FourTrax;}

    template<class Ground,class Clear>
    static std::optional<EarthArrival> Plan(const Planet& body,const EarthAtlas& atlas,
                                           WorldPoint target,WorldPoint facing,Ground ground,Clear clear){
        const auto unit=[](WorldPoint v){return v*(1./v.Length());};
        const auto cross=[](WorldPoint a,WorldPoint b){
            return WorldPoint{a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};
        };
        target=body.Surface(target);
        const auto up=body.Up(target);
        const auto lateral=cross(up,facing);
        if(lateral.Length()<1.e-8)return {};
        const auto right=unit(lateral);
        const auto ahead=cross(right,up);
        const auto aim=atlas.At(up*Planet::Radius);
        // Prefer the precise chosen ray. In woods look for a clearing for
        // both the player and the whole ATV, keeping the same land/water side.
        for(int ring=0;ring<=8;++ring){
            const int count=std::max(1,ring*6);
            for(int i=0;i<count;++i){
                const double a=2.*std::numbers::pi*i/count;
                const auto p=body.Surface(target+(right*std::cos(a)+ahead*std::sin(a))*(ring*2.));
                const auto sample=atlas.At(p-body.center);
                if(sample.Water()!=aim.Water())continue;
                const auto site=body.Surface(p,ground(p));
                if(!clear(site,.55))continue;
                // Park side-on 1.30 m ahead. The seat is 34 cm aft of the
                // vehicle origin and remains within the existing 1.80 m reach.
                for(double angle:{0.,.65,-.65,1.3,-1.3,2.,-2.,std::numbers::pi}){
                    const auto dir=ahead*std::cos(angle)+right*std::sin(angle);
                    const auto at=body.Surface(site+dir*1.30);
                    if(atlas.At(at-body.center).Water()!=aim.Water())continue;
                    const auto normal=body.Up(at);
                    const auto side=unit(dir-normal*EarthGeo::Dot(dir,normal));
                    const auto parked=body.Surface(at,ground(at));
                    if(!clear(parked,1.35))continue;
                    const double slope=std::abs(body.Altitude(parked)-body.Altitude(site));
                    if(slope>.40)continue;
                    const auto axis=cross(side,normal);
                    bool supported=true;
                    for(double x:{-.42,.42})for(double z:{-.619,.619}){
                        const auto wheel=body.Surface(at+side*x+axis*z);
                        if(atlas.At(wheel-body.center).Water()!=aim.Water()||
                           std::abs(ground(wheel)-body.Altitude(parked))>.35)supported=false;
                    }
                    if(!supported)continue;
                    return EarthArrival{site,parked,side,VehicleFor(sample)};
                }
            }
        }
        return {};
    }
};
}
