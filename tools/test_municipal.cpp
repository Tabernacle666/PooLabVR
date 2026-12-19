// g++ -std=c++20 -O2 tools/test_municipal.cpp src/app/VehicleEngineDsp.cpp -o municipal
#include "../src/app/MunicipalDynamics.h"
#include "../src/app/VehicleEngineDsp.h"
#include <cassert>
#include <iostream>
using namespace OASIS;
using namespace OASIS::VehicleLab;
int main(int argc,char** argv){
    assert(argc==2);
    Coop::Player a,b;
    assert(Coop::VehicleCount==4);
    assert(a.Board({5.,8.,4.,.9},1.8,{})&&a.vehicle==Coop::MunicipalSlot);
    assert(!b.Board({5.,8.,4.,.4},1.8,a.vehicle));
    a.vehicle.reset();
    assert(b.Board({5.,8.,4.,.4},1.8,a.vehicle)&&b.vehicle==Coop::MunicipalSlot);
    assert(a.Board({5.,8.,4.,.7},1.8,{})); // J2 absent in Solo
    b.Rejoin(a);assert(b.vehicle==0u&&a.vehicle==Coop::MunicipalSlot);
    Coop::Command input{};
    input.lookX=.85f;
    auto view=a.ViewCommand(input);
    assert(view.lookX==0&&MunicipalCommand::Pad(input).rx>.8);
    input.toggleLook=true;
    view=a.ViewCommand(input);
    assert(view.lookX>.8&&MunicipalCommand::Pad(input).rx==0);
    assert(!b.municipalLook);
    input={};input.lift=true;
    a.ViewCommand(input);
    assert(!a.municipalLook&&MunicipalCommand::Pad(input).seat);
    Playfield::enabled=true;
    ActiveEarthAtlas=std::make_unique<EarthAtlas>(argv[1]);
    PlanetSurface surface{{{0,-Planet::Radius,0}}};
    EarthSoilAdmission earth(*ActiveEarthAtlas,surface);
    earth.OpenYard();
    auto r=earth.Acquire(*surface.RadialContact(surface.body.center+Yard::Point(6.,-26.)));
    assert(r&&r->patch.HandlingYard());
    auto& p=r->patch;
    std::cout<<"pit "<<p.SurfaceDelta(p.Key({70,33.4}))<<" gravel "<<p.SurfaceDelta(p.Key({70,48}))<<std::endl;
    assert(p.SurfaceDelta(p.Key({70,33.4}))< -1.64&&p.SurfaceDelta(p.Key({70,48}))>3.55);
    MunicipalDynamics d;
    using Cmd=MunicipalCommand;
    auto run=[&](Cmd c,int n){for(int i=0;i<n;++i)d.Step(*r,c,1./120.);};
    d.height=r->soil.Height({70.,38.});
    run({},30);
    const double start=p.EditedVolumeDelta();
    d.Buttons(MunicipalCommand::Pad(input));run({.forward=1},230);
    assert(d.legs==1&&d.seat==1&&d.z==38);
    run({.ly=-1,.ry=1,.forward=1},610);
    std::cout<<"depth "<<-d.Teeth().h<<" loaded "<<d.rear.volume<<" m3, impulses "<<d.strike<<std::endl;
    assert(d.z==38&&d.rear.volume>.01&&d.rear.volume<=.20001);
    assert(std::abs(p.EditedVolumeDelta()+d.rear.volume-start)<1.e-6);
    assert(d.strike>=1&&d.strike<=2);
    const auto hits=d.strike;
    run({.ly=-1,.ry=1},25);
    assert(d.strike==hits);
    MunicipalDynamics envelope;
    envelope.boom=-47;envelope.stick=90;envelope.curl=-36;
    assert(std::abs(-envelope.Teeth().h-4.35)<.015);
    assert(envelope.LiftLimit()==2495.);
    std::cout<<"reach "<<-envelope.Teeth().h<<" m"<<std::endl;
    run({.lx=.7,.ry=-1},310);
    run({.rx=1},200);
    assert(d.rear.volume==0&&std::abs(p.EditedVolumeDelta()-start)<1.e-6);
    d.Buttons({.seat=true});run({},620);
    assert(d.legs==0&&d.seat==0);
    d.Buttons({.ly=1,.coupler=true});d.Buttons({.ly=-1,.coupler=true});
    assert(d.blade&&d.box);
    d.Buttons({.seat=true});assert(!d.flipped);
    // Exercise both cutting edges on actual stock columns.
    auto saved=d;d.x+=7;d.height=r->Ground({d.x,d.z});
    for(bool grader:{false,true}){
        const auto tip=grader?MunicipalDynamics::Point{0,-2.39,.1}:d.Edge();
        const double width=grader?2.21:2.50;
        auto sample=d.Chart(tip);auto key=p.Key(sample);
        const double y=d.Y(tip)-r->Ground(sample)+.08;
        p.Deposit(key,{y,Matter::BedHistory(Matter::Bed::Gravel)});
        const auto before=p.EditedVolumeDelta();
        d.speed=.5;
        d.Cut(*r,tip,width,0,.05,.01,nullptr,grader,false);
        std::cout<<"blade "<<grader<<" "<<y<<" remaining "<<p.Read(key).thicknessM<<" delta "<<p.EditedVolumeDelta()-before<<std::endl;
        assert(p.Read(key).thicknessM<y&&std::abs(p.EditedVolumeDelta()-before)<1.e-6);
        d.speed=0.;
        p.Extract(key,10.);
        sample.y+=.29;p.Extract(p.Key(sample),10.);
        assert(std::abs(p.EditedVolumeDelta()-start)<1.e-6);
    }
    d=saved;
    d.Buttons({.ly=1,.coupler=true});d.Buttons({.ly=-1,.coupler=true});
    for(unsigned i=1;i<=3;++i){
        Coop::Command key{};key.differential=i;
        d.Buttons(MunicipalCommand::Pad(key));
    }
    assert(d.lock[0]&&d.lock[1]&&d.lock[2]);
    assert(d.Differential(100,300,true)==400&&d.Differential(100,300,false)==200);
    run({.forward=.64},250);
    std::cout<<"travel "<<d.z-38<<" front "<<d.front.volume<<" m3 "<<d.front.mass<<" kg"<<std::endl;
    assert(d.front.volume>0&&d.front.volume<=.89001&&d.front.mass<2495.);
    assert(std::abs(d.front.volume*Matter::Gravel.bulkDensityKgM3-d.front.mass)<.001);
    d.Buttons({.ly=1,.coupler=true});assert(!d.blade);
    assert(std::abs(p.EditedVolumeDelta()+d.front.volume-start)<1.e-6);
    run({.ry=-1},375);run({.rx=1},290);
    assert(d.front.volume==0&&std::abs(p.EditedVolumeDelta()-start)<1.e-6);
    VehicleEngineDsp voice(EngineProfile(EngineModel::Turbo3900));
    std::array<float,48000> buf{};
    for(float load:{.05f,.95f}){
        voice.Render(buf,{800+load*1400,load,load,1,false,0,load});
        double e=0;for(float s:buf){assert(std::isfinite(s));e+=s*s;}
        std::cout<<"rms "<<sqrt(e/buf.size())<<"\n";assert(e>.05);
    }
}
