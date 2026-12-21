#include "../src/core/PlanetSurface.h"
#include <cassert>
#include <set>
#include <cstdio>
using namespace OASIS;
int main(){
    PlanetSurface surface{{},5000};
    const auto center=surface.body.center;
    for(double x:{5000.,5000.1,7000.,11000.,23000.,-7200.})
        for(double z:{-2.,0.,183.5,7777.}){
            const auto y=surface.ContactHeight({x,0,z});
            assert(y&&std::abs(*y-surface.body.TangentHeight(x,z))<.001);
        }
    for(auto direction:{WorldPoint{0,1,0},WorldPoint{1,0,0},WorldPoint{0,-1,0},WorldPoint{1,1,1}}){
        auto viewer=surface.body.Surface(center+direction);
        auto keys=surface.Request(viewer,PlanetSurface::Stock);
        assert(!keys.empty());
        std::set<GpuTileKey> unique;
        unsigned count=0;
        for(auto k:keys){
            assert(unique.insert(k).second);
            surface.Generate(k,[&](WorldPoint a,WorldPoint b,WorldPoint c){
                for(auto p:{a,b,c})assert(std::abs((p-center).Length()-Planet::Radius)<1e-6);
                auto u=b-a,v=c-a,n=surface.body.Up(a);
                assert((u.y*v.z-u.z*v.y)*n.x+(u.z*v.x-u.x*v.z)*n.y+(u.x*v.y-u.y*v.x)*n.z>0);
                ++count;
            });
        }
        assert(count>0);
        std::printf("%zu pages, %u triangles\n",keys.size(),count);
    }
}
