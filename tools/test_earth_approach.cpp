#include "../src/app/EarthSoilAdmission.h"
#include <cassert>
#include <iostream>
using namespace OASIS;
int main(int argc,char** argv){
    assert(argc>=2);
    ActiveEarthAtlas=std::make_unique<EarthAtlas>(argv[1]);
    const auto& atlas=*ActiveEarthAtlas;
    PlanetSurface planet{};
    const auto ground=[&](double lat,double lon){
        return planet.RadialContact(planet.body.center+EarthGeo::Direction(lat,lon)*Planet::Radius).value();
    };
    const auto cycle=[](EarthSoilAdmission& soil,WorldPoint eye,EarthApproach view,WorldPoint motion={}){
        for(size_t i=0;i<EarthApproach::Count;++i){
            soil.Update(eye,view,motion);
            soil.Tick(1./72.);
            assert(soil.SnapshotChanges().empty());
            assert(soil.ResidentRegions()<=1+EarthApproach::Count);
        }
    };
    for(auto c:{EarthGeo::Coord{24.,15.},EarthGeo::Coord{-85.,40.},EarthGeo::Coord{-3.,-63.}}){
        EarthSoilAdmission soil(atlas,planet);
        const auto g=ground(c.lat,c.lon),up=planet.body.Up(g),east=EarthGeo::LongitudeEast(c.lon);
        const auto north=EarthGeo::Direction(c.lat+90.,c.lon);
        const EarthApproach level{east,north,up,-1,1,-1,1};
        const auto eye=g+up*5000.;
        for(double h:{5001.,100000.,400000.,36000000.,384400000.}){
            const auto orbital=g+up*h;
            const auto hit=EarthApproach::Ground(planet,orbital,up*(-1.),h);
            assert(hit&&(*hit-g).Length()<.01);
            assert(!EarthApproach::Ground(planet,orbital,up,h));
            cycle(soil,orbital,{up*(-1.),north,east,-1,1,-1,1});
            assert(soil.Floor(g)&&soil.Active());
        }
        cycle(soil,eye,level);
        assert(soil.Active()&&soil.Floor(g)&&soil.PreparedRegions()>=3);
        // Projectile creation is independent of the flight prefetch assertions.
        EarthSoilAdmission projector(atlas,planet);
        for(double h:{14.99,15.01,1000.,5000.})
            assert(projector.Project(g+up*h,up*(-1.),true));
        const auto front=EarthApproach::Ground(planet,eye,east-up*.92,5000.);
        assert(front&&soil.Floor(*front)&&(*front-eye).Length()>5000.);
        auto back=level;back.forward=east*(-1.);back.right=north*(-1.);
        cycle(soil,eye,back);
        assert(!soil.Floor(*front));
        // Look away from the actual approach. The track still prepares touchdown.
        cycle(soil,eye,back,east-up*.92);
        assert(soil.Floor(*front));
        assert(soil.Acquire(*front)&&soil.Reuses()>0);
        cycle(soil,eye+up*10.,level);
        assert(soil.Active()&&soil.Floor(g));
        const auto low=g+up*1000.;
        EarthApproach tilt{(east-up)*std::sqrt(.5),north,(east+up)*std::sqrt(.5),-1,1,-1,1};
        cycle(soil,low,tilt);
        const auto aim=EarthApproach::Ground(planet,low,tilt.forward,1000.);
        assert(aim&&soil.Floor(*aim));
        std::cout<<"lat="<<c.lat<<" at 1 km, 45 deg hit ahead="<<EarthGeo::Dot(*aim-g,east)<<" m\n";
    }
    // Find a real west-facing coast. The water below must not veto the view.
    for(int i=-18000;i<17990;++i){
        const double lon=i*.01;
        const auto g=ground(0.,lon),up=planet.body.Up(g),east=EarthGeo::LongitudeEast(lon);
        if(!atlas.At(up*Planet::Radius).Water())continue;
        const auto eye=g+up*3000.;
        const auto p=EarthApproach::Ground(planet,eye,east-up*.92,3000.);
        if(!p||!EarthMatter::Technical(*p-planet.body.center,atlas))continue;
        EarthSoilAdmission soil(atlas,planet);
        cycle(soil,eye,{east,EarthGeo::Direction(90.,lon),up,-1,1,-1,1});
        assert(!soil.Active()&&!soil.Floor(g)&&soil.Floor(*p));
        std::cout<<"Coast over water at lon="<<lon<<", land ahead prepared\n";
        return 0;
    }
    assert(false);
}
