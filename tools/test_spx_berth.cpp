// g++ -std=c++20 -O2 -Isrc/app -Isrc/core tools/test_spx_berth.cpp
#include "SpxBerth.h"
#include <cassert>
#include <cstdio>
using namespace OASIS;
using namespace OASIS::VehicleLab;
int main(int argc,char** argv){
    assert(argc==2);
    ActiveEarthAtlas=std::make_unique<const EarthAtlas>(argv[1]);
    const PlanetSurface surface{Planet{},5000.};
    const auto& body=surface.body;
    auto search=[&](WorldPoint point){
        SpxSearch scan;
        const auto eye=*surface.RadialContact(body.center+point)+body.Up(body.center+point)*1.72;
        std::optional<SpxBerth> found;
        for(int i=0;i<24&&!found;++i)found=scan.Next(surface,eye);
        assert(!scan.Next(surface,eye));
        if(found){
            assert(found->Fits(surface,eye));
            assert(!found->Fits(surface,eye+body.Up(eye)*150.));
        }
        return found;
    };
    EarthSample s{};s.biome=16;s.body=WaterBody::Open;
    assert(!SpxBerth::Open(s));
    s.waterDepth=.64f;assert(!SpxBerth::Open(s));
    s.waterDepth=1.4f;assert(SpxBerth::Open(s));
    for(auto kind:{WaterBody::River,WaterBody::Wetland}){s.body=kind;assert(!SpxBerth::Open(s));}
    assert(!search(SweniFrame().at(Sweni::lookout)));
    assert(!search(SweniFrame().at({-26.,Sweni::centre(-26.)})));
    assert(!search(KenogamiLaunch::Berth()));
    const auto a=search(KenogamiLaunch::Beach()),b=search(KenogamiLaunch::Beach());
    assert(a&&b&&(a->radial-b->radial).Length()<1.e-6);
    printf("repeatable berth %.2f m from shore observer, %.2f m depth\n",
        (a->radial-KenogamiLaunch::Beach()).Length(),SpxColumn(surface,body.center+a->radial).depth);
}
