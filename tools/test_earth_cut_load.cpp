// Measure the streaming reservation separately from the permanent MG2 catalogue.
#include "../src/core/PlanetSurface.h"
#include <cassert>
#include <chrono>
#include <iostream>
using namespace OASIS;
int main(int argc,char** argv){
    assert(argc==2);
    ActiveEarthAtlas=std::make_unique<EarthAtlas>(argv[1]);
    const PlanetSurface s{{},5000.,1000.};
    const auto catalogue=s.MeasuredPages();
    for(auto site:{EarthGeo::Coord{27.9881,86.925},EarthGeo::Coord{45.83,6.86},
                   EarthGeo::Coord{36.1,-112.1},EarthGeo::Coord{24.,15.},
                   EarthGeo::Coord{-85.,40.},EarthGeo::Coord{45.505,-73.587}}){
        const auto p=s.RadialContact(s.body.center+EarthGeo::Direction(site.lat,site.lon)*Planet::Radius).value();
        const auto eye=s.body.Surface(p,s.body.Altitude(p)+2.);
        const auto reach=(std::ceil(s.HorizonChord(eye)/s.Page)+1.)*s.Page;
        const auto keys=s.Request(eye,s.fineReach);
        auto resident=catalogue;
        resident.insert(keys.begin(),keys.end());
        for(auto projection:{1472.,2048.,3072.}){
            size_t count=0;
            const auto t=std::chrono::steady_clock::now();
            s.Select(eye,reach,projection,resident,[&](WorldPoint,WorldPoint,WorldPoint){++count;});
            const auto ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-t).count();
            assert(count>0);
            std::cout<<site.lat<<","<<site.lon<<" focal/error="<<projection<<" triangles="<<count
                     <<" pages="<<(count+4095)/4096<<" selection_ms="<<ms<<std::endl;
        }
    }
}
