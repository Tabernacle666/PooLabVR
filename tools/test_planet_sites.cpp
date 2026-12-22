// g++ -std=c++20 -O2 -Isrc/app -Isrc/core tools/test_planet_sites.cpp
#include "SpxBerth.h"
#include "PlanetOcclusion.h"
#include "FaunaFlight.h"
#include <cassert>
#include <cstdio>
using namespace OASIS;
int main(int argc,char** argv){
    assert(argc==2);
    ActiveEarthAtlas=std::make_unique<const EarthAtlas>(argv[1]);
    const PlanetSurface surface{Planet{},5000.};
    const auto& body=surface.body;
    const auto& atlas=*ActiveEarthAtlas;
    const MarineSurvey::Chart bay({-17.3499010746,178.07471});
    const auto coast=bay.Radial(0.,-24.);
    Lamar::population=218000;
    for(auto at:{KenogamiLaunch::Beach(),SweniFrame().at(Sweni::lookout),FaunaFlight::Hill(),coast,MacMac::Player()}){
        const auto g=surface.RadialContact(body.center+at);
        assert(g&&!atlas.At(*g-body.center).Water());
        assert(!PlanetOccludes(at,at));
        assert(PlanetOccludes(at,at*(-1.)));
    }
    assert(PlanetOccludes(KenogamiLaunch::Beach(),MacMac::Park()));
    assert(!PlanetOccludes(MacMac::Player(),MacMac::Park()));
    assert(!PlanetOccludes(SweniFrame().at(Sweni::lookout),MacMac::Park()));
    assert(!PlanetOccludes(coast*2.,coast));
    auto eye=[&](WorldPoint r){return *surface.RadialContact(body.center+r)+body.Up(body.center+r)*1.72;};
    const auto p=eye(coast);
    VehicleLab::SpxSearch probe;
    std::optional<VehicleLab::SpxBerth> berth;
    for(int i=0;i<24&&!berth;++i)berth=probe.Next(surface,p);
    assert(berth&&berth->Fits(surface,p));
    printf("Fiji: dry entry, SPX %.2f m away, water %.2f m\n",(berth->radial-coast).Length(),
        VehicleLab::SpxColumn(surface,body.center+berth->radial).depth);
    assert((eye(MacMac::Player())-eye(MacMac::Park())).Length()<1.8);
    for(double z:{10.,150.,320.})assert(atlas.At(bay.Radial(0.,z)).Marine());
}
