// CPU coverage check with real atlas displacement and no background globe.
#include "../src/core/PlanetSurface.h"
#include <cassert>
#include <iostream>
using namespace OASIS;
static WorldPoint Cross(WorldPoint a,WorldPoint b){
    return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};
}
struct Sample { WorldPoint dir; bool local{},outer{}; };
int main(int argc,char** argv){
    assert(argc==2);
    ActiveEarthAtlas=std::make_unique<EarthAtlas>(argv[1]);
    const PlanetSurface planet{{},5000.,1000.};
    constexpr double focal=1600.,errorPx=1.1;
    for(auto site:{EarthGeo::Coord{45.505,-73.587},EarthGeo::Coord{24.,15.},EarthGeo::Coord{-85.,40.}}){
        const auto up=EarthGeo::Direction(site.lat,site.lon),east=EarthGeo::LongitudeEast(site.lon);
        const auto north=Cross(east,up);
        const auto floor=planet.RadialContact(planet.body.center+up*Planet::Radius).value();
        for(double h:{1000.,5000.,100000.,400000.,36000000.,384400000.}){
            const auto eye=floor+up*h;
            const auto radius=(eye-planet.body.center).Length();
            const auto keys=planet.Request(eye,planet.fineReach);
            const auto chord=planet.HorizonChord(eye);
            const auto reach=std::ceil(chord/planet.Page)*planet.Page+planet.Page;
            std::vector<Sample> rays;
            // Aim at the central region and four rings of the visible cap.
            rays.push_back({up*(-1.)});
            for(double fraction:{.1,.4,.7,.9})for(int i=0;i<16;++i){
                const double a=(i+.27)*2.*std::numbers::pi/16.;
                const double angle=fraction*std::acos(Planet::Radius/radius);
                const auto axis=up*std::cos(angle)+(east*std::cos(a)+north*std::sin(a))*std::sin(angle);
                const auto d=planet.body.center+axis*Planet::Radius-eye;
                rays.push_back({d*(1./d.Length())});
            }
            double maxSag=0.;
            auto test=[&](WorldPoint a,WorldPoint b,WorldPoint c,bool local){
                const auto mid=(a+b+c)*(1./3.);
                maxSag=std::max(maxSag,-planet.body.Altitude(mid)*focal/(mid-eye).Length());
                a=planet.Warp(a);b=planet.Warp(b);c=planet.Warp(c);
                const auto u=b-a,v=c-a,d=eye-a,w=Cross(d,u);
                for(auto& s:rays){
                    auto& hit=local?s.local:s.outer;
                    if(hit)continue;
                    const auto q=Cross(s.dir,v);
                    const auto det=EarthGeo::Dot(u,q);
                    if(std::abs(det)<1.e-12)continue;
                    const auto x=EarthGeo::Dot(d,q)/det,y=EarthGeo::Dot(s.dir,w)/det;
                    hit=x>=-1.e-8&&y>=-1.e-8&&x+y<=1.+1.e-8&&EarthGeo::Dot(v,w)/det>0.;
                }
            };
            for(auto key:keys)planet.Generate(key,[&](auto a,auto b,auto c){test(a,b,c,true);});
            planet.Select(eye,reach,std::ceil(focal/errorPx/64.)*64.,{keys.begin(),keys.end()},
                [&](auto a,auto b,auto c){test(a,b,c,false);});
            unsigned nearHits=0,allHits=0;
            const double rim=focal*Planet::Radius/std::sqrt(radius*radius-Planet::Radius*Planet::Radius);
            double inset=0.;
            for(auto s:rays){
                nearHits+=s.local;allHits+=s.local||s.outer;
                // An inscribed polygon can end just inside the analytic
                // silhouette. Count every miss and measure its screen offset.
                if(!s.local&&!s.outer){
                    const auto projected=focal*Cross(s.dir,up).Length()/(-EarthGeo::Dot(s.dir,up));
                    inset=std::max(inset,rim-projected);
                }
            }
            std::cout<<site.lat<<" h="<<h<<" local="<<nearHits<<" total="<<allHits<<"/"<<rays.size()
                     <<" rim_miss_px="<<inset<<" curvature_px="<<maxSag<<std::endl;
            assert(nearHits<allHits&&inset<=errorPx);
            assert(maxSag<=errorPx);
        }
    }
}
