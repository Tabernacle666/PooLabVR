// g++ -std=c++20 -O2 -Isrc/core -Isrc/app tools/test_lake_depth.cpp
#include "SpxBerth.h"
#include "OceanGeography.h"
#include <cassert>
#include <cstdio>
using namespace OASIS;
int main(int argc,char** argv){
    assert(argc==2);
    ActiveEarthAtlas=std::make_unique<const EarthAtlas>(argv[1]);
    const auto& atlas=*ActiveEarthAtlas;
    const PlanetSurface surface{Planet{},5000.};
    const auto& body=surface.body;
    EarthSoilAdmission soil(atlas,surface);
    unsigned count=0,launched=0;
    double lo=1.e9,hi=0.;
    // Locate actual dry/wet boundaries in the world raster, including both hemispheres.
    for(int y=-70;y<=70;++y)for(int x=-179;x<180;++x){
        const auto p=EarthGeo::Direction(y+.23,x+.37)*Planet::Radius;
        const auto s=atlas.At(p);
        if(!s.inferredLake)continue;
        assert(s.Water()&&!s.NativeWater()&&!s.riverAxis&&!s.Regional());
        const auto east=EarthGeo::LongitudeEast(x+.37);
        auto sample=[&](double a){return atlas.At(p+east*a);};
        double l=0,r=0;
        for(r=100.;r<=6000.&&sample(r).inferredLake;r+=100.)l=r;
        if(r>6000.||sample(r).Water())continue;
        for(int i=0;i<32;++i){
            double m=.5*(l+r);
            if(sample(m).inferredLake)l=m;else r=m;
        }
        if(!sample(l-100.).inferredLake||sample(l+2.).Water())continue;
        const auto a=sample(l-.1),b=sample(l-2.),c=sample(l-5.),d=sample(l-100.);
        assert(a.Depth()<.03&&b.Depth()<.65&&c.Depth()>.65&&d.Depth()>c.Depth());
        lo=std::min(lo,double(d.Depth()));hi=std::max(hi,double(d.Depth()));
        const auto at=p+east*(l-5.);
        const auto v=body.center+at;
        const auto hull=VehicleLab::SpxColumn(surface,v);
        assert(std::abs(hull.depth-c.Depth())<1.e-5);
        assert(std::abs(OceanGeography::Depth(OceanGeography::Coast(at))-hull.depth)<1.e-5);
        if(count<4){
            VehicleLab::SpxSearch search;
            const auto dry=body.center+p+east*(l+2.);
            const auto eye=*surface.RadialContact(dry)+body.Up(dry)*1.72;
            for(int n=0;n<24;++n)if(search.Next(surface,eye)){++launched;break;}
            auto* local=soil.Admit(*surface.RadialContact(v));assert(local);
            const auto k=local->patch.Key(local->Local(v));
            const auto q=local->Position({(k.x+.5)*.1,(k.y+.5)*.1},0.);
            ActivePlanetSoil=&soil;
            const auto before=VehicleLab::SpxColumn(surface,q);
            assert(std::abs(before.depth-atlas.At(q-body.center).Depth())<1.e-5);
            assert(std::abs(before.bed+before.depth-body.Altitude(*surface.RadialContact(q)))<.001);
            Matter::SoilColumn sand{};sand.thicknessM=.2;sand.history.sandFraction=1.;
            local->patch.Deposit(k,sand);
            const auto after=VehicleLab::SpxColumn(surface,q);
            assert(std::abs(after.depth-local->patch.WaterDepth(k))<1.e-6);
            assert(std::abs(after.depth-before.depth+.2)<.001&&std::abs(after.bed-before.bed-.2)<.001);
            ActivePlanetSoil=nullptr;
        }
        ++count;
    }
    printf("%u dry shores, depths at 100 m %.3f to %.3f m, %u/4 launches\n",count,lo,hi,launched);
    assert(count>4&&hi-lo>.1&&launched>0);
}
