// g++ -std=c++20 -O2 -Isrc/core -Isrc/app tools/audit_dock.cpp -o dock && ./dock <earth>
#include "SpxBerth.h"
#include "VehicleInteraction.h"
#include <cstdio>
using namespace OASIS;
using namespace OASIS::VehicleLab;
int main(int argc,char** argv){
    if(argc!=2)return 2;
    ActiveEarthAtlas=std::make_unique<EarthAtlas>(argv[1]);
    const PlanetSurface surface{Planet{{-.156918,.582524271-Planet::Radius,160.481}},5000.};
    const auto& path=Canada::Spine();
    const auto& end=path.back();
    const auto axis=Canada::UnitVector(end.p-path[path.size()-2].p);
    const auto side=Canada::Across(axis,end.p);
    const auto shore=[&](double back,double x){
        auto p=Canada::UnitVector(end.p-axis*back+side*x);
        const auto road=Canada::At(p*Planet::Radius);
        if(!Canada::Deck(road))throw std::runtime_error("Dock approach discontinuity");
        return surface.body.center+p*(Planet::Radius+road.height+1.52);
    };
    const auto head=shore(3.,Canada::halfWidth-.20);
    SpxSearch search;
    if(search.Next(surface,shore(130.,0.)))return 3;
    auto mooring=search.Next(surface,shore(90.,0.));
    if(!mooring||!mooring->Fits(surface,head))return 4;
    const auto start=surface.body.center+mooring->radial;
    const auto read=[&](double x,double z){return SpxColumn(surface,start+side*x+mooring->course*z);};
    const auto w=read(0.,0.);
    const auto level=w.bed+w.depth;
    const auto seat=start+surface.body.Up(start)*(level-SpxBerth::immersion+SpxBerth::seatHeight)
        +mooring->course*SpxBerth::seatOffset;
    const double approach=(head-seat).Length();
    VehicleInteraction rider;
    rider.StartParked();
    rider.Update(true,true,0.f,0.f,false,0); // release both grips before boarding
    printf("Approach %.3f m, berth %.3f m off axis, deck height %.3f m\n",approach,Canada::At(mooring->radial).lateral,end.height);
    const auto event=rider.Update(true,approach<VehicleInteraction::ApproachMeters,1.f,0.f,false,1);
    if(event!=VehicleInteraction::Event::Board||!rider.Seated())return 5;
    const auto& prev=path[path.size()-3];
    const auto& flat=path[path.size()-2];
    const auto grade=std::abs(prev.height-flat.height)/(flat.station-prev.station);
    if(std::abs(end.height-level-1.05)>.001||flat.height!=end.height||grade>.06)return 6;
    SpxDynamics boat;boat.y=level-SpxBerth::immersion;
    for(int i=0;i<120*30&&boat.z<100.;++i){
        for(double x:{-.54,.54})for(double z:{-1.18,1.18}){
            const auto p=mooring->radial+mooring->course*(boat.z+z)+side*(boat.x+x);
            if(Canada::Deck(Canada::At(p)))return 7;
        }
        boat.Step(read,true,{0.,0.,1.});
    }
    printf("Quay %.3f m above water, grade %.3f%%, seat %.3f m, depth %.3f m, outward %.2f m, speed %.2f m/s\n",
        end.height-level,grade*100.,approach,w.depth,boat.z,boat.Speed());
    return boat.z<100.||boat.Speed()<=0.;
}
