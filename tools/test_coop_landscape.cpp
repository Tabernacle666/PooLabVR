// g++ -O2 -std=c++20 tools/test_coop_landscape.cpp -o landscape && ./landscape <atlas>
#include "../src/app/HandlingShovel.h"
#include <cassert>
#include <iostream>
using namespace OASIS;
using namespace OASIS::Playfield;
int main(int argc,char** argv){
    assert(argc==2);
    enabled=true;
    ActiveEarthAtlas=std::make_unique<EarthAtlas>(argv[1]);
    PlanetSurface surface{};
    EarthSoilAdmission earth(*ActiveEarthAtlas,surface);
    earth.OpenYard();
    const auto pos=[&](double x,double z){return surface.body.center+Point(x,z);};
    const auto sample=[&](double x,double z){
        const auto hit=surface.RadialContact(pos(x,z));
        assert(hit);
        auto a=earth.Acquire(*hit);assert(a);
        const auto p=a->Local(*hit);
        const auto h=surface.body.Altitude(*hit);
        assert(std::abs(a->Ground(p)-h)<.001);
        return std::pair{h,a->patch.FieldAt(a->patch.Key(p))};
    };
    using M=Matter::FieldMaterial;
    assert(sample(-25,134).second==M::PlanetMarsh);
    assert(sample(29+37,134).second==M::PlanetMarsh);
    assert(sample(72,134).first>sample(62,134).first+.6);
    assert(sample(parkX,parkZ).second==M::Grass);
    assert(sample(90,road).second==M::Asphalt);
    assert(sample(93,-102).first>41.78);
    for(double dx:{-.94,.94})for(double dz:{-1.46,1.46})assert(std::abs(sample(shedX+dx,shedZ+dz).first-43.)<.012);
    for(int i=0;i<96;++i){
        const double t=i*2.*std::numbers::pi/96.,v=78.*std::sin(t);
        const double x=139.+53.*std::cos(t)+12.*std::sin(v*.072)+5.*std::sin(v*.144);
        const auto [h,m]=sample(x,135.+v);
        assert(m==M::PlanetSand&&h>=43.98);
    }
    assert(sample(139.+53.*std::sqrt(1.-24.*24./(78.*78.))+12.*std::sin(24.*.072)+5.*std::sin(24.*.144),159.).first>46.);
    // Paint has neither cracks nor overlap. Integrate projected signed area.
    double area=0,asphalt=0,lines=0;
    RoadPaint(surface.body.center,pos(70,road-10),pos(90,road-10),pos(70,road+10),
        [&](WorldPoint a,WorldPoint b,WorldPoint c,float kind){
            const auto v=Local(b-a),w=Local(c-a);
            const double part=(v.x*w.z-w.x*v.z)*.5;
            assert(part>0);area+=part;
            if(kind)asphalt+=part;
            if(kind==24||kind==25)lines+=part;
        });
    assert(std::abs(area-200.)<.001&&std::abs(asphalt-90.)<.001&&std::abs(lines-4.1)<.001);
    double h=0;
    assert(!Walk({2,5.04},{2,4.94},h)&&Walk({0,5.04},{0,4.94},h));
    for(int j=0;j<60;++j)assert(Walk({5,3.-j*.1},{5,3.-(j+1)*.1},h));
    assert(std::abs(h-storey)<.001&&!Walk({0,4.94},{0,5.04},h));
    assert(!Walk({3.9,0},{4.04,0},h));
    for(int j=0;j<60;++j)assert(Walk({5,-3.+j*.1},{5,-3.+(j+1)*.1},h));
    assert(h==0);
    auto y=earth.Acquire(pos(0,0));assert(y);
    for(const auto& pile:Yard::Stocks){
        auto key=y->patch.Key(y->Local(pos(pile.x,pile.z)));
        assert(y->patch.Read(key).thicknessM>.6);
    }
    HandlingShovel shovel;shovel.SelectLocal(true);
    const auto dig=[&](double x,double z){
        auto r=earth.Acquire(pos(x,z));return shovel.Stroke(r->patch,r->patch.Key(r->Local(pos(x,z))));
    };
    assert(!dig(76,road));
    assert(dig(-25,134)&&shovel.Volume()>0.);
    assert(dig(parkX,parkZ)&&!shovel.Volume());
    std::cout<<"Shared relief and material, 96 sand samples, bank, jump, asphalt, road coverage, stairs, shed support, 12 stocks and shovel OK\n";
}
