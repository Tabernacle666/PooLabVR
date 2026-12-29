#include "LeanWorld.h"
#include "EarthTour.h"
#include <cassert>
#include <iostream>

int main(int argc,char** argv){
    using namespace OASIS;
    if(argc!=2)return 1;
    auto& s=Lean::state;
    {
        LeanWorld maps(argv[1]);
        const auto until=std::chrono::steady_clock::now()+std::chrono::seconds(10);
        while(s.catalog.load()->size()<4&&std::chrono::steady_clock::now()<until)std::this_thread::yield();
        assert(!s.errors&&s.catalog.load()->size()==4);
        auto select=[&](int step){
            s.Cycle(step);
            const bool ok=s.Activate(s.wanted.load());
            assert(ok);
            return s.reach.load();
        };
        assert(!select(1));
        const auto* test=select(1);
        assert(test&&!test->observed&&!s.cables);
        const auto& h=*test->hydro;
        auto centre=h.At(h.up,false);
        assert(centre&&centre->water&&centre->height>150&&centre->height<170);
        assert(!h.At(EarthGeo::Direction(0,0),false));
        assert(!h.At(h.up*(-1),false));
        const auto* ref=select(1);
        assert(ref&&ref->hydro==&h&&ref->observed&&test->world==ref->world);
        bool different=false;
        for(unsigned i=0;i<h.faces.size();++i){
            auto face=h.faces[i];
            const auto a=h.nodes[face.a],b=h.nodes[face.b],c=h.nodes[face.c];
            const double x=(double(a.x)+b.x+c.x)/3.,y=(double(a.y)+b.y+c.y)/3.;
            auto dir=EarthGeo::Direction(h.lat+y/(Planet::Radius*EarthGeo::Rad),
                h.lon+x/(Planet::Radius*EarthGeo::Rad*h.cosine));
            auto sample=h.At(dir,false),truth=h.At(dir,true);
            assert(sample&&truth&&sample->water==(i<h.water));
            assert(std::abs(sample->height-(double(a.prediction)+b.prediction+c.prediction)/3.)<.001);
            if(i<h.water)assert(std::abs(truth->height-sample->height)<.001);
            if(std::abs(truth->height-sample->height)>1)different=true;
        }
        assert(different);
        Planet body;
        EarthFlight flight(1.65);
        flight.SetHalfAngle(.7);
        const auto head=flight.OpenGlobe(body,body.center+EarthGeo::Direction(23.44,0)*Planet::Radius);
        Tour::Route route;
        route.Start(body,head,flight,h.up,EarthGeo::LongitudeEast(h.lon),centre->height,h.diameter);
        auto pos=head;
        while(route.Moving())pos=route.Advance(body,flight,1./72.);
        assert((body.Up(pos)-h.up).Length()<1.e-9&&flight.Active());
        EarthFlight::Hands hands{};
        auto move=[&](){
            pos=flight.Manipulate(body,pos,{1,0,0},{0,0,1},hands,1./72.,
                                 [&](WorldPoint){return centre->height;},true);
        };
        move();
        for(auto& hand:hands){hand.pressure=1;hand.tracked=true;}
        move();move();
        assert(flight.HoldingGlobe()&&!flight.Returning());
        assert(select(-1)==test&&select(1)==ref&&!select(1)&&s.active==0);
        std::cout<<h.nodes.size()<<" vertices, "<<h.faces.size()<<" triangles, both surfaces and orbit OK\n";
    }
    assert(!s.reach&&!s.enabled);
}
