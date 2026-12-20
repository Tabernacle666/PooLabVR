#include "../src/core/PlanetSurface.h"
#include "../src/app/EarthMatter.h"
#include <cassert>
#include <iostream>
int main(int argc,char** argv){
    using namespace OASIS;
    assert(argc>=2);
    ActiveEarthAtlas=std::make_unique<EarthAtlas>(argv[1]);
    const auto& atlas=*ActiveEarthAtlas;
    assert(atlas.MontrealIsland(EarthGeo::Direction(45.51,-73.65)*Planet::Radius));
    assert(!atlas.MontrealIsland(EarthGeo::Direction(45.62,-73.75)*Planet::Radius));
    PlanetSurface s{{{0.,-Planet::Radius,0.}}};
    using M=Matter::FieldMaterial;
    size_t firm=0,wet=0;
    for(double x=-29997.5;x<20000.;x+=60.)for(double z=-15997.5;z<26000.;z+=60.){
        WorldPoint d{x,std::sqrt(Planet::Radius*Planet::Radius-x*x-z*z),z};
        if(!atlas.MontrealIsland(d))continue;
        const auto geo=atlas.At(d);
        assert(!geo.Grass()&&geo.TreeWeight()==0.f&&!geo.Water());
        assert(EarthMatter::Technical(d,atlas)&&EarthTerrainClass(d)==26.f);
        const auto kind=EarthMatter::RecipeAt(d,atlas);
        assert(Matter::IslandMud(kind));
        if(kind==M::PlanetMarsh)++wet;else ++firm;
    }
    assert(firm&&wet);
    std::cout<<"Island samples: mud "<<firm<<", marsh "<<wet<<"\n";
    for(double z:{0.,5.})assert(EarthMatter::RecipeAt({0.,Planet::Radius,z},atlas)==M::PlanetMud);
    const auto mount=EarthGeo::Direction(45.505,-73.587)*Planet::Radius;
    size_t count=0;
    double error=0.,peak=0.;
    for(int x=-1600;x<=1600;x+=13)for(int z=-1600;z<=1600;z+=13){
        const auto p=mount+WorldPoint{double(x),0.,double(z)};
        if(!atlas.MontrealPark(p))continue;
        const auto hit=s.RadialContact(s.body.center+p);
        assert(hit);
        const double h=s.body.Altitude(*hit);
        error+=std::abs(h-atlas.At(p).height);
        peak=std::max(peak,h);
        ++count;
    }
    assert(count>10000&&peak>230.&&peak<235.&&error/count<.30);
    std::cout<<"Mount Royal: "<<count<<" samples, DTM mean absolute error "<<error/count<<" m, peak "<<peak<<" m\n";
}
