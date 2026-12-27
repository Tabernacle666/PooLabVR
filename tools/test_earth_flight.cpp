#include "EarthFlight.h"
#include "PlanetSurface.h"
#include <cassert>
#include <iostream>

using namespace OASIS;

// Apply the same row-vector rotations as SolarPassage in the local level
// frame. -Y points to the centre at every site, including the poles.
static void CheckFraming(){
    const auto yaw=[](WorldPoint v,double a){
        return WorldPoint{v.x*std::cos(a)+v.z*std::sin(a),v.y,v.z*std::cos(a)-v.x*std::sin(a)};
    };
    const auto tilt=[](WorldPoint v,double a){
        return WorldPoint{v.x,v.y*std::cos(a)-v.z*std::sin(a),v.z*std::cos(a)+v.y*std::sin(a)};
    };
    const Planet body{};
    constexpr WorldPoint down{0,-1,0},forward{0,0,1};
    constexpr double rad=std::numbers::pi/180.;
    double worst=0.;
    for(double start:{-179.,0.,47.,179.})for(double finish:{-179.,-54.,0.,72.,179.})
    for(double pitch:{-25.,0.,16.}){
        EarthFlight flight(1.52);
        flight.SetHalfAngle(45.*rad);
        flight.CenterOn(yaw(forward,start*rad));
        flight.Travel(300.,0,-1.,1.,1.,1./72.);
        double rig=0.;
        const auto view=[&](WorldPoint ray){
            return yaw(tilt(yaw(ray,-flight.Heading()),flight.ViewPitch()),flight.Heading()+rig);
        };
        const auto arrival=yaw(tilt(forward,pitch*rad),finish*rad);
        for(double h:{1000.,20000.,500000.,flight.Fit()+1.}){
            const double before=flight.Pitch();
            flight.AfterTravel(body,{0,h,0},h,.25);
            rig+=flight.FrameAscent(arrival,before);
            // Changing tracking yaw cannot roll the transported tangent.
            assert((yaw(forward,flight.Heading()+rig)-yaw(forward,start*rad)).Length()<1.e-6);
        }
        assert(flight.Active()&&flight.TurnGain()<1.e-6);
        const auto error=(view(arrival)-down).Length();
        assert(error<1.e-6);
        worst=std::max(worst,error);
        // A real head turn after arrival remains visible. Manual recenter
        // brings the same destination back into view without spinning it.
        const auto left=yaw(arrival,-30.*rad);
        assert((view(left)-down).Length()>.4);
        rig+=flight.CenterOn(left);
        assert((view(left)-down).Length()<1.e-6);
        assert((yaw(forward,flight.Heading()+rig)-yaw(forward,start*rad)).Length()<1.e-6);
    }
    std::cout<<"60 orbital poses, max centre error (unit ray)="<<worst<<"\n";
}

int main(int argc,char** argv){
    CheckFraming();
    assert(argc==2);
    ActiveEarthAtlas=std::make_unique<EarthAtlas>(argv[1]);
    PlanetSurface surface{};
    auto& body=surface.body;
    body.center={510.,-Planet::Radius+17.,-355.};
    const auto ground=[&](WorldPoint p){return body.Altitude(surface.RadialContact(p).value());};
    for(double height:{-1.,0.,150.,200.}){
        assert(EarthFlight::Speed(height,0,1)==10./3.6);
        assert(EarthFlight::Speed(height,1,1)==100./3.6);
    }
    assert(EarthFlight::Speed(210,0,1)>EarthFlight::Speed(210,0,.5));
    for(double h:{220.,1000.,5000.,1.e6,3.e6})
        assert(std::abs((EarthFlight::Speed(h,0,1)-10./3.6)/h-1.7)<1.e-9);

    struct Eye {double angleLeft,angleRight,angleUp,angleDown;};
    Eye eyes[]={{-.92,.9,.85,-.82},{-.91,.93,.84,-std::numbers::pi/4}};
    EarthFlight f(1.52);
    f.SetFov(eyes,1);
    assert(!f.Fit());
    f.SetFov(eyes,2);
    const auto fit=f.Fit();
    assert(std::abs(std::tan(std::asin(Planet::Radius/(Planet::Radius+fit)))-.90)<1.e-9);
    assert(fit>f.Exit());
    const auto spawn=surface.RadialContact(body.center+WorldPoint{0,Planet::Radius,0}).value();
    auto start=f;
    const auto globe=start.OpenGlobe(body,spawn);
    assert(start.Active()&&start.Pitch()==EarthFlight::Nadir);
    assert(std::abs(body.Altitude(globe)-fit)<1.e-7);
    auto p=spawn+body.Up(spawn)*1.52;
    constexpr double dt=1./72;
    assert(!f.Travel(1.52,0,1.,0,0,dt).radial);
    const auto reverse=f.Travel(1.52,0,-1.,0,0,dt);
    assert(reverse.radial&&reverse.forward<0.);
    assert(f.Travel(1.52,0,-1.,0,1.,dt).forward==reverse.forward);
    assert(f.Travel(1.52,0,1.,0,1.,dt).forward==0.);
    double pitch=0.;
    int frames=0;
    while(!f.Active()){
        const double h=body.Altitude(p)-ground(p);
        const auto motion=f.Travel(h,0,-1.,1.,1.,dt);
        assert(motion.radial&&motion.forward<0.&&motion.side==0.);
        const WorldPoint gaze=frames%2?WorldPoint{0,0,1}:WorldPoint{0,1,0};
        p=p+motion.Displacement(body.Up(p),gaze,{1,0,0});
        assert((body.Up(spawn)-body.Up(p)).Length()<1.e-10);
        p=f.AfterTravel(body,p,body.Altitude(p)-ground(p),dt);
        assert(f.Pitch()>=pitch);
        if(h>200.&&h<5000.)assert(f.Pitch()>0.&&f.Pitch()<EarthFlight::Nadir);
        pitch=f.Pitch();
        ++frames;assert(frames<1200);
    }
    assert(std::abs(body.Altitude(p)-fit)<1.e-7&&pitch==EarthFlight::Nadir);
    f.SetHalfAngle(.65);
    assert(f.Fit()==fit);
    EarthFlight::Hands hands{{{{-.2,0,.5},1.,true},{{.2,0,.5},1.,true}}};
    auto right=WorldPoint{1,0,0},north=WorldPoint{0,0,1};
    const auto run=[&](int count=1){
        for(int i=0;i<count;++i)p=f.Manipulate(body,p,right,north,hands,dt,ground);
    };
    const auto stop=p;
    assert(f.Travel(fit,0,-1.,1.,1.,dt).forward==0.);
    run(50);
    hands[0].pressure=0.;run();hands[0].pressure=1.;run();
    hands[0].position.y+=.2;run();
    assert((p-stop).Length()==0.);
    hands[0].pressure=hands[1].pressure=0.;run();
    hands[0].pressure=.275;run();
    assert(std::abs(f.Reach(0)-.5)<1.e-8&&(p-stop).Length()==0.);
    hands[0].pressure=.6;run(20);
    hands[0].pressure=.42;
    hands[0].position.x+=.05;run();
    assert(std::abs(body.Up(p).x+std::sin(.30*.975))<1.e-9);
    auto still=p;run(72);assert((still-p).Length()<1.e-5);
    hands[0].pressure=0.;run(20);
    assert(f.Active()&&std::abs(body.Altitude(p)-fit*.975)<1.e-6);
    hands[1].pressure=1.;run(15);
    hands[1].tracked=false;run();still=p;
    hands[1].position.y-=.7;hands[1].tracked=true;run(20);
    assert((p-still).Length()==0.);
    hands[1].pressure=0.;run();
    hands[1].pressure=1.;run(16);
    const auto before=body.Up(p);
    hands[0].pressure=1.;run(16);
    assert((body.Up(p)-before).Length()<1.e-10);
    const auto grabbed=body.Altitude(p);
    assert(std::abs(grabbed-fit*.975*.91)<1.e-5);
    for(auto& hand:hands){hand.position.z-=.09;hand.position.y+=.06;}
    run();
    assert(body.Up(p).z<0.);
    const auto pulled=body.Altitude(p);
    assert(std::abs(pulled-grabbed*std::exp(-2.88))<1.e-5);
    hands[0].pressure=0.;run(10);
    assert(std::abs(body.Altitude(p)-pulled)<1.e-5);
    hands[1].pressure=0.;run(16);
    assert(f.Active()&&std::abs(body.Altitude(p)-pulled)<1.e-5);
    hands[0].pressure=hands[1].pressure=1.;run(20);
    assert(std::abs(body.Altitude(p)-pulled)<1.e-5);
    for(auto& hand:hands)hand.position.z+=.02;
    run();
    assert(body.Altitude(p)>pulled);
    const auto fixed=body.Up(p),previousAxis=f.GripAxis();
    hands[0].position.y-=.1;hands[1].position.y+=.1;
    run();
    assert(f.Twist()>0.&&f.GripAxis().y>previousAxis.y&&(body.Up(p)-fixed).Length()<1.e-8);
    run();assert(f.Twist()==0.);
    hands[0].pressure=hands[1].pressure=0.;run();
    f.ResumeDescent(body.Altitude(p)-ground(p));
    assert(!f.Active());
    static_assert(EarthFlight::ArrivalHeight==50000.);
    const auto selected=body.Up(p);
    int descent=0;
    while(body.Altitude(p)-ground(p)>1.52001){
        const double h=body.Altitude(p)-ground(p);
        const auto motion=f.Travel(h,0,1.,1.,1.,dt);
        assert(motion.radial&&motion.forward>0.);
        p=p+motion.Displacement(body.Up(p),{0,0,1},{1,0,0});
        p=f.AfterTravel(body,p,body.Altitude(p)-ground(p),dt);
        ++descent;assert(descent<1200);
    }
    assert(f.Pitch()<1.e-6&&(body.Up(p)-selected).Length()<1.e-10);
    assert(std::abs(body.Altitude(p)-ground(p)-1.52)<1.e-5);
    assert(!f.Travel(1.52,0,0,0,0,dt).radial);
    f.Reset();assert(!f.Active()&&f.Fit()==fit);
    // Same reverse input over elevated terrain and both geographic poles.
    // Inject opposite head directions. Neither should change the chosen site.
    for(const auto site:{EarthGeo::Direction(90.,0.),EarthGeo::Direction(-90.,0.),
                        EarthGeo::Direction(-25.35,131.03),EarthGeo::Direction(27.99,86.93)}){
        const auto g=surface.RadialContact(body.center+site*Planet::Radius).value();
        for(double h:{1.52,150.,200.,1000.,100000.}){
            auto eye=g+site*h;
            const auto off=f.Travel(h,0.,-1.,1.,0.,dt).Displacement(body.Up(eye),site,right);
            const auto on=f.Travel(h,0.,-1.,1.,1.,dt).Displacement(body.Up(eye),site*(-1.),right);
            assert((on-site*on.Length()).Length()<1.e-8);
            assert(h<=200.?(on-off).Length()==0.:on.Length()>off.Length());
        }
        f.Reset();
    }
    for(double degrees:{80.,90.,100.}){
        const auto a=degrees*std::numbers::pi/360.;
        f.SetHalfAngle(a);
        assert(std::abs(std::tan(std::asin(Planet::Radius/(Planet::Radius+f.Fit())))/std::tan(a)-.90)<1.e-8);
    }
    std::cout<<"fit="<<fit/1000.<<" km pull="<<pulled/1000.<<" km at 72 steps/s ascent="
             <<frames*dt<<" s descent="<<descent*dt<<" s\n";
}
