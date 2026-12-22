#include "EarthSoilAdmission.h"
#include "SpxWater.h"
#include "EarthFlight.h"
#include <cstdio>
#include <cassert>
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
    const auto beach=KenogamiLaunch::Beach();
    assert(atlas.At(beach).Bed()==EarthBed::Strand&&!atlas.At(beach).Water());
    assert(!atlas.At(KenogamiLaunch::Quad()).Water()&&atlas.At(KenogamiLaunch::Berth()).Water());
    auto dry=[&](WorldPoint p){return earth.LocallyDry(p);};
    for(int d:{20,50,100,150,200,300}){
        const auto target=body.Surface(body.center+KenogamiLaunch::Berth()+forward*d,200.);
        auto sample=atlas.At(target-body.center);
        assert(sample.Water());
        earth.Admit(target);
        auto arrival=earth.RiverArrival(target);
        assert(!arrival);
        auto ground=[&](WorldPoint p){
            if(auto f=earth.Floor(p))return body.Altitude(*f);
            if(auto g=surface.RadialContact(p))return body.Altitude(*g);
            return double(atlas.At(p-body.center).height);
        };
        arrival=EarthArrival::Plan(body,atlas,target,forward,ground,[](WorldPoint,double){return true;},dry);
        assert(arrival&&arrival->vehicle==ArrivalVehicle::FourTrax);
        assert((body.Surface(arrival->site)-body.center-beach).Length()<.001);
        earth.Admit(arrival->site);
        auto check=[&](WorldPoint q){assert(!atlas.At(q-body.center).Water()&&dry(q));};
        check(arrival->site);check(arrival->parking);
        auto axis=KenogamiSurvey::BankRight(arrival->right,body.Up(arrival->parking));
        for(double x:{-.42,.42})for(double z:{-.619,.619})
            check(arrival->parking+arrival->right*x+axis*z);
        EarthFlight flight(1.52);
        flight.BeginLanding(body,target,arrival->site);
        WorldPoint eye{};
        for(int i=0;i<216;i++)eye=flight.Descend(body,1./72.);
        assert(!flight.Active()&&std::abs(body.Altitude(eye)-ground(eye)-1.52)<.001);
        printf("%d m -> beach, feet %.3f m, dry parking %.3f m\n",d,
               body.Altitude(arrival->site),body.Altitude(arrival->parking));
    }
    // A local spill can flood land labelled dry in the atlas.
    const auto site=body.center+beach;
    auto r=earth.Acquire(site);
    const auto cell=r->patch.Key(r->Local(site));
    r->patch.ExchangeWater(cell,.001);
    assert(!dry(site));
    const auto avoid=EarthArrival::Plan(body,atlas,site,forward,[&](WorldPoint p){
        return body.Altitude(surface.RadialContact(p).value());
    },[](WorldPoint,double){return true;},dry);
    assert(avoid&&dry(avoid->site)&&dry(avoid->parking));
    puts("local spill avoided");
}
