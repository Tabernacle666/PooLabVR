#include "EarthTour.h"
#include <cassert>
#include <cstring>
#include <iostream>
using namespace OASIS;
int main(){
    Planet body;
    EarthFlight flight(1.52);
    flight.SetHalfAngle(std::numbers::pi/4.);
    Tour::Route route;
    Tour::Selection pick;
    WorldPoint head=body.Surface({0,0,0},1.52);
    int count=0;
    for(const auto& group:Tour::groups){
        assert(&pick.Category()==&group&&group.Count()>0&&group.Count()<=9);
        assert(std::strlen(group.title)<=25);
        pick.Step(-1,0); assert(pick.slot==group.Count());
        pick.Step(1,0); assert(!pick.Site());
        for(int j=0;j<group.Count();++j){
            pick.Step(1,0);
            const auto& site=*pick.Site();
            assert(site.widthMetres>0&&std::abs(site.lat)<=90&&std::abs(site.lon)<=180);
            assert(std::strlen(site.title)<=32&&std::strlen(site.region)<=32);
            double p=site.lat*std::numbers::pi/180.,l=site.lon*std::numbers::pi/180.;
            WorldPoint target{std::cos(p)*std::cos(l),std::sin(p),std::cos(p)*std::sin(l)};
            double floor=site.lat*100;
            route.Start(body,head,flight,target,{-std::sin(l),0,std::cos(l)},floor,site.widthMetres);
            assert((route.Advance(body,flight,0.)-head).Length()<1e-6);
            while(route.Moving()){
                head=route.Advance(body,flight,1./72.);
                assert(std::isfinite(head.Length())&&flight.Active()&&!flight.Returning());
            }
            assert((body.Up(head)-target).Length()<1e-10);
            assert(std::abs(body.Altitude(head)-floor-site.widthMetres/2)<1e-6);
            // Exercise the production oblique approach for every catalogue
            // entry on a synthetic, level surface, including below sea level.
            const WorldPoint east{-std::sin(l),0,std::cos(l)};
            const WorldPoint north{-std::sin(p)*std::cos(l),std::cos(p),-std::sin(p)*std::sin(l)};
            const auto view=Tour::Scout(body,flight,target,east,north,floor,site.widthMetres,
                                        [floor](WorldPoint){return floor;});
            route.Start(body,head,flight,target,east,floor,site.widthMetres,floor);
            route.Frame(view,east,north);
            double yaw=0;
            int spoken=0;
            while(route.Moving()){
                const double before=body.Altitude(head);
                head=route.Advance(body,flight,1./72.);
                yaw+=route.YawStep();
                if(route.TakeZoomIn(body.Altitude(head)<before)){
                    assert(body.Altitude(head)<before);
                    ++spoken;
                }
            }
            assert(spoken==1&&!route.TakeZoomIn(true));
            assert(flight.Pitch()>0&&flight.Pitch()<EarthFlight::Nadir);
            assert((east*std::sin(yaw)+north*std::cos(yaw)+view.back).Length()<1e-6);
            const auto ray=body.center+target*(Planet::Radius+floor)-head;
            assert(std::abs(ray.Length()-site.widthMetres/2.)<1e-6);
            assert(std::abs(Tour::Inner(body.Up(head),ray)/ray.Length()+std::sin(flight.Pitch()))<1e-8);
            ++count;
        }
        pick.Step(1,0);assert(!pick.Site());
        route.Start(body,head,flight,{}, {},0.,0.);
        while(route.Moving())head=route.Advance(body,flight,1./72.);
        assert(!route.TakeZoomIn(true));
        assert(std::abs(body.Altitude(head)-flight.Fit())<1e-6);
        pick.Step(0,1);
    }
    assert(!pick.group);
    pick.Step(0,-1);assert(pick.group==int(std::size(Tour::groups))-1);
    head=body.center+WorldPoint{0,Planet::Radius+flight.Fit(),0};
    route.Start(body,head,flight,{0,-1,0},{1,0,0},0,480);
    head=route.Advance(body,flight,EarthFlight::ArrivalSeconds);
    assert(std::abs(head.x-Planet::Radius-flight.Fit())<1e-6);
    route.Start(body,head,flight,{0,0,1},{1,0,0},0,440);
    while(route.Moving())head=route.Advance(body,flight,1./72.);
    assert(std::abs(body.Altitude(head)-220)<1e-6);
    // A new destination during the ascent must start at the current pose.
    route.Start(body,head,flight,{0,1,0},{1,0,0},0,480);
    head=route.Advance(body,flight,EarthFlight::ArrivalSeconds/2);
    route.Start(body,head,flight,{1,0,0},{0,0,1},0,480);
    assert((head-route.Advance(body,flight,0)).Length()<1e-6);
    while(route.Moving())head=route.Advance(body,flight,1./72.);
    assert(std::abs(body.Altitude(head)-240)<1e-6);
    flight.Manipulate(body,head,{},{},{},1./72.,[](WorldPoint){return 0.;});
    flight.ResumeDescent(body.Altitude(head));
    assert(flight.WantsLanding(body.Altitude(head)));
    const WorldPoint up{0,1,0},east{1,0,0},north{0,0,1};
    const auto slope=Tour::Scout(body,flight,up,east,north,0.,480.,
        [](WorldPoint p){return p.x/2.;});
    assert(slope.back.x<0.&&slope.depression<flight.HalfAngle());
    const auto bowl=Tour::Scout(body,flight,up,east,north,0.,480.,
        [](WorldPoint p){return std::hypot(p.x,p.z);});
    assert(bowl.depression>flight.HalfAngle()&&bowl.depression<EarthFlight::Nadir);
    // A new selection before zoom must never announce the discarded place.
    route.Start(body,head,flight,up,east,0,480);
    head=route.Advance(body,flight,EarthFlight::ArrivalSeconds/2);
    assert(!route.TakeZoomIn(true));
    route.Start(body,head,flight,{}, {},0.,0.);
    while(route.Moving()){
        head=route.Advance(body,flight,1./72.);
        assert(!route.TakeZoomIn(true));
    }
    std::cout<<count<<" sites OK\n";
}
