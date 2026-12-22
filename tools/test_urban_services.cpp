// c++ -std=c++20 -O2 tools/test_urban_services.cpp -o /tmp/services && /tmp/services
#include "../src/core/UrbanServices.h"
#include "../src/core/PlanetSurface.h"
#include <array>
#include <cassert>
#include <cstdio>
#include <limits>

using namespace OASIS::UrbanServices;
using OASIS::ReceptionGrid;
int main(){
    using std::abs;
    const auto& sites=Layout();
    std::array<int,5> counts{};
    int tanks=0,perimeter=0;
    double closest=std::numeric_limits<double>::max();
    auto pole=[&](double x,double z){
        return std::count_if(sites.begin(),sites.end(),[=](Site s){
            return s.kind==Kind::Pole&&abs(x-s.x)<1.e-6&&abs(z-s.z)<1.e-6;
        });
    };
    OASIS::PlanetSurface surface{};
    OASIS::FirstPlanetReception=true;
    for(const auto& a:sites){
        ++counts.at(int(a.kind));
        tanks+=a.transformer;
        assert(a.x>Low&&a.x<High&&a.z>Low&&a.z<High);
        const OASIS::WorldPoint point{a.x,0.,a.z};
        assert(surface.ContactHeight(point));
        if(a.kind==Kind::Span){
            assert(pole(a.x,a.z-Pitch*.5)==1&&pole(a.x,a.z+Pitch*.5)==1);
            continue;
        }
        const auto road=ReceptionGrid::RoadDistance(point,surface.body);
        if(a.kind==Kind::Grate){
            assert(road+.252<4.&&road>3.4);
            continue;
        }
        assert(road>=4.5);
        assert(Reserved(a.x,a.z,a.x,a.z,0.));
        if(a.kind==Kind::Hydrant){
            assert(std::abs(std::remainder(a.alongX?a.z:a.x,Block)-WaterOffset)<1.e-6);
            const double station=a.alongX?a.x:a.z;
            if(station>=0.&&station<=Block)++perimeter;
            assert(WaterOffset*LampOffset<0);
        }
        if(a.kind==Kind::Lamp){
            assert(std::abs(road-LampOffset)<1.e-6);
            assert(road-LensReach>0&&road-LensReach<4.);
            for(double axis:{0.,Block}){
                // Includes the upper wire nearest the curb and lamp housing.
                assert(std::abs(a.x-(axis-LineOffset))>1.4+(a.alongX?.25:3.35));
            }
        }
        for(const auto& b:sites){
            if(&a==&b||b.kind==Kind::Span||b.kind==Kind::Grate)continue;
            const double d=std::hypot(a.x-b.x,a.z-b.z);
            assert(d>2.);
            if(a.kind==Kind::Lamp&&b.kind==Kind::Pole)closest=std::min(closest,d);
        }
        // Existing bus shelter, bench, litter bin, mailbox and building.
        assert(std::hypot(a.x-8.5,a.z-34.)>4.);
        for(double z:{45.,49.,82.})assert(std::hypot(a.x-7.4,a.z-z)>2.);
        assert(a.x<17.||a.x>34.||a.z<70.||a.z>106.);
    }
    assert((counts==std::array<int,5>{48,46,108,28,24}));
    assert(perimeter==12);
    assert(tanks==12);
    assert(!Reserved(225,20,385,385,0.));
    assert(!Reserved(2000,2000,2010,2010,10.));
    assert(Reserved(-8.,0.,-7.,10.,0.));
    assert(Reserved(-5.3,63.,-5.,65.,0.));
    std::printf("poles=%d spans=%d transformers=%d lamps=%d hydrants=%d drains=%d min_pole_lamp_m=%.3f\n",
        counts[0],counts[1],tanks,counts[2],counts[3],counts[4],closest);
}
