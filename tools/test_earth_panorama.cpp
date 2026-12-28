#include "EarthPanorama.h"
#include <cassert>
#include <iostream>
#include <chrono>
using namespace OASIS;
int main(int argc,char** argv){
    assert(argc==2);
    const std::filesystem::path root=argv[1];
    ActiveEarthAtlas=std::make_unique<EarthAtlas>(root);
    const auto& atlas=*ActiveEarthAtlas;
    EarthWorld50 global;uint64_t fingerprint=0;double peak=0.;
    global.Load(root,fingerprint,peak);
    std::ifstream in(root/"visits.bin",std::ios::binary);
    auto get=[&](auto& v){in.read(reinterpret_cast<char*>(&v),sizeof(v));assert(in);};
    char magic[8];get(magic);
    uint32_t charts;get(charts);
    size_t checks=0,sites=0;
    for(unsigned id=0;id<charts;++id){
        uint32_t w,h;get(w);get(h);
        double west,south,east,north;get(west);get(south);get(east);get(north);
        in.seekg(std::streamoff(w)*h*3,std::ios::cur);
        auto edge=[&](double lat,double lon){
            const EarthGeo::Coord c{lat,lon};
            const auto a=atlas.At(c),b=atlas.BaseAt(c);
            const auto g=global.At(lat,lon,1./60.);
            assert(a.height==std::lerp(b.height,g.height,g.weight));
            assert(a.proceduralWeight==1.f-g.weight);
            if(g.weight<1.f)assert(a.Bed()==b.Bed()&&a.biome==b.biome);
            ++checks;
        };
        for(unsigned i=0;i<=w;++i){
            const auto x=std::lerp(west,east,double(i)/w);
            edge(north,x);edge(south,x);
            edge(std::nextafter(north,south),x);edge(std::nextafter(south,north),x);
        }
        for(unsigned i=0;i<=h;++i){
            const auto y=std::lerp(south,north,double(i)/h);
            edge(y,west);edge(y,east);
            edge(y,std::nextafter(west,east));edge(y,std::nextafter(east,west));
        }
    }
    PlanetSurface s{{},5000.};
    const auto floor=[&](WorldPoint q){
        const auto contact=s.RadialContact(q);
        assert(contact);return s.body.Altitude(*contact);
    };
    auto start=std::chrono::steady_clock::now();
    for(auto stop:Tour::Itinerary()){
        const auto& site=Tour::At(stop);
        auto subject=atlas.At(EarthGeo::Coord{site.lat,site.lon});
        assert(subject.proceduralWeight==0.f);
        for(double half:{std::atan(2./3.),std::numbers::pi/4.}){
            EarthFlight flight(1.52);flight.SetHalfAngle(half);
            auto view=Tour::Panorama(s.body,flight,site,floor);
            assert(view.pitch==0.&&std::abs(Tour::Inner(view.forward,view.up))<1e-7);
            const auto ground=floor(s.body.center+view.up*Planet::Radius);
            assert(view.altitude-ground>=flight.EyeHeight()-1.e-6);
            Tour::Route route;
            auto head=s.body.center+WorldPoint{0,Planet::Radius+flight.Fit(),0};
            route.Start(s.body,head,flight,view.up,EarthGeo::LongitudeEast(site.lon),ground,site.widthMetres);
            route.Restore(view.forward,0.,view.altitude-ground,{1,0,0},{0,0,1});
            double yaw=0.;
            while(route.Moving()){
                head=route.Advance(s.body,flight,1./72.);
                yaw+=route.YawStep();
            }
            assert((s.body.Up(head)-view.up).Length()<1.e-9&&flight.Pitch()==0.);
            const WorldPoint initial{std::sin(yaw),0,std::cos(yaw)};
            const auto transported=initial-(WorldPoint{0,1,0}+view.up)*(Tour::Inner(initial,view.up)/(1.+view.up.y));
            assert((transported-view.forward).Length()<1.e-7);
        }
        ++sites;
    }
    std::cout<<"charts="<<charts<<" edge_checks="<<checks<<" sites="<<sites<<" FOVs=2 ms="
             <<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()<<std::endl;
}
