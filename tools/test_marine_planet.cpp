// g++ -O2 -std=c++20 -Isrc/app -Isrc/core tools/test_marine_planet.cpp
#include "marine/Ocean.h"
#include "SpxWater.h"
#include "EarthArrival.h"
#include <cassert>
#include <cstdio>
using namespace OASIS;
using namespace OASIS::Pelagic;

int main(int argc,char** argv){
    assert(argc==2);
    ActiveEarthAtlas=std::make_unique<const EarthAtlas>(argv[1]);
    const auto& atlas=*ActiveEarthAtlas;
    const OceanGrid grid;
    for(double lat:{-90.,-88.,-15.,0.,52.,81.,90.}){
        int row=grid.row(lat);
        auto x=grid.wrap(grid.column(-180.,row),row);
        assert(x==grid.wrap(grid.column(180.,row),row));
        auto a=grid.point(-1,row),b=grid.point(grid.columns(row)-1,row);
        assert(a.lon==b.lon&&a.lat==b.lat);
        assert(pageSlot(grid.wrap(x-1,row),row)==pageSlot(-1,row));
    }
    double previous=1.;
    for(double d=0.;d<100.;d+=.125){
        const auto l=bottomLight(d);
        assert(l<=previous&&l>=0.&&((d>=BlackDepth)==(l==0.)));
        previous=l;
    }
    const auto wet=atlas.At(KenogamiLaunch::Berth());
    assert(!wet.Marine()&&wet.Water()&&!MarineSurvey::Find(KenogamiLaunch::Berth()));
    auto bed=wet;
    bed.body=WaterBody::Ocean;bed.waterDepth=8.f;bed.bottom=WaterBed::Rock;
    unsigned warmReef=0,coldKelp=0,warmKelp=0;
    for(int x=0;x<256;++x)for(int n=0;n<PerPage;++n){
        const auto seed=seedHabitat(x,17,n);
        assert(!oceanStock(seed,wet,0.,{1.}));
        for(auto kind:{WaterBody::River,WaterBody::Lake,WaterBody::DeepLake,WaterBody::Wetland}){
            auto fresh=bed;fresh.body=kind;
            assert(!oceanStock(seed,fresh,0.,{1.}));
        }
        auto dark=bed;dark.waterDepth=BlackDepth;
        if(seed.kind==Stock::Coral||seed.kind==Stock::Kelp||seed.kind==Stock::Reef)
            assert(!oceanStock(seed,dark,0.,{1.}));
        if(seed.kind==Stock::Coral||seed.kind==Stock::Reef){
            assert(!oceanStock(seed,bed,66.,{0.,false,true}));
            assert(!oceanStock(seed,bed,4.,{1.,true}));
            warmReef+=oceanStock(seed,bed,4.,{1.});
        }
        if(seed.kind==Stock::Kelp){
            coldKelp+=oceanStock(seed,bed,47.,{0.});
            warmKelp+=oceanStock(seed,bed,4.,{1.});
        }
    }
    assert(warmReef>0&&coldKelp>warmKelp&&warmKelp>0);
    const PlanetSurface surface{Planet{},5000.};
    const auto& body=surface.body;
    std::array<unsigned,9> counts{};
    unsigned sea=0,dry=0,nursery=0,squid=0,shallow=0,abyss=0;
    for(int lat=-89;lat<90;lat++)for(int lon=-180;lon<180;lon++){
        const EarthGeo::Coord c{lat+.23,lon+.37};
        const auto sample=atlas.At(c);
        if(!sample.Marine()){++dry;continue;}
        ++sea;
        assert(sample.Water()&&sample.TreeWeight()==0.f&&sample.Depth()>0.);
        const int z=grid.row(c.lat),x=grid.wrap(grid.column(c.lon,z),z);
        const auto coast=coastalClimate(atlas,grid.point(x,z));
        if(coast.estuary)++nursery;
        if(sample.Depth()<BlackDepth)++shallow;
        if(sample.Depth()>1000.)++abyss;
        if(squidHabitat(c,sample)){++squid;assert(c.lat<0.&&sample.Depth()>550.);}
        for(int n=0;n<PerPage;n++){
            auto seed=seedHabitat(x,z,n);
            auto at=grid.point(x,z,seed.x/PageSize-x,seed.z/PageSize-z);
            auto geo=atlas.At(at);
            const auto ok=oceanStock(seed,geo,at.lat,coast);
            assert(ok==oceanStock(seedHabitat(x,z,n),geo,at.lat,coast));
            if(!ok)continue;
            ++counts.at(unsigned(seed.kind));
            if(seed.kind==Stock::Coral||seed.kind==Stock::Kelp){
                assert(bottomLight(geo.Depth())>=.01);
                if(seed.kind==Stock::Coral)assert(!coast.polar&&!coast.estuary);
            }
        }
    }
    printf("%u sea / %u other, %u lit shelves, %u deep, %u estuarine, %u squid areas\n",
           sea,dry,shallow,abyss,nursery,squid);
    for(auto n:counts){printf("%u ",n);assert(n>0);}
    puts("");
    assert(abyss&&shallow&&nursery&&squid&&sea+dry==64440);
    for(auto c:{EarthGeo::Coord{10.,-152.},{-25.,90.},{25.,-40.},{-60.,-120.}}){
        const MarineSurvey::Chart site(c);
        auto p=site.Radial(0,0);
        const auto geo=atlas.At(p);
        assert(geo.Marine()&&MarineSurvey::Find(p));
        assert(navigable(site,atlas));
        auto depth=atlas.OceanDepthAt(c);
        assert(depth&&*depth>1000.&&std::abs(geo.Depth()-*depth)<22.);
        auto hull=VehicleLab::SpxColumn(surface,body.center+p);
        auto g=surface.RadialContact(body.center+p);
        assert(g&&std::abs(body.Altitude(*g)-hull.bed)<1.e-6);
        assert(std::abs(hull.bed+hull.depth)<.001);
        assert(!surface.Request(*g,1000.).empty());
        assert(!EarthArrival::Plan(body,atlas,body.center+p,site.north,
            [&](WorldPoint v){return body.Altitude(*surface.RadialContact(v));},
            [](WorldPoint,double){return true;}));
        printf("Ocean %.1f %.1f depth %.2f m. Bottom %.2f m\n",c.lat,c.lon,geo.Depth(),hull.bed);
    }
    assert(!navigable(MarineSurvey::Chart({24.,15.}),atlas));
    // A region of the old dive route has no override or privileged geography.
    const MarineSurvey::Chart fiji({-17.3499010746,178.07471});
    assert(!atlas.At(fiji.Radial(0.,-24.)).Water());
    for(double z:{4.,10.,150.,320.}){
        const auto g=atlas.At(fiji.Radial(0.,z));
        assert(g.Water()&&g.Marine());
        printf("Fiji %.0f m from former track origin, depth %.3f m\n",z,g.Depth());
    }
}
