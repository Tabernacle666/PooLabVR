#include "../src/core/FaunaFlight.h"
#include "../src/core/PlanetSurface.h"
#include "../src/core/EarthMaterialCut.h"
#include "../src/core/UrbanPavement.h"
#include <cassert>
#include <iostream>
using namespace OASIS;
using Tour=FaunaFlight;
static WorldPoint cross(WorldPoint a,WorldPoint b){
    return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};
}
static double hit(WorldPoint d,WorldPoint a,WorldPoint b,WorldPoint c){
    const auto e=b-a,f=c-a,h=cross(d,f);
    const auto det=EarthGeo::Dot(e,h);
    if(std::abs(det)<1.e-12)return 1.e9;
    const auto s=a*(-1.),q=cross(s,e);
    const auto u=EarthGeo::Dot(s,h)/det,v=EarthGeo::Dot(d,q)/det,t=EarthGeo::Dot(f,q)/det;
    return u>=-1.e-7&&v>=-1.e-7&&u+v<=1.0000001&&t>0.?t:1.e9;
}
int main(int argc,char** argv){
    assert(argc==2);
    ActiveEarthAtlas=std::make_unique<EarthAtlas>(argv[1]);
    Sweni::visit=FirstPlanetReception=true;Lamar::population=218000;
    const Planet body{{-.156918,.582524271-Planet::Radius,160.481}};
    const PlanetSurface surface{body,5000.};
    double worst=0.;
    unsigned errors=0;
    unsigned visited=0,leg=Tour::Beach;
    for(unsigned i=0;i<Tour::Stops;++i,leg=Tour::Next(leg)){
        const auto p=Tour::Point(leg,body);
        auto g=surface.RadialContact(body.center+p);
        assert(g);
        const auto geo=ActiveEarthAtlas->At(*g-body.center);
        std::cout<<"Stop "<<leg<<" altitude "<<body.Altitude(*g)<<" water "<<geo.Water()<<std::endl;
        if(leg==Tour::Quay){
            assert(Tour::DryDeck(leg,p,geo.height)&&Canada::At(p).height-geo.height>=1.);
        }else assert(!geo.Water()&&!geo.NativeWater());
        assert(Tour::Previous(Tour::Next(leg))==leg);
        assert(Tour::Next(Tour::Previous(leg))==leg);
        assert(Tour::Nearest(*g-body.center,body)==leg);
        if(leg==Tour::Garage||leg==Tour::Boulevard)assert(Pavement::At(*g,body)==Pavement::Bed::Asphalt);
        assert(!(visited&(1u<<Tour::Index(leg))));visited|=1u<<Tour::Index(leg);
        std::cout<<"route "<<leg<<" to "<<Tour::Next(leg)<<" local "<<Tour::Local(leg,body)<<" km "<<
            Planet::Radius*std::acos(EarthGeo::Dot(Tour::Unit(p),Tour::Unit(Tour::Point(Tour::Next(leg),body))))/1000.<<std::endl;
        const auto last=Tour::Course(Tour::count+1,leg,body);
        const auto arrival=Tour::Facing(Tour::Next(leg),body);
        assert((last.up-arrival.up).Length()<1.e-10&&(last.forward-arrival.forward).Length()<1.e-9);
        unsigned water=0,triangles=0;
        auto prior=Tour::Course(0,leg,body);
        for(unsigned j=1;j<=Tour::count;++j){
            assert(Tour::Leg(Tour::Encode(leg,j))==leg);
            const auto f=Tour::Course(j,leg,body);
            assert(EarthGeo::Dot(f.right,prior.right)>.9999);prior=f;
            const auto eye=Tour::Sample(surface,j,leg);
            const auto at=ActiveEarthAtlas->At(eye-body.center);
            const auto ground=surface.RadialContact(eye);assert(ground);
            const bool wet=at.NativeWater();
            const double ref=wet?at.height:body.Altitude(*ground);
            assert(std::abs(body.Altitude(eye)-ref-100.)<.0001);
            water+=wet;
            EarthMaterialCut cut{*ActiveEarthAtlas,body.center,eye,3072.};
            unsigned count=0;
            double closest=1.e9;
            const auto inspect=[&](WorldPoint x,WorldPoint y,WorldPoint z,Pavement::Bed){
                ++count;
                closest=std::min(closest,hit(f.up*(-1.),x-eye,y-eye,z-eye));
            };
            surface.Select(eye,680.,3072.,{},[&](WorldPoint a,WorldPoint b,WorldPoint c){
                cut.Visit(surface.Warp(a),surface.Warp(b),surface.Warp(c),[&](WorldPoint x,WorldPoint y,WorldPoint z){
                    if(!Pavement::Partition(body,x,y,z,inspect))inspect(x,y,z,Pavement::Bed::Native);
                });
            });
            assert(count>0&&count<1000000);triangles+=count;
            // MarineComposite supplies the moving surface above the seabed.
            // Check the visible dry relief independently of the flight sampler.
            if(!at.Water())worst=std::max(worst,std::abs(closest-Tour::height));
            if(!at.Water()&&std::abs(closest-Tour::height)>=1.){
                const auto c=EarthGeo::Geographic(eye-body.center);
                std::cerr.precision(10);
                std::cerr<<"leg "<<leg<<" station "<<j<<" lat "<<c.lat<<" lon "<<c.lon
                         <<" centre ray "<<closest<<" m, physical "<<body.Altitude(eye)-ref<<" m\n";
                ++errors;
            }
        }
        std::cout<<"water views "<<water<<" triangles "<<triangles<<std::endl;
    }
    assert(leg==Tour::Beach&&visited==(1u<<Tour::Stops)-1);
    std::cout<<errors<<" dry centre rays outside the flight tolerance, worst "<<worst<<" m"<<std::endl;
    return errors?1:0;
}
