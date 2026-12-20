// Regression for duplicate terrain: every sample under the detailed stock
// must intersect exactly one native surface and zero coarse triangles.
#include "../src/core/PlanetSurface.h"
#include <cassert>
#include <iostream>
using namespace OASIS;
static WorldPoint Cross(WorldPoint a,WorldPoint b){
    return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};
}
static bool Hit(WorldPoint center,WorldPoint d,WorldPoint a,WorldPoint b,WorldPoint c){
    const auto e=b-a,f=c-a,h=Cross(d,f);
    const double det=EarthGeo::Dot(e,h);
    if(std::abs(det)<1.e-12)return false;
    const auto v=center-a,w=Cross(v,e);
    const double s=EarthGeo::Dot(v,h)/det,t=EarthGeo::Dot(d,w)/det;
    return s>=0.&&t>=0.&&s+t<=1.&&EarthGeo::Dot(f,w)/det>0.;
}
int main(int argc,char** argv){
    assert(argc==2);
    ActiveEarthAtlas=std::make_unique<EarthAtlas>(argv[1]);
    PlanetSurface surface{{{0,-Planet::Radius,0}},5000.};
    for(const auto site:{EarthGeo::Coord{24.,15.},EarthGeo::Coord{-85.,40.},EarthGeo::Coord{45.505,-73.587}}){
        const auto up=EarthGeo::Direction(site.lat,site.lon);
        const auto east=EarthGeo::LongitudeEast(site.lon),north=Cross(east,up);
        const auto base=surface.body.center+up*Planet::Radius;
        const auto ground=surface.RadialContact(base);assert(ground);
        const auto eye=*ground+up*2.;
        const auto keys=surface.Request(eye,surface.fineReach);
        const std::set<GpuTileKey> fine(keys.begin(),keys.end());
        std::vector<WorldPoint> dirs;
        for(double x:{-6000.,-3000.,-100.,.123,100.,3000.,6000.})
            for(double z:{-6000.,-3000.,-100.,.357,100.,3000.,6000.}){
                if(std::hypot(x,z)>6500.)continue;
                auto d=up*Planet::Radius+east*x+north*z;dirs.push_back(d*(1./d.Length()));
            }
        std::vector<unsigned> native(dirs.size()),coarse(dirs.size()),broken(dirs.size());
        const auto sample=[&](std::vector<unsigned>& count,WorldPoint a,WorldPoint b,WorldPoint c){
            // Production moves both meshes radially to the geographic relief.
            a=surface.Warp(a);b=surface.Warp(b);c=surface.Warp(c);
            for(size_t i=0;i<dirs.size();++i)if(Hit(surface.body.center,dirs[i],a,b,c))++count[i];
        };
        for(auto k:fine)surface.Generate(k,[&](WorldPoint a,WorldPoint b,WorldPoint c){sample(native,a,b,c);});
        const double reach=std::ceil(surface.HorizonChord(eye)/surface.Page)*surface.Page+surface.Page;
        surface.Select(eye,reach,1024.,fine,[&](WorldPoint a,WorldPoint b,WorldPoint c){sample(coarse,a,b,c);});
        surface.Select(eye,reach,1024.,{},[&](WorldPoint a,WorldPoint b,WorldPoint c){sample(broken,a,b,c);});
        unsigned duplicate=0;
        for(size_t i=0;i<dirs.size();++i){
            assert(native[i]==1);
            assert(coarse[i]==0);
            if(broken[i])++duplicate;
        }
        assert(duplicate>0);
        std::cout<<site.lat<<","<<site.lon<<": "<<dirs.size()<<" rays, no coarse/native overlap; broken empty mask duplicated "<<duplicate<<" rays\n";
    }
}
