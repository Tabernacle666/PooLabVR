#pragma once
#include "../core/PlanetSurface.h"
#include "VehicleStreetContact.h"
#include "OceanGeography.h"
#include "PlanetReception.h"

namespace OASIS::VehicleLab {
// Transport the native tyre model's two metre axes over the same surface
// used by the pedestrian. No longitude, map edge or pole special case.
struct RoadPose {
    WorldPoint radial,right;
    double yaw;
};
struct PlanetRoad {
    PlanetSurface surface;
    WorldPoint origin{},right{1,0,0},up{0,1,0},forward{0,0,1};
    VehicleStreetContact support{};
    double waterDepth{};
    static double Dot3(WorldPoint a,WorldPoint b){return a.x*b.x+a.y*b.y+a.z*b.z;}
    void Locate(WorldPoint p){
        origin=p;
        const auto next=surface.body.Up(origin);
        const auto sum=up+next;
        right=right-sum*(Dot3(right,next)/(1.+Dot3(up,next)));
        right=right*(1./right.Length());
        up=next;
        forward={right.y*up.z-right.z*up.y,right.z*up.x-right.x*up.z,right.x*up.y-right.y*up.x};
    }
    void Move(double dx,double dz){
        if(dx!=0||dz!=0)Locate(surface.body.Surface(origin+right*dx+forward*dz));
    }
    void Sample(double yaw,VehicleStreetContact::WheelFootprint wheels,const void* context,
                std::optional<float>(*ground)(const void*,XMFLOAT3),bool followRoute=false){
        waterDepth=0.;
        const auto height=[&](float x,float z){
            const auto p=origin+right*double(x)+forward*double(z);
            const auto delta=p-surface.body.center;
            if(!FirstPlanetReception&&ground&&delta.y>0.&&std::abs(delta.x)<=surface.gridHalfOffset&&std::abs(delta.z)<=surface.gridHalfOffset){
                if(auto y=ground(context,{float(p.x),float(p.y),float(p.z)}))
                    return float((double(*y)-p.y)/up.y);
            }
            if(Canada::touring){
                const auto road=Canada::At(delta);
                if(road.Layered()){
                    const bool deck=followRoute||Canada::OnRoadLevel(road,support.height);
                    const double h=deck?road.height:Canada::Terrain(road).surface;
                    if(!deck&&road.bridge){
                        const auto geo=ActiveEarthAtlas->At(delta);
                        if(geo.Water()||MarineSurvey::seabed(geo))waterDepth=std::max(waterDepth,geo.WaterLevel()-h);
                    }
                    return float(Dot3(surface.body.Surface(p,h)-p,up));
                }
            }
            float shore{};
            const auto contact=surface.RadialContact(p,OceanGeography::Coast,&shore);
            if(!contact)throw std::runtime_error("Planetary wheel outside surface triangles");
            // The sidewalk is the local raised support, not a replacement
            // for the planetary contact or the water model outside this block.
            const double lift=ReceptionGrid::UrbanWalkLift(*contact,surface.body);
            if(EarthFreeRoam()&&lift<=0.){
                const auto geo=ActiveEarthAtlas->At(delta);
                if(geo.Lake()||MarineSurvey::seabed(geo)){
                    const auto bed=surface.body.Altitude(*contact);
                    if(!Canada::At(delta).Paved())waterDepth=std::max(waterDepth,geo.WaterLevel()-bed);
                    return float(Dot3(*contact-p,up));
                }
            }
            const double depth=lift>0.?0.:OceanGeography::Depth(shore);
            waterDepth=std::max(waterDepth,depth);
            return float(Dot3(*contact+surface.body.Up(*contact)*(lift-depth)-p,up));
        };
        support=VehicleStreetContact::Sample(0,0,0,yaw,wheels,&height,
            [](const void* ptr,XMFLOAT3 p)->std::optional<float>{
                return (*static_cast<const decltype(height)*>(ptr))(p.x,p.z);
            });
    }
    WorldPoint Position()const{return origin+up*support.height;}
    XMMATRIX Basis()const{
        const auto row=[](WorldPoint p){return XMVectorSet(float(p.x),float(p.y),float(p.z),0.f);};
        return XMMATRIX(row(right),row(up),row(forward),XMVectorSet(0,0,0,1));
    }
};
}
