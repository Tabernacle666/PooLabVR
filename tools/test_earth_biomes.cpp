// Run with the staged earth asset directory as argv[1].
#include "EarthArrival.h"
#include "EarthCartography.h"
#include "EarthSoilAdmission.h"
#include <cassert>
#include <iostream>
using namespace OASIS;
int main(int argc,char** argv){
    assert(argc==2);
    ActiveEarthAtlas=std::make_unique<EarthAtlas>(argv[1]);
    const auto& atlas=*ActiveEarthAtlas;
    PlanetSurface surface{};
    const auto& body=surface.body;
    EarthSoilAdmission soil(atlas,surface);
    std::array<bool,17> seen{};
    for(int lat=-89;lat<90;++lat)for(int lon=-180;lon<180;++lon){
        const auto p=EarthGeo::Direction(lat+.23,lon+.37)*Planet::Radius;
        const auto geo=atlas.At(p);
        if(geo.biome>=seen.size()||seen[geo.biome])continue;
        const auto g=surface.RadialContact(body.center+p).value();
        auto* r=soil.Admit(g);
        assert(r);
        const auto key=r->patch.Key(r->Local(g));
        const auto kind=r->patch.SurfaceKind(key);
        assert(r->patch.FieldAt(key)==EarthMatter::Recipe(geo));
        assert(EarthDetailClass(geo,kind)==EarthTerrainClass(p));
        assert((EarthCartography::Color(geo.biome)[3]==0)==geo.Water());
        if(geo.Water()){
            assert(!soil.ContactLeaf(g+body.Up(g)*1.5,1500.));
            assert(!r->patch.IsAsphalt(key)&&r->patch.WaterDepth(key)>.13);
        }else{
            auto leaf=soil.ContactLeaf(g+body.Up(g)*1.5,1500.);
            assert(leaf&&leaf->substrate==EarthMatter::Recipe(geo));
            assert(leaf->biome==geo.biome);
        }
        seen.at(geo.biome)=true;
    }
    for(bool visited:seen)assert(visited);
    const auto clear=[](WorldPoint,double){return true;};
    const auto ground=[&](WorldPoint p){return body.Altitude(surface.RadialContact(p).value());};
    // A continuous 60% grade failed the old +/-35 cm wheel test.
    const auto target=body.center+EarthGeo::Direction(24.,15.)*Planet::Radius;
    const auto uphill=EarthGeo::LongitudeEast(15.);
    const auto slope=[&](WorldPoint p){return .60*EarthGeo::Dot(p-target,uphill);};
    const auto incline=EarthArrival::Plan(body,atlas,target,uphill,slope,clear);
    assert(incline&&(incline->site-target).Length()<.001);
    assert(!EarthArrival::Plan(body,atlas,target,uphill,slope,[](WorldPoint,double){return false;}));
    for(auto c:{EarthGeo::Coord{24.,15.},EarthGeo::Coord{-25.35,131.03},EarthGeo::Coord{22.,52.}}){
        const auto east=EarthGeo::LongitudeEast(c.lon);
        const auto center=body.center+EarthGeo::Direction(c.lat,c.lon)*Planet::Radius;
        const auto up=body.Up(center);
        const WorldPoint north{east.y*up.z-east.z*up.y,east.z*up.x-east.x*up.z,east.x*up.y-east.y*up.x};
        double low=1.e9,high=-low,worst=0.;
        int probes=0,rejected=0;
        for(int x=-5000;x<=5000;x+=100)for(int z=-5000;z<=5000;z+=100){
            const auto p=body.Surface(center+east*x+north*z);
            const auto geo=atlas.At(p-body.center);
            if(!geo.Desert())continue;
            const double dune=ground(p)-geo.height;
            low=std::min(low,dune);high=std::max(high,dune);
            if(x%500||z%500)continue;
            ++probes;
            auto plan=EarthArrival::Plan(body,atlas,p,north,ground,clear);
            if(!plan){++rejected;continue;}
            worst=std::max(worst,(body.Surface(plan->site)-p).Length());
            assert(atlas.At(plan->site-body.center).Desert());
        }
        std::cout<<c.lat<<","<<c.lon<<" min="<<low<<" max="<<high<<" span="<<high-low
                 <<" m, landings="<<probes-rejected<<"/"<<probes<<" max drift="<<worst<<std::endl;
        assert(probes&&high-low>100.&&rejected==0);
    }
}
