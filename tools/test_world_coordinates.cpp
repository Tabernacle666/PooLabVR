#include "../src/core/WorldCoordinates.h"
#include <cassert>
#include <map>
using namespace OASIS;
int main(){
    std::map<GpuTileKey,int> pages;
    for(double y:{-10.01,-10.,0.,10.})++pages[GpuTileKey::At({-1.,y,0.},10.,66)];
    assert(pages.size()==4);
    for(const auto& [key,n]:pages){
        assert(n==1&&key.x==-1&&key.layer==66);
        assert(GpuTileKey::At(key.Center(10.),10.,66)==key);
    }
    for(int64_t i=-33;i<=33;++i){
        const GpuTileKey k{i,-i,66,i-1};
        const auto group=k.Cohort(16);
        assert(GpuTileKey::At(k.Center(10.),160.,66)==group);
        const auto p=k.Center(10.),b=group.Center(160.);
        const auto local=RelativeTo(p,b);
        assert(b.x+local.x==p.x&&b.y+local.y==p.y&&b.z+local.z==p.z);
    }
    const Planet planet;
    for(double x:{0.,.001,4550.,7000.,100000.}){
        const WorldPoint p{x,planet.TangentHeight(x,-x),-x};
        assert(std::abs((p-planet.center).Length()-Planet::Radius)<1.e-8);
    }
    assert(std::abs(planet.TangentHeight(4550,4550)+3.25)<.01);
    const auto bottom=planet.Surface({0,-13000000,0});
    assert(bottom.y==-2*Planet::Radius&&planet.Up(bottom).y==-1);
    WorldFrame frame{bottom,{0,bottom.y+20.,0}};
    const auto p=bottom+WorldPoint{0,.001,0};
    assert(std::abs(frame.Render(p).y-.001)<1.e-8);
    assert(std::abs((frame.Trace(p).y-frame.RayOrigin().y)-frame.Render(p).y)<2.e-6);
}
