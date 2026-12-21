// g++ -std=c++20 -O1 tools/test_municipal_contacts.cpp -o contacts && ./contacts <earth directory>
#include "../src/app/MunicipalDynamics.h"
#include "../src/app/HandlingShovel.h"
#include "../src/app/EarthSoilMesh.h"
#include "../src/app/OceanGeography.h"
#include <cassert>
#include <iostream>

using namespace OASIS;
using namespace OASIS::VehicleLab;
int main(int argc,char** argv){
    assert(argc==2);
    ActiveEarthAtlas=std::make_unique<EarthAtlas>(argv[1]);
    PlanetSurface surface{{{0,-Planet::Radius,0}}};
    EarthSoilAdmission earth(*ActiveEarthAtlas,surface);
    OASIS::Canada::laboratoryFixture=true;earth.OpenYard();
    auto r=earth.Acquire(*surface.RadialContact(surface.body.center+Yard::Point(6.,-26.)));
    auto& p=r->patch;
    auto tick=[&]{earth.Tick(1./72);earth.SnapshotChanges();};
    auto run=[&](MunicipalDynamics& d,int frames,MunicipalCommand c={}){
        for(int j=0;j<frames;++j){
            for(int i=0;i<2;++i)d.Step(*r,c,1./144,&earth);
            tick();
        }
    };
    // A lip buried beyond the former 44 cm rejection must engage the bank.
    for(double depth:{.49,.80}){
        const Matter::Tangent2 q{68.5+depth*3.,46.};
        const auto w=r->Position(q,r->soil.Height(q)-depth);
        const auto start=p.EditedVolumeDelta();
        HandlingShovel shovel;
        shovel.Input(true,true,true,20);shovel.Input(true,false,false,100000);
        assert(shovel.Use(earth,w-Yard::North()*1.4,Yard::North()));
        const auto v=shovel.Volume();
        assert(shovel.Contents().gravelFraction>.99);
        assert(v>0.&&std::abs(p.EditedVolumeDelta()+v-start)<1.e-7);
    }
    for(int j=0;j<90;++j)tick();
    MunicipalDynamics d;
    d.height=r->soil.Height({d.x,d.z});
    run(d,8);
    auto volume=[&]{return p.EditedVolumeDelta()+r->mobility.MobileVolume()+d.front.volume+
        d.rear.volume+d.pads[0].volume+d.pads[1].volume;};
    // Two independent shoes contact dissimilar surfaces. The return stroke
    // should shed what stuck on descent, even over clean asphalt.
    for(int side:{-1,1})for(int x=-3;x<=3;++x)for(int z=-2;z<=2;++z){
        auto h=Matter::BedHistory(side<0?Matter::Bed::Forgiving:Matter::Bed::Gravel);
        p.Deposit(p.Key({70+side*1.51+.1*x,36.24+.1*z}),{.05,h});
    }
    const auto baseline=volume();
    d.Buttons({.seat=true});run(d,125);
    assert(d.legs==1.&&d.strike==1&&d.pads[0].volume>d.pads[1].volume&&d.pads[1].volume>0.);
    assert(d.pads[0].mix.forgivingMudFraction>.99&&d.pads[1].mix.gravelFraction>.99);
    const auto stuck=d.pads[0].volume;
    run(d,15);
    assert(d.pads[0].volume==stuck&&d.strike==1);
    d.Buttons({.seat=true});run(d,115);
    assert(d.legs==0.&&d.strike==2&&d.pads[0].volume==0.&&d.pads[1].volume==0.);
    assert(r->mobility.MobileVolume()>=stuck);
    run(d,120);
    assert(std::abs(volume()-baseline)<1.e-6);
    for(bool back:{false,true}){
        MunicipalDynamics machine;
        machine.height=d.height;
        auto& bucket=back?machine.rear:machine.front;
        bucket.Load({.1,Matter::BedHistory(Matter::Bed::Gravel)},1.);
        MunicipalCommand cmd{};
        if(back){
            machine.Buttons({.seat=true});run(machine,120);
            machine.curl=61.97;cmd.rx=-1;
        }else{
            machine.lift=38.97;cmd.ry=-1;
        }
        const auto serial=machine.strike;
        run(machine,4,cmd);
        assert(machine.strike==serial+1&&bucket.volume<.1&&r->mobility.MobileVolume()>0.);
        const auto left=bucket.volume;
        run(machine,20,cmd);
        assert(machine.strike==serial+1&&bucket.volume==left);
        for(int j=0;j<90;++j)tick();
    }
    // Read what MT2 actually publishes, not just the bearing prediction.
    for(const auto& pile:Yard::Stocks){
        MunicipalDynamics tractor;
        tractor.x=Yard::Mid+pile.x;tractor.z=Yard::Mid+pile.z-.65;
        tractor.height=r->soil.Height({tractor.x,tractor.z});
        tractor.lift=28.;tractor.speed=2.;
        const auto k=p.Key(tractor.Chart({.826,1.14,0}));
        const auto before=p.Read(k);
        run(tractor,24,{.forward=.6});
        unsigned wheels=0;
        for(const auto& [key,leaf]:r->Leaves()){
            if(!leaf->print||std::abs(key.x*2.-tractor.x)>4.||std::abs(key.y*2.-tractor.z)>5.)continue;
            EarthSoilCut(leaf).SmoothDetail({},[&](auto a,auto b,auto c,unsigned j){
                const auto& mark=(*leaf->print)[j];
                if(mark.code<=128)return;
                const double dx=key.x*2.+(j%20+.5)*.1-tractor.x;
                const double dz=key.y*2.+(j/20+.5)*.1-tractor.z;
                if(std::abs(dx)>1.3||std::abs(dz)>2.5)return;
                assert(leaf->cover[j]<9);
                const bool rear=mark.code>192;
                assert(std::abs(mark.arc)<=(rear?1000:833));
                for(auto vertex:{a,b,c}){
                    if(OceanGeography::Coast(vertex.point-surface.body.center)!=-100.f)return;
                    const auto q=leaf->Local(vertex.point);
                    const auto uv=mark.Encode(q.x-tractor.x-dx,q.y-tractor.z-dz);
                    assert(std::round(-float(uv.x))==256+mark.code&&std::abs(uv.y)<.5);
                }
                wheels|=1u<<((rear?2:0)+(dx>0));
            });
        }
        const auto rut=before.thicknessM-p.Read(k).thicknessM;
        std::cout<<pile.label<<" mask="<<wheels<<" rut="<<rut<<std::endl;
        assert(wheels==15&&rut>0.);
    }
    d=MunicipalDynamics{};
    d.x=52.;d.z=91.2;d.height=r->soil.Height({d.x,d.z});
    const auto snowStart=volume();
    run(d,216,{.forward=.8});
    assert(d.front.mix.snowFraction>.99&&d.front.volume>.88&&d.front.volume<=.890001);
    assert(std::abs(volume()-snowStart)<1.e-6);
    d.speed=0.;d.lift=25.;d.tilt=-40.;
    run(d,5);
    assert(d.front.volume<.88&&r->mobility.MobileVolume()>.01);
    run(d,200);
    std::cout<<"After dump, volume error "<<volume()-snowStart<<std::endl;
    assert(d.front.volume==0.&&std::abs(volume()-snowStart)<1.e-6);

    // Opposing pedal pressure heats the tyres. Backing up under power
    // and working the hydraulics at rest must not register as braking.
    MunicipalDynamics drive;
    drive.height=r->soil.Height({drive.x,drive.z});
    drive.speed=3.;
    drive.Drive(*r,{.reverse=.6},1./144,true);
    assert(drive.tyreBrake==.6&&drive.tyreSlip==0.);
    drive.speed=-3.;
    drive.Drive(*r,{.reverse=.6},1./144,true);
    assert(drive.tyreBrake==0.);
    drive.steering=.4;drive.lock[0]=true;
    drive.Drive(*r,{.forward=.3},1./144,true);
    assert(drive.tyreBrake==.3&&drive.tyreSlip>0.);
    drive.Drive(*r,{.forward=1.},1./144,false);
    assert(drive.tyreBrake==0.&&drive.tyreSlip==0.);
}
