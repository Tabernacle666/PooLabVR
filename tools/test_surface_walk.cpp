#include "../src/core/PlanetSurface.h"
#include <cassert>
#include <cstdio>
using namespace OASIS;
int main(){
    const PlanetSurface surface{{},5000};
    const auto center=surface.body.center;
    constexpr double height=1.52;
    for(auto dir:{WorldPoint{0,1,0},WorldPoint{1,0,0},WorldPoint{0,-1,0},WorldPoint{1,1,1},WorldPoint{0,0,-1}}){
        auto p=surface.body.Surface(center+dir,12.);
        SurfaceWalk walk;
        for(int i=0;i<180;++i)p=walk.Move(surface,p,1./72.,height);
        assert(walk.grounded&&walk.fallSpeed==0.);
        const auto start=p;
        const auto tangent=dir.x==0.?WorldPoint{1,0,0}:WorldPoint{0,0,1};
        for(int i=0;i<7200;++i){
            const auto u=surface.body.Up(p);
            const auto along=tangent-u*(u.x*tangent.x+u.z*tangent.z);
            p=walk.Move(surface,p+along*(.1/along.Length()),1./72.,height);
            assert(walk.grounded);
            assert(std::abs((p-center).Length()-Planet::Radius-height)<.001);
        }
        assert(std::abs((p-start).Length()-720.)<.001);
        std::printf("walk %.6f metres\n",(p-start).Length());
    }
}
