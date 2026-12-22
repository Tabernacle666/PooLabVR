// g++ -std=c++20 -O2 -Isrc/app -Isrc/core tools/audit_planet.cpp -o audit_planet
#include "FaunaFlight.h"
#include "SpxBerth.h"
#include <cstdio>
using namespace OASIS;
int main(int argc,char** argv){
    if(argc!=2)return 2;
    ActiveEarthAtlas=std::make_unique<EarthAtlas>(argv[1]);
    const auto& atlas=*ActiveEarthAtlas;
    const PlanetSurface surface{Planet{},5000.};
    const auto& body=surface.body;
    const auto& sweni=SweniFrame();
    const auto pool=sweni.at({0.,Sweni::centre(0.)});
    const auto geo=atlas.At(pool);
    const auto point=body.center+pool;
    const auto bed=surface.RadialContact(point);
    if(!bed)return 3;
    const auto column=VehicleLab::SpxColumn(surface,point);
    printf("Sweni: pool %.3f m over bed, atlas %.3f m, SPX %.3f m\n",
           Sweni::stage-body.Altitude(*bed),geo.Depth(),column.depth);
    unsigned open=0,navigable=0,marked=0;
    for(int y=-89;y<90;++y)for(int x=-180;x<180;++x){
        const auto p=EarthGeo::Direction(y+.23,x+.37)*Planet::Radius;
        const auto s=atlas.At(p);
        if(s.Water()&&!s.Marine()&&!s.riverAxis&&!s.Regional()){
            ++open;
            navigable+=VehicleLab::SpxColumn(surface,body.center+p).depth>=.65;
        }
        marked+=s.land==EarthCover::QuarryRock||s.land==EarthCover::QuarrySand;
    }
    printf("64440 positions: inland water outside mapped rivers and local coverage %u, depth >= 0.65 m %u, quarry codes %u\n",open,navigable,marked);
    // team/vehicules 721cb8f, end of Canada::Spine and test_canada.
    // Sample the same westbound leg without the road's default 12 m.
    const auto dock=EarthGeo::Direction(49.22,-123.202)*Planet::Radius;
    const auto west=EarthGeo::LongitudeEast(-123.202)*(-1.);
    const auto vessel=dock+west*1.45;
    const auto hull=VehicleLab::SpxColumn(surface,body.center+vessel);
    const VehicleLab::SpxBerth berth{vessel,west};
    const auto observer=body.center+dock*(1.+2.75/Planet::Radius);
    printf("Canada: at donor berth %.3f m water, fits %d, bed %.3f m\n",
           hull.depth,int(berth.Fits(surface,observer)),hull.bed);
    unsigned pass=0;
    for(;pass<=70000;pass+=10)
        if(VehicleLab::SpxColumn(surface,body.center+vessel+west*pass).depth<.65)break;
    printf("Canada: first sub-clearance sample at %u m (10 m spacing)\n",pass);
    Lamar::population=218000;
    Sweni::visit=true;
    unsigned marine=0,immersed=0;
    double deepest=0.;
    for(unsigned j=1;j<=FaunaFlight::count;++j){
        const auto eye=FaunaFlight::Sample(surface,j);
        auto s=atlas.At(eye-body.center);
        if(!s.Marine())continue;
        ++marine;
        const double depth=s.height-body.Altitude(eye);
        immersed+=depth>0.;
        deepest=std::max(deepest,depth);
    }
    printf("Flight %u positions: marine %u, below water %u, deepest %.3f m\n",FaunaFlight::count,marine,immersed,deepest);
    return immersed||!geo.wetBed||std::abs(Sweni::stage-body.Altitude(*bed)-column.depth)>.001?1:0;
}
