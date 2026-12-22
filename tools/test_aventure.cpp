// g++ -std=c++20 -O2 -Isrc/app -Isrc/core tools/test_aventure.cpp -o aventure
#include "AdventureControls.h"
#include <cassert>
#include <iostream>
using namespace OASIS;
// Sweep both axles independently from rebound to the compression stops.
// The pin error is in metres, before conversion to float render poses.
static void AxleClosure(){
    using A=VehicleLab::AdventureAxle;
    double worst=0.;
    auto check=[&](double error){assert(std::isfinite(error));worst=std::max(worst,std::abs(error));};
    for(int l=0;l<=18;++l)for(int r=0;r<=18;++r)for(bool rear:{false,true}){
        const double left=-.155+.014*l,right=-.155+.014*r;
        const auto axle=A::solve(rear,left,right);
        for(auto link:{A::lower(-1,rear),A::lower(1,rear),
                       rear?A::wish(-1):A::upper(),rear?A::wish(1):A::panhard()})
            check((axle.at(link.local)-link.fixed).Length()-link.length());
        for(int side:{-1,1}){
            check(axle.at({side*.776,0,0}).y-(side<0?left:right));
            const double length=(axle.at(A::cup(side))-A::shock(side)).Length();
            assert(length>.330&&length<.610);
        }
        if(rear)continue;
        for(int k=-10;k<=10;++k){
            const auto steer=A::steer(.0455*k);
            const auto joint=axle.at(A::arm(1,steer[1],true));
            const auto pitman=axle.pitman(joint);
            check((joint-pitman).Length()-A::dragLength());
            check((pitman-A::boxAxis).Length()-A::dropRadius);
            check((A::arm(1,steer[1])-A::arm(-1,steer[0])).Length()-A::tieLength);
        }
    }
    std::cout<<"Link closure | max error "<<worst<<" m\n";
    assert(worst<.000001);
}
int main(int argc,char** argv){
    if(argc!=2)return 1;
    AxleClosure();
    ActiveEarthAtlas=std::make_unique<EarthAtlas>(argv[1]);
    KenoMode=KenoPass::Adventure;
    PlanetSurface s{Planet{},5000.};
    EarthSoilAdmission soil(*ActiveEarthAtlas,s);
    using D=VehicleLab::AdventureDrive;
    using C=VehicleLab::AdventureControls;
    D drive;
    C hands;
    C::Hand l{-.59,1.21,.085,1,true},r{-.19,1.21,.085,1,true};
    hands.Update(drive,l,r,0.,.016);
    r.grip=0;l.y+=.059;
    hands.Update(drive,l,r,0.,.016);
    assert(hands.turn>.1);
    r=C::Grip(C::Main,drive);
    for(int j=0;j<12;++j)hands.Update(drive,l,r,0.,.016);
    r.z-=.16;
    for(int j=0;j<18;++j)hands.Update(drive,l,r,0.,.016);
    assert(drive.gear==2&&hands.turn>.1);
    hands.Update(drive,l,{},0.,.016);
    r=C::Grip(C::Transfer,drive);
    for(int j=0;j<12;++j)hands.Update(drive,l,r,0.,.016);
    r.z+=.11;
    for(int j=0;j<18;++j)hands.Update(drive,l,r,0.,.016);
    assert(drive.range==-1&&hands.held[1]==C::Transfer);
    for(bool raised:{false,true}){
        hands.Update(drive,l,{},0.,.016);
        r=C::Grip(C::Brake,drive);
        r.x+=.32;
        r.grip=0.;
        hands.Update(drive,l,r,0.,.016);
        assert(hands.hover==C::Brake);
        r.grip=1.;
        for(int j=0;j<12;++j)hands.Update(drive,l,r,0.,.016);
        r.y+=raised?-.095:.095;
        for(int j=0;j<12;++j)hands.Update(drive,l,r,0.,.016);
        assert(hands.held[1]==C::Brake&&drive.park!=raised&&hands.turn>.1);
    }
    hands.Update(drive,l,{},0.,.016);
    for(auto t:{C::Main,C::Transfer}){
        r=C::Grip(t,drive);r.grip=0.;
        hands.Update(drive,l,r,0.,.016);
        assert(hands.hover==t);
    }
    r=C::Grip(C::Handset,drive);
    r.x-=.108;r.z-=.040;r.y+=.130;r.grip=0.;
    hands.Update(drive,l,r,0.,.016);
    assert(hands.hover==C::Handset);
    r.grip=1.;
    hands.Update(drive,l,r,0.,.016);
    const auto oldTurn=hands.turn;
    l.y+=.04;r.x=-.24;r.y=1.66;r.z=-.238;
    hands.Update(drive,l,r,0.,.016);
    assert(hands.held[1]==C::Handset&&hands.turn>oldTurn);
    assert(hands.transmitting);
    r.grip=0.;
    for(int i=0;i<45;++i)hands.Update(drive,l,r,0.,.016);
    assert(!hands.transmitting&&hands.held[1]==C::Handset&&hands.travel[1]==1.);
    r.grip=.17;hands.Update(drive,l,r,0.,.016);
    assert(!hands.transmitting&&hands.held[1]==C::Handset);
    r.grip=.7;hands.Update(drive,l,r,0.,.016);
    assert(hands.transmitting&&hands.travel[1]==1.);
    r.grip=0.;hands.Update(drive,l,r,0.,.016);
    hands.Update(drive,l,{},0.,.016);
    assert(!hands.transmitting&&hands.held[1]==C::Handset);
    r.x=-.18;r.y=1.40;r.z=-.12;
    hands.Update(drive,l,r,0.,.016);
    assert(hands.held[1]==C::Handset);
    r.z=.09;hands.Update(drive,l,r,0.,.016);
    assert(hands.held[1]==C::Free&&hands.held[0]==C::Wheel);
    r=C::Grip(C::Handset,drive);
    hands.Update(drive,l,r,0.,.016);
    assert(hands.transmitting);
    r.grip=0.;hands.Update(drive,l,r,0.,.016);
    assert(!hands.transmitting&&hands.held[1]==C::Free);
    r.grip=1.;hands.Update(drive,l,r,0.,.016);
    for(int i=0;i<25;++i)hands.Update(drive,l,{},0.,.016);
    assert(!hands.transmitting&&hands.held[1]==C::Free);
    for(double x:{MacMac::Mud(95.),MacMac::Sand(95.)}){
        const auto at=s.RadialContact(s.body.center+MacMac::At(x,95.)).value();
        auto region=soil.Acquire(at);assert(region);
        const auto pos=region->Local(at);
        const auto key=region->patch.Key(pos);
        const bool marsh=x<70.;
        assert(region->patch.FieldAt(key)==(marsh?Matter::FieldMaterial::PlanetMarsh:Matter::FieldMaterial::PlanetSand));
        assert(std::abs(region->patch.Read(key).thicknessM-(marsh?1.:.76))<1.e-6);
    }
    // Fresh soil for each attempt on the same uphill line, locked low first.
    auto climb=[&](double throttle){
        EarthSoilAdmission fresh(*ActiveEarthAtlas,s);
        const auto at=s.RadialContact(s.body.center+MacMac::At(MacMac::Mud(117.),117.)).value();
        auto bed=fresh.Acquire(at);assert(bed);
        D trial;trial.range=-1;trial.locked=true;
        trial.Locate(*bed,at,KenogamiSurvey::BankRight(MacMac::Right(),s.body.Up(at)),true);
        const auto start=trial.Point(0,0);
        double spin=0.;
        for(int i=0;i<240;i++){
            trial.Step(*bed,throttle,0.,0.,1./120.);
            bed->Tick(1./120.);
            spin+=trial.slip;
        }
        const double distance=std::hypot(trial.x-start.x,trial.z-start.y);
        std::cout<<"Marsh low 1, "<<throttle<<" | "<<distance<<" m, mean slip "<<spin/240.<<" m/s\n";
        return std::pair{distance,spin};
    };
    const auto crawl=climb(.43),dig=climb(1.);
    assert(crawl.first>.2&&crawl.first>dig.first*2.&&dig.second>crawl.second);
    const auto p=s.RadialContact(s.body.center+MacMac::Park()).value();
    auto region=soil.Acquire(p);
    drive={};
    drive.Locate(*region,p,KenogamiSurvey::BankRight(MacMac::Right(),s.body.Up(p)),true);
    for(int j=0;j<120;j++){
        drive.Step(*region,.64,0.,0.,1./120.);
        region->Tick(1./120.);
    }
    std::cout<<"Mac-Mac | 1 s, 64% | "<<drive.speed<<" m/s, "<<drive.rpm<<" rpm\n";
    assert(drive.speed>.2&&std::isfinite(drive.height));
}
