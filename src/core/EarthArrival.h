#pragma once
#include "EarthAtlas.h"
#include <optional>

namespace OASIS {
// Vehicle policy is independent of the descent and the VR seat controller.
enum class ArrivalVehicle { FourTrax };
struct EarthArrival {
    WorldPoint site,parking,right;
    ArrivalVehicle vehicle;
    WorldPoint secondParking{},secondRight{};
    static ArrivalVehicle VehicleFor(EarthSample /*biome*/){return ArrivalVehicle::FourTrax;}

    template<class Ground,class Clear>
    static std::optional<EarthArrival> Plan(const Planet& body,const EarthAtlas& atlas,
                                           WorldPoint target,WorldPoint facing,Ground ground,Clear clear){
        return Plan(body,atlas,target,facing,ground,clear,[](EarthArrival&){return true;});
    }
    template<class Ground,class Clear,class Partner>
    static std::optional<EarthArrival> Plan(const Planet& body,const EarthAtlas& atlas,
                                           WorldPoint target,WorldPoint facing,Ground ground,Clear clear,Partner partner){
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
                std::optional<EarthArrival> incline;
                double best=1.8; // seat reach, in metres
                for(double angle:{0.,.65,-.65,1.3,-1.3,2.,-2.,std::numbers::pi}){
                    const auto dir=ahead*std::cos(angle)+right*std::sin(angle);
                    const auto at=body.Surface(site+dir*1.30);
                    if(atlas.At(at-body.center).Water()!=aim.Water())continue;
                    const auto normal=body.Up(at);
                    const auto side=unit(dir-normal*EarthGeo::Dot(dir,normal));
                    const auto parked=body.Surface(at,ground(at));
                    if(!clear(parked,1.35))continue;
                    const double height=body.Altitude(parked);
                    const auto axis=cross(side,normal);
                    std::array<double,4> wheels{};
                    unsigned countWheels=0;
                    for(double x:{-.42,.42})for(double z:{-.619,.619}){
                        const auto wheel=body.Surface(at+side*x+axis*z);
                        if(atlas.At(wheel-body.center).Water()==aim.Water())
                            wheels[countWheels++]=ground(wheel)-height;
                    }
                    if(countWheels!=4)continue;
                    EarthArrival plan{site,parked,side,VehicleFor(sample)};
                    if(!partner(plan))continue;
                    if(std::abs(height-body.Altitude(site))<=.40&&
                       std::all_of(wheels.begin(),wheels.end(),[](double h){return std::abs(h)<=.35;}))
                        return plan;
                    // An inclined plane may support all four tires even when
                    // one is >35 cm above the centre. Reject steps and twists,
                    // then prefer the orientation with the nearest seat.
                    const auto [lr,lf,rr,rf]=wheels;
                    const double mean=(lr+lf+rr+rf)*.25;
                    if(std::abs(mean)>.08||std::abs(lr+rf-lf-rr)>.16)continue;
                    const double dx=(rr+rf-lr-lf)/1.68,dz=(lf+rf-lr-rr)/2.476;
                    if(std::hypot(dx,dz)>.8)continue;
                    const auto tiltedUp=unit(normal-side*dx-axis*dz);
                    const auto forward=unit(cross(side+normal*dx,tiltedUp));
                    const auto seat=parked+normal*mean+tiltedUp*1.38-forward*.34;
                    const auto distance=(seat-site-body.Up(site)*1.52).Length();
                    if(distance<best){best=distance;incline=plan;}
                }
                if(incline)return incline;
            }
        }
        return {};
    }
};
}
