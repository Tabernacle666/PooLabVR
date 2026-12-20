// Measure the streaming reservation separately from the permanent MG2 catalogue.
#include "../src/core/PlanetSurface.h"
#include "../src/core/EarthMaterialCut.h"
#include <cassert>
#include <chrono>
#include <iostream>
using namespace OASIS;
int main(int argc,char** argv){
    assert(argc==2);
    ActiveEarthAtlas=std::make_unique<EarthAtlas>(argv[1]);
    const PlanetSurface s{{},5000.,1000.};
    const auto catalogue=s.MeasuredPages();
    struct Case { double lat,lon,altitude; };
    for(auto site:{Case{48.36047,-71.5562,0},Case{48.36047,-71.5562,5000},Case{48.36047,-71.5562,25000},
                   Case{27.9881,86.925,0},Case{45.83,6.86,0},
                   Case{36.1,-112.1,0},Case{24.,15.,0},
                   Case{-85.,40.,0},Case{45.505,-73.587,0},
                   Case{70.,-82.,1800000.},Case{45.,-80.,1000000.},
                   Case{56.,55.,9000000.},Case{30.,90.,200000.},Case{60.,55.,6000000.},Case{33.,88.,250000.},
                   Case{50.,80.,3152670.},Case{61.,6.,50000.},Case{-7.95,-14.35,10000.},Case{0.,179.99,3152670.}}){
        const auto p=s.RadialContact(s.body.center+EarthGeo::Direction(site.lat,site.lon)*Planet::Radius).value();
        const double h=site.altitude>0.?site.altitude:s.body.Altitude(p)+2.;
        const auto eye=s.body.Surface(p,h);
        const auto reach=(std::ceil(s.HorizonChord(eye)/s.Page)+1.)*s.Page;
        const auto keys=s.Request(eye,s.fineReach);
        auto resident=catalogue;
        resident.insert(keys.begin(),keys.end());
        for(auto projection:{1472.,2048.,3072.}){
            size_t count=0,source=0;
            const EarthMaterialCut cut{*ActiveEarthAtlas,s.body.center,eye,projection};
            const auto t=std::chrono::steady_clock::now();
            s.Select(eye,reach,projection,resident,[&](WorldPoint a,WorldPoint b,WorldPoint c){
                ++source;
                cut.Visit(s.Warp(a),s.Warp(b),s.Warp(c),[&](WorldPoint,WorldPoint,WorldPoint){++count;});
            });
            const auto ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-t).count();
            assert(count>=source&&source>0);
            assert((count+4095)/4096<=(EarthMaterialCut::PeakTriangles+4095)/4096);
            std::cout<<site.lat<<","<<site.lon<<" h="<<h<<" focal/error="<<projection<<" source="<<source<<" triangles="<<count
                     <<" pages="<<(count+4095)/4096<<" selection_ms="<<ms<<std::endl;
        }
    }
}
