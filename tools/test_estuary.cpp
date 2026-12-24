#include "../src/core/PlanetSurface.h"
#include "../src/app/OceanGeography.h"
#include <cassert>
#include <iostream>
using namespace OASIS;

int main(int argc,char** argv){
    assert(argc==2);
    MarineSurvey::enabled=true;
    ActiveEarthAtlas=std::make_unique<EarthAtlas>(argv[1]);
    PlanetSurface surface{Planet{},5000.};
    auto probe=[&](double lat,double lon,bool water){
        const auto p=EarthGeo::Direction(lat,lon)*Planet::Radius;
        const auto s=ActiveEarthAtlas->At(p);
        assert(s.estuary);
        assert((s.bank>0.f)==water);
        assert((OceanGeography::EarthCoast(s,p)>0.f)==water);
        assert((MarineSurvey::seabed(s)||s.Lake())==water);
        assert(surface.RadialContact(p+surface.body.center));
    };
    probe(49.016594,-66.974,true);
    probe(48.987,-66.974,false);
    probe(49.1375773,-68.3933135,false);
    probe(50.178,-66.372,true);
    probe(46.947,-70.922,false);
    assert(!ActiveEarthAtlas->At(EarthGeo::Coord{24.,15.}).estuary);
    std::cout<<"Estuary banks, ground and water OK\n";
}
