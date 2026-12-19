// Test the actual triangle emitter, including triangles straddling the
// date line and the poles. Every child must preserve winding and area.
#include "../src/core/EarthMaterialCut.h"
#include <cassert>
#include <iostream>
using namespace OASIS;
static WorldPoint Cross(WorldPoint a,WorldPoint b){
    return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};
}
int main(int argc,char** argv){
    assert(argc==2);
    const EarthAtlas atlas(argv[1]);
    const WorldPoint center{0.,-Planet::Radius,0.};
    size_t faces=0,children=0;
    const auto check=[&](double lat,double lon,double extent,double altitude){
        const auto up=EarthGeo::Direction(lat,lon),east=EarthGeo::LongitudeEast(lon);
        const auto north=Cross(east,up);
        const auto p=center+up*Planet::Radius;
        const auto a=p+(east+north)*extent,b=p+(east-north)*extent,c=p-east*extent;
        const auto parent=Cross(b-a,c-a);
        const EarthMaterialCut cut{atlas,center,p+up*altitude,1472.};
        double area=0.;
        size_t sub=0;
        cut.Visit(a,b,c,[&](WorldPoint x,WorldPoint y,WorldPoint z){
            const auto normal=Cross(y-x,z-x);
            const double ratio=EarthGeo::Dot(normal,parent)/EarthGeo::Dot(parent,parent);
            assert(ratio>=-1.e-12);
            area+=ratio;
            ++sub;
        });
        assert(std::abs(area-1.)<1.e-9);
        ++faces;children+=sub;
        return sub;
    };
    for(double lat:{-90.,-89.9,-82.,-45.,0.,45.,70.,82.,89.9,90.})
        for(double lon:{-180.,-179.99,-82.,-73.65,0.,15.,90.,179.99,180.})
            for(double extent:{100.,20000.,100000.})check(lat,lon,extent,1800000.);
    assert(check(24.,15.,1000.,5000.)==1); // uniform sand
    assert(check(70.,-82.,100000.,1800000.)>1);
    assert(check(70.,-82.,100000.,384400000.)==1); // unresolved
    std::cout<<"faces="<<faces<<" children="<<children<<" winding and area preserved\n";
}
