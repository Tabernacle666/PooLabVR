#include "../src/core/EarthAtlas.h"
#include "../src/core/PlanetSurface.h"
#include "../src/app/EarthMatter.h"
#include "../src/app/SoilSurface.h"
#include <cassert>
#include <iostream>
using namespace OASIS;
int main(int argc,char** argv){
    ActiveEarthAtlas=std::make_unique<EarthAtlas>(argc>1?argv[1]:"assets/earth");
    const auto& atlas=*ActiveEarthAtlas;
    const auto probe=[&](double lat,double lon){auto s=atlas.At(EarthGeo::Coord{lat,lon});auto p=EarthGeo::Direction(lat,lon);auto c=EarthGeo::Geographic(p);assert(std::abs(c.lat-lat)<1e-8);assert(std::abs(std::remainder(c.lon-lon,360.))<1e-8);std::cout<<lat<<","<<lon<<" biome="<<unsigned(s.biome)<<" h="<<s.height<<"\n";return s;};
    assert(!probe(45.51,-73.65).Water());assert(probe(56,-85).Water());
    assert(probe(0,-30).Water());assert(probe(24,15).Desert());
    assert(probe(-3,-63).Tropical());assert(probe(0,23).Tropical());
    assert(probe(-85,40).Ice());assert(probe(27.9881,86.925).height>6000);
    assert(probe(46,10).height>500);assert(probe(62,-106).biome==6||probe(62,-106).biome==11);
    assert(EarthTravelBoost(false,true)==1&&EarthTravelBoost(true,false)==10&&EarthTravelBoost(true,true)==100);
    PlanetSurface surface{};
    for(auto c:{EarthGeo::Coord{45.51,-73.65},EarthGeo::Coord{27.9881,86.925},EarthGeo::Coord{-3,-63}}){
        auto p=surface.body.center+EarthGeo::Direction(c.lat,c.lon)*Planet::Radius;auto q=surface.RadialContact(p);
        assert(q);assert(std::abs(surface.body.Altitude(*q)-atlas.At(c).height)<35.);
    }
    EarthMatter soil(atlas);
    auto sand=EarthGeo::Direction(24,15)*Planet::Radius;
    auto snow=EarthGeo::Direction(-85,40)*Planet::Radius;
    assert(soil.Column(sand).history.sandFraction==1.);
    assert(soil.Column(snow).looseHistory.snowFraction==1.);
    auto a=EarthMatter::Locate(sand); auto& patch=soil.Patch(a.face);
    assert(patch.Edits().empty());
    Matter::SoilHistory history{};history.sandFraction=1.;patch.Deposit(a.cell,{.05,history});
    assert(patch.SurfaceRelief(a.cell)>.049);
    assert(patch.Edits().size()==1);
    assert(soil.Column(sand).thicknessM>.34);
    ActiveEarthAtlas.reset();
    std::cout<<"TERRE atlas / VR boost / radial relief OK\n";
}
