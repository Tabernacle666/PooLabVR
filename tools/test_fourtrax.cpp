// Portable regression for the CAPACITES FourTrax runtime.
// g++ -std=c++20 -O2 -Isrc/app tools/test_fourtrax.cpp src/app/VehicleEngineDsp.cpp -o test_fourtrax
#include "VehicleFourTraxDynamics.h"
#include "VehicleEngineDsp.h"
#include <cassert>
#include <iostream>
using namespace OASIS::VehicleLab;
using namespace OASIS::Matter;
static void automatic(){
    using G=AtcGear;
    FourTraxAutomatic driver;
    FourTraxDynamics q;
    auto tick=[&](double gas,double brake,double rear=0.){
        const auto c=driver.Select(q,{0.,gas,brake,rear});
        q.Step(c,-1000.,1000.,-1000.,1000.,0.);
        return c;
    };
    for(int i=0;i<90;++i)assert(tick(0.,1.,1.).gear==G::Neutral);
    for(int i=0;i<16;++i)assert(tick(0.,1.).gear==G::Neutral);
    assert(tick(0.,0.).gear==G::Neutral);
    for(int i=0;i<30;++i)assert(tick(0.,.8).gear==G::Neutral);
    tick(0.,0.);
    bool engaged=false;
    for(int i=0;i<1300;++i){
        const auto c=tick(1.,0.);
        if(c.gear==G::First&&q.shiftClutch<.2)engaged=true;
    }
    assert(engaged&&q.gear==G::Fourth&&q.speed>10.);
    for(int i=0;i<60;++i)assert(tick(0.,0.).gear!=G::Reverse);
    auto change=[&](bool reverse){
        int dwell=0,braking=0;
        for(int i=0;i<1200;++i){
            const auto before=q.speed;
            const auto c=reverse?tick(0.,.88):tick(1.,0.);
            if(c.gear==(reverse?G::Reverse:G::First)){
                assert(braking>0&&dwell>0&&c.throttle>.8&&!c.front&&!c.rear);
                return dwell;
            }
            assert(c.throttle==0.&&c.front>0.);
            if(c.gear==G::Neutral){
                if(!dwell)assert(std::abs(before)<=FourTraxAutomatic::stopped);
                ++dwell;
            }else ++braking;
        }
        assert(false);return 0;
    };
    const auto back=change(true);
    for(int i=0;i<480;++i)tick(0.,.88);
    assert(q.speed< -1.&&q.gear==G::Reverse);
    const auto forward=change(false);
    assert(back==39&&forward==15);
    for(int i=0;i<200;++i)tick(1.,0.);
    assert(q.speed>0.);
    std::cout<<"automatic, neutral ticks to reverse / forward "<<back<<" / "<<forward<<"\n";
}
int main(){
    automatic();
    FourTraxDynamics d;d.SetEngine(false);d.SetEngine(true);
    bool missed=false;double minRpm=1e6,maxRpm=0.;
    for(int i=0;i<120*10;++i){
        d.Step({},-100,100,-100,100);missed|=d.misfiring;
        minRpm=std::min(minRpm,d.Rpm());maxRpm=std::max(maxRpm,d.Rpm());
    }
    assert(missed&&minRpm>700.&&maxRpm<1400.);
    std::cout<<"worn idle "<<minRpm<<".."<<maxRpm<<" rpm\n";
    auto s=FourTraxSoilSetup();AtcSoilMotion axle{};axle.rearOmega=10.;
    FourTraxDynamics::LockAxles(axle,s);
    assert(std::abs(axle.frontOmega/axle.rearOmega-FourTraxDynamics::FrontRatio)<1e-6);
    assert(std::abs(s.wheelRadiusM-.3048)<1e-6&&std::abs(s.frontRadiusM-.2921)<1e-6);
    VehicleEngineDsp dsp(EngineProfile(EngineModel::FourTrax300)),healthy(EngineProfile(EngineModel::FourTrax300));
    std::array<float,480> a,b;double sum=0.,difference=0.;
    for(int i=0;i<100;++i){
        dsp.Render(a,{1150,0,.1,1,i==20});healthy.Render(b,{1150,0,.1,1,false});
        for(size_t j=0;j<a.size();++j){assert(std::isfinite(a[j]));sum+=std::abs(a[j]);difference+=std::abs(a[j]-b[j]);}
    }
    assert(sum>0.&&difference>0.);
    std::cout<<"DSP output "<<sum<<", misfire difference "<<difference<<"\n";
    // Check all four patches before the rear tyres retrace the fronts.
    for(auto kind:{FieldMaterial::PlanetSand,FieldMaterial::PlanetSnow,FieldMaterial::PlanetMud,FieldMaterial::PlanetMarsh}){
        const double depth=kind==FieldMaterial::PlanetSand?.30:kind==FieldMaterial::PlanetMud?.12:.60;
        SoilPatch bed(.1,200,depth);
        bed.ConfigureProceduralField([=](int64_t,int64_t){return kind;});
        AtcSoilDrive quad(bed,ReceptionMud,0.,0.);quad.setup=s;
        AtcSoilMotion step{10,10,0,1,0,0,1/.3048,1/.2921};
        quad.Resolve(step,0.,0.,0.,1./120.);
        unsigned marks=0;
        for(const auto& entry:bed.Edits()){
            const auto key=entry.first;
            if(bed.SurfaceDelta(key)>=0.)continue;
            const double x=(key.x+.5)*bed.CellSize()-10.,z=(key.y+.5)*bed.CellSize()-10.;
            assert(std::abs(x)>.20);
            marks|=1u<<((x>0.)+2*(z>0.));
        }
        assert(marks==15u);
        const SoilCellKey bottom{10,10};
        bed.Extract(bottom,1.);
        assert(bed.Read(bottom).thicknessM==0.&&bed.SurfaceDelta(bottom)==-depth&&!bed.SlipperyBase(bottom));
    }
    SoilPatch patch(.1,2000,.25);AtcSoilDrive drive(patch,PowderSnow,0.,0.);
    drive.setup=s;
    AtcSoilMotion m{30,30,0,1,0,0,1/.3048,1/.2921};
    drive.Resolve(m,0.,0.,0.,1./120.);
    for(unsigned i=0;i<4;++i){std::cout<<"wheel "<<i<<" load "<<drive.normalLoadN[i]<<" N\n";assert(drive.normalLoadN[i]>0.);}
    const auto before=patch.EditedVolumeDelta(),raised=drive.PlowSweep(m,1.568,.5,1.2192,.1);
    assert(raised==0.);
    const auto count=patch.Edits().size();
    const double force=drive.PlowSweep(m,1.568,-.08,1.2192,.1);
    assert(force>0.&&patch.Edits().size()>count);
    assert(std::abs(patch.EditedVolumeDelta()-before)<1e-7);
    std::cout<<"plow "<<force<<" N; volume error "<<patch.EditedVolumeDelta()-before<<" m3\n";
    // One square kilometre still uses sparse mutable columns, with a
    // positive snow layer and three positive heaps on real firm asphalt.
    SoilPatch field(.1,10000,.01,10000);field.ConfigureMosaicField(true,false,false);
    field.LimitTransportToHalo(0);
    auto at=[&](double x,double z){return field.Key({x,z});};
    assert(field.FieldAt(at(500,440))==FieldMaterial::Asphalt);
    assert(!field.SlipperyBase(at(500,440)));
    assert(field.SurfaceDelta(at(500,440))>.19);
    assert(field.SurfaceDelta(at(493,451))>.9);
    assert(field.SurfaceDelta(at(500,451))>.65);
    assert(field.SurfaceDelta(at(507,451))>1.);
    assert(field.SurfaceKind(at(493,451))==5&&field.SurfaceKind(at(500,451))==8&&field.SurfaceKind(at(507,451))==7);
    assert(field.Edits().size()<15000);
    SoilMobility mobility(field,ReceptionMud);
    AtcSoilDrive plow(field,ReceptionMud,0.,0.);plow.BindMobility(mobility);
    AtcSoilMotion sweep{500.,435.5,0.,1.,0.,0.};
    const double initial=field.EditedVolumeDelta();
    const auto idle=field.Edits().size();
    auto stopped=sweep;stopped.forwardMps=0.;
    plow.PlowSweep(stopped,1.568,-.15,1.2192,1./120.);
    assert(field.Edits().size()==idle&&std::abs(field.EditedVolumeDelta()-initial)<1e-9);
    for(int i=0;i<360;++i){
        plow.PlowSweep(sweep,1.568,-.15,1.2192,1./120.);
        sweep.z+=1./120.;
        mobility.Step(1./120.);
    }
    double ridge=0.,cleared=0.;
    for(double z=439.8;z<441.;z+=.05)ridge=std::max(ridge,field.SurfaceDelta(at(500,z)));
    for(double z=437.7;z<439.3;z+=.1)cleared+=field.SurfaceDelta(at(500,z));
    std::cout<<"snow bank "<<ridge<<" m; wake sum "<<cleared<<" m; volume error "<<field.EditedVolumeDelta()-initial<<" m3\n";
    assert(ridge>.28&&cleared<1.2);
    assert(std::abs(field.EditedVolumeDelta()-initial)<1e-7);
    assert(field.IsAsphalt(at(500,438.)));
    d={};d.soilDrive=&drive;d.x=40;d.z=40;drive.ClearContacts();
    for(int i=0;i<600;++i){d.Step({0,.7,0,0,AtcGear::First},0,200,0,200);assert(std::isfinite(d.speed));}
    assert(d.z>40.2);std::cout<<"4x4 advance "<<d.z-40.<<" m\n";
}
