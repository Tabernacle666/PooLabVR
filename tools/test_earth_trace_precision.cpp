// Regression for the ordinary planetary TLAS: the camera already renders
// split coordinates, so ray origins must not be rounded back to world float.
#include "../src/core/PlanetSurface.h"
#include <cassert>
#include <iostream>
using namespace OASIS;
static WorldPoint F(WorldPoint p){return {float(p.x),float(p.y),float(p.z)};}
int main(int argc,char** argv){
    assert(argc==2);
    ActiveEarthAtlas=std::make_unique<EarthAtlas>(argv[1]);
    PlanetSurface surface{{{0,-Planet::Radius,0}},5000.};
    for(auto site:{EarthGeo::Coord{24.,15.},EarthGeo::Coord{-85.,40.}}){
        const auto up=EarthGeo::Direction(site.lat,site.lon);
        const auto east=EarthGeo::LongitudeEast(site.lon);
        const auto north=WorldPoint{east.y*up.z-east.z*up.y,east.z*up.x-east.x*up.z,east.x*up.y-east.y*up.x};
        const auto center=surface.body.center+up*Planet::Radius;
        const auto ground=surface.RadialContact(center);assert(ground);
        const auto eye=*ground+up*1.7;
        const auto hi=F(eye),lo=F(eye-hi);
        const auto grid=[](double x){return float(std::floor(x/2000.)*2000.);};
        const WorldPoint base{grid(hi.x),grid(hi.y),grid(hi.z)};
        double oldError=0.,newError=0.,oldNormalError=0.;
        for(int x=-20;x<=20;++x)for(int z=-20;z<=20;++z){
            // Near the viewer, including the same subpixel sampling crossed
            // on every frame of a head rotation.
            const auto p=surface.RadialContact(center+east*(x*.071)+north*(z*.067));assert(p);
            const auto point=*p+up*.0582524271;
            const auto fromEye=F(*p-eye);
            const auto old=F(hi+F(lo+fromEye)+F(up*.0582524271));
            const auto local=F(F(hi-base)+F(lo+fromEye));
            const auto corrected=F(local+F(up*.0582524271));
            oldError=std::max(oldError,(old-point).Length());
            oldNormalError=std::max(oldNormalError,std::abs(EarthGeo::Dot(old-point,up)));
            newError=std::max(newError,(base+corrected-point).Length());
            // Native mesh instances use the same split-translation equation.
            const auto instance=*p+east*123.456;
            const auto ih=F(instance),il=F(instance-ih);
            assert((F(F(ih-base)+il)-(instance-base)).Length()<.001);
        }
        assert(oldNormalError>.058&&newError<.001);
        double minHeight=1.e10,maxHeight=-1.e10;
        for(int x=-10;x<=10;++x)for(int z=-10;z<=10;++z){
            const auto q=surface.body.Surface(center+east*(x*50.)+north*(z*50.));
            const auto h=surface.body.Altitude(surface.Warp(q))-ActiveEarthAtlas->At(q-surface.body.center).height;
            minHeight=std::min(minHeight,h);maxHeight=std::max(maxHeight,h);
        }
        assert(maxHeight-minHeight>(site.lat<0.?4.:12.));
        std::cout<<site.lat<<": original error "<<oldError<<" m (radial "<<oldNormalError
                 <<" m), rebased "<<newError<<" m, dune relief "<<maxHeight-minHeight<<" m\n";
    }
}
