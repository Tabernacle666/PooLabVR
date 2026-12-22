// g++ -std=c++20 -O2 -Isrc/core -Isrc/app tools/test_kenogami_trip.cpp
#include "MunicipalDynamics.h"
#include "EarthFlight.h"
#include <cassert>
#include <cstdio>
using namespace OASIS;
int main(int argc,char** argv){
    assert(argc==2);
    ActiveEarthAtlas=std::make_unique<const EarthAtlas>(argv[1]);
    assert(KenoMode==KenoPass::Beach);
    PlanetSurface surface{Planet{},5000.};
    const auto& body=surface.body;
    const auto& atlas=*ActiveEarthAtlas;
    EarthSoilAdmission earth(atlas,surface);
    const auto& w=KenogamiSurvey::Works();
    const auto beach=body.center+KenogamiLaunch::Beach();
    const auto raw=*surface.RadialContact(body.center+w.Machine());
    earth.Admit(raw);
    assert(earth.Flowing()&&!earth.SnapshotChanges().empty());
    const auto gravel=earth.Floor(raw);
    assert(gravel&&std::abs(body.Altitude(*gravel)-w.datum-1.45)<.025);
    auto launch=earth.Admit(beach);
    assert(launch&&earth.LocallyDry(beach)&&!earth.Flowing());
    earth.SnapshotChanges();
    earth.Tick(.05);
    assert(launch->patch.FieldAt(launch->patch.Key(launch->Local(beach)))==Matter::FieldMaterial::Strand);
    const auto dry=[&](WorldPoint q){return earth.LocallyDry(q)&&!atlas.At(q-body.center).Water();};
    auto toWorks=[&](WorldPoint offset){
        const auto head=body.Surface(body.center+offset,EarthFlight::ArrivalHeight);
        const auto plan=earth.RiverArrival(head);
        assert(plan&&plan->vehicle==ArrivalVehicle::Municipal);
        assert(dry(plan->site)&&dry(plan->parking));
        assert((body.Surface(plan->site)-body.Surface(body.center+w.Driver())).Length()<.001);
        assert((body.Surface(plan->parking)-body.Surface(body.center+w.Machine())).Length()<.001);
        assert(earth.Flowing()&&earth.Flowing()->river->flow.Works());
        const auto seat=plan->parking+body.Up(plan->parking)*1.76-w.Forward()*.592;
        const auto eye=plan->site+body.Up(plan->site)*1.52;
        assert((eye-seat).Length()<1.8);
        printf("Works on foot %.3f m AGL datum, seat %.3f m away, native delta %.3f m\n",
               body.Altitude(plan->site)-w.datum,(eye-seat).Length(),
               body.Altitude(*surface.RadialContact(plan->parking))-body.Altitude(plan->parking));
    };
    toWorks(w.center);
    const auto pile=body.center+w.At(-12.,-18.);
    auto peak=[&](){return body.Altitude(*earth.Floor(pile))-w.datum-1.45;};
    auto original=peak();
    assert(original>2.9);
    auto* r=earth.Admit(pile);
    const auto k=r->patch.Key(r->Local(pile));
    auto removed=r->patch.Extract(k,.10);
    assert(removed.thicknessM>.09);
    const auto after=peak();
    assert(after<original);
    const auto target=body.Surface(body.center+KenogamiLaunch::Berth(),EarthFlight::ArrivalHeight);
    assert(!earth.RiverArrival(target));
    auto plan=EarthArrival::Plan(body,atlas,target,KenogamiLaunch::Course(),
        [&](WorldPoint p){return body.Altitude(*surface.RadialContact(p));},
        [](WorldPoint,double){return true;},dry);
    assert(plan&&plan->vehicle==ArrivalVehicle::FourTrax);
    assert((body.Surface(plan->site)-beach).Length()<.001);
    earth.Admit(plan->site);
    assert(dry(plan->site)&&dry(plan->parking)&&!earth.Flowing());
    toWorks(w.Machine());
    assert(std::abs(peak()-after)<.001);
    printf("Beach, works, beach, works. Edited sand retained %.4f -> %.4f m\n",original,after);
}
