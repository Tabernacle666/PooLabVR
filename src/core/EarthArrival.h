#pragma once
#include "EarthAtlas.h"
#include <optional>

namespace OASIS {
// Vehicle policy is independent of the descent and the VR seat controller.
enum class ArrivalVehicle { FourTrax, Municipal };
struct EarthArrival {
    WorldPoint site,parking,right;
    ArrivalVehicle vehicle;
    static ArrivalVehicle VehicleFor(EarthSample /*biome*/){return ArrivalVehicle::FourTrax;}

    struct NoLocalWater {bool operator()(WorldPoint)const{return true;}};
    template<class Ground,class Clear,class Dry=NoLocalWater>
    static std::optional<EarthArrival> Plan(const Planet& body,const EarthAtlas& atlas,
                                           WorldPoint target,WorldPoint facing,Ground ground,Clear clear,Dry locallyDry={}){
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
        const auto dry=[&](WorldPoint p){return !atlas.At(p-body.center).Water()&&locallyDry(p);};
        const auto candidate=[&](WorldPoint p)->std::optional<EarthArrival>{
            const auto sample=atlas.At(p-body.center);
            if(sample.Water()||!locallyDry(p))return {};
            const auto site=body.Surface(p,ground(p));
            if(!clear(site,.55))return {};
            // Park side-on 1.30 m ahead. The seat is 34 cm aft of the
            // vehicle origin and remains within the existing 1.80 m reach.
            std::optional<EarthArrival> incline;
            double best=1.8; // seat reach, in metres
            for(double angle:{0.,.65,-.65,1.3,-1.3,2.,-2.,std::numbers::pi}){
                const auto dir=ahead*std::cos(angle)+right*std::sin(angle);
                const auto at=body.Surface(site+dir*1.30);
                if(!dry(at))continue;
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
                    if(dry(wheel))
                        wheels[countWheels++]=ground(wheel)-height;
                }
                if(countWheels!=4)continue;
                const EarthArrival plan{site,parked,side,VehicleFor(sample)};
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
            return incline;
        };
        // A wet target near the western launch uses the existing sandy
        // entrance. A dry aim, even on a small island, always wins.
        constexpr double searchLimit=2000.;
        if(aim.body==WaterBody::Lake&&aim.Water()&&aim.Regional()&&
           (target-body.center-KenogamiLaunch::Beach()).Length()<=searchLimit&&
           aim.height==atlas.At(KenogamiLaunch::Berth()).height){
            if(auto beach=candidate(body.center+KenogamiLaunch::Beach()))return beach;
        }
        const auto offset=[&](double a,double r){
            return body.Surface(target+(right*std::cos(a)+ahead*std::sin(a))*r);
        };
        // Retain the original clearing search for a precise dry landing.
        for(int ring=0;ring<=8;++ring){
            const int count=std::max(1,ring*6);
            for(int i=0;i<count;++i)
                if(auto plan=candidate(offset(2.*std::numbers::pi*i/count,ring*2.)))return plan;
        }
        if(!aim.Water()&&locallyDry(target))return {};
        // Bound work on open water. Refine the first reachable shore
        // along each ray, then leave room for the full wheel footprint.
        constexpr int rays=16;
        for(double lo=16.;lo<searchLimit;lo*=2.){
            const double end=std::min(searchLimit,lo*2.);
            for(int j=0;j<rays;++j){
                const double a=2.*std::numbers::pi*j/rays;
                if(!dry(offset(a,end)))continue;
                double left=lo,rightEdge=end;
                while(rightEdge-left>.5){
                    const double mid=(left+rightEdge)*.5;
                    if(dry(offset(a,mid)))rightEdge=mid;else left=mid;
                }
                for(double inset:{1.,3.,7.,15.})
                    if(auto plan=candidate(offset(a,std::min(end,rightEdge+inset))))return plan;
            }
        }
        return {};
    }
};
}
