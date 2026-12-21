#include "../src/app/LamarGround.h"
#include <cassert>
#include <iostream>
using namespace OASIS;
int main(int argc,char** argv){
    using namespace Lamar;
    for(unsigned n:{1u,7u,8u,511u,512u,513u,218000u,1000000u,2000000u}){
        std::vector<unsigned char> seen(n);unsigned count=0,groups=0;
        Blocks(n,6.,[&](unsigned id,double,double,unsigned pattern,double,unsigned size){
            assert(size&&size<=64);++groups;
            for(unsigned i=0;i<size;++i){
                const auto key=id+i/block*lanes+i%block;
                assert(key<n&&!seen[key]++);++count;
                const auto m=Member(pattern,i);assert(m.x<1.&&m.x> -46.);
                for(unsigned leg=0;leg<4;++leg)
                    assert(std::abs(FootX(leg,m.scale,0.)-FootX(leg,m.scale,stance)-stride*stance)<1.e-8);
            }
        });
        assert(count==n);std::cout<<n<<" animals, "<<groups<<" groups\n";
    }
    Clock clock;clock.Advance(0,true,false);clock.Advance(.01,true,false);clock.Advance(.02,true,true);
    clock.Advance(200,true,false);clock.Advance(201,true,true);assert(clock.seconds==.01);
    clock.Advance(201.01,true,false);assert(std::abs(clock.seconds-.02)<1.e-7);
    assert(argc==2);
    ActiveEarthAtlas=std::make_unique<EarthAtlas>(argv[1]);
    const auto& atlas=*ActiveEarthAtlas;
    PlanetSurface planet{};LamarValley v;
    const auto outside=v.Relative(0,-1200);
    const auto h=atlas.At(outside).height;
    population=218000;
    assert(h==atlas.At(outside).height);
    auto floor=[&](double x,double z){
        auto p=v.Relative(x,z);
        assert(!atlas.At(p).Water());
        return planet.RadialContact(planet.body.center+p).value();
    };
    auto a=floor(0,hillZ),b=floor(0,0);
    std::cout<<"Eye hill "<<planet.body.Altitude(a)<<" m, leading lane "<<planet.body.Altitude(b)<<" m\n";
    assert(planet.body.Altitude(a)>planet.body.Altitude(b)+5.);
    EarthSoilAdmission soil(atlas,planet);
    auto* r=soil.Admit(b);assert(r);
    const double volume=r->patch.EditedVolumeDelta();
    assert(soil.Hoof(b,v.along,v.across,16800.,.097));
    const double delta=r->patch.EditedVolumeDelta()-volume;
    assert(std::abs(delta)<1.e-7);
    soil.Tick(.014);
    const auto changes=soil.SnapshotChanges();
    std::cout<<"Soil updates "<<changes.size()<<" volume delta "<<delta<<"\n";
    assert(!changes.empty());
    Ground g{planet};
    Tracks tracks;tracks.Begin();
    auto animal=Member(0,0);
    auto eye=v.Local(b-planet.body.center);
    const auto visit=[&]{tracks.Visit(g,soil,eye,1.,1,0,0,animal,.45,[](WorldPoint,double){});};
    visit();assert(tracks.applied>0);
    tracks.Begin();visit();assert(!tracks.applied);
    std::cout<<"Soil "<<r->patch.CellSize()<<" m\n";
}
