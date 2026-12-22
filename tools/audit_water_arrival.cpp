#include "EarthSoilAdmission.h"
#include "SpxWater.h"
#include <cstdio>
using namespace OASIS;
int main(int argc,char** argv){
    if(argc!=2)return 2;
    // Probe the unobstructed VR arrival planner with the local soil active.
    ActiveEarthAtlas=std::make_unique<const EarthAtlas>(argv[1]);
    const auto& atlas=*ActiveEarthAtlas;
    PlanetSurface surface{Planet{},5000.};
    EarthSoilAdmission earth(atlas,surface);
    ActivePlanetSoil=&earth;
    const auto& body=surface.body;
    const auto forward=KenogamiLaunch::Course()*(1./KenogamiLaunch::Course().Length());
    for(int d:{20,50,100,150,200,300}){
        const auto target=body.Surface(body.center+KenogamiLaunch::Berth()+forward*d,200.);
        auto sample=atlas.At(target-body.center);
        if(!sample.Water())continue;
        earth.Admit(target);
        auto arrival=earth.RiverArrival(target);
        if(arrival){puts("river override");continue;}
        auto ground=[&](WorldPoint p){
            if(auto f=earth.Floor(p))return body.Altitude(*f);
            if(auto g=surface.RadialContact(p))return body.Altitude(*g);
            return double(atlas.At(p-body.center).height);
        };
        arrival=EarthArrival::Plan(body,atlas,target,forward,ground,[](WorldPoint,double){return true;});
        if(!arrival)continue;
        auto lake=VehicleLab::SpxColumn(surface,arrival->site);
        printf("%dm since launch, water level %.3f, planned site %.3f, parking %.3f, FourTrax=%d, site immersion %.3fm\n",d,lake.bed+lake.depth,body.Altitude(arrival->site),body.Altitude(arrival->parking),int(arrival->vehicle==ArrivalVehicle::FourTrax),lake.bed+lake.depth-body.Altitude(arrival->site));
    }
}
