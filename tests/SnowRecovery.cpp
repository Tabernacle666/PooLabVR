// g++ -std=c++20 -O3 -Isrc/app tests/SnowRecovery.cpp -o recovery
#include "VehicleFourTraxDynamics.h"
#include <cstdio>
#include <cassert>
using namespace OASIS::VehicleLab;
using namespace OASIS::Matter;
void test(double angle,bool recover){
    SoilPatch patch(.1,4000,0.);
    patch.ConfigureProceduralField([](auto,auto){return FieldMaterial::PlanetSnow;},true);
    patch.SetPlanetTrace(FieldMaterial::PlanetSnow);
    SoilMobility mob(patch,ReceptionMud);
    AtcSoilDrive d(patch,ReceptionMud,0.,0.);d.BindMobility(mob);
    FourTraxDynamics v;v.x=100.;v.z=100.;v.yaw=angle;v.ChangeSoil(&d,0.);
    if(recover)v.ToggleTransfer();
    AtcAutomatic gear;
    constexpr auto dt=FourTraxDynamics::Tick;
    double peak=0.,rms=0.,rut=0.,crush=0.,last=0.,slip=0.;
    double spin=0.,speed=0.,early=0.;
    // Full rear drive then a one-second half-throttle ramp in 4x4.
    // Separate run from rest in 4x4, lifting after sixteen seconds.
    for(int sec=0;sec<(recover?12:24);++sec){
        if(recover&&sec==4)v.ToggleTransfer();
        peak=rms=slip=0.;
        for(int i=0;i<int(1./dt);++i){
            AtcCommand pedals{};
            pedals.throttle=sec<(recover?4:16)?1.:recover?.5*std::min(1.,sec-4+i*dt):0.;
            auto cmd=gear.Select(v,pedals,false,FourTraxReduction(v.gear));
            v.Step(cmd,0.,400.,0.,400.);mob.Step(dt);
            const double vy=d.VerticalVelocity();
            assert(std::isfinite(vy));
            peak=std::max(peak,std::abs(vy));rms+=vy*vy*dt;
            slip+=std::abs(v.rearOmega*d.setup.wheelRadiusM-v.speed)*dt;
        }
        const auto distance=(v.x-100.)*std::sin(angle)+(v.z-100.)*std::cos(angle);
        for(auto& [k,c]:patch.Edits()){
            rut=std::max(rut,-patch.SurfaceRelief(k));crush=std::max(crush,c.snowCompressionM);
        }
        printf("%s %.1f %d dx %.2f v %.2f slip %.2f rms %.3f peak %.3f rut %.3f crush %.3f\n",recover?"recover":"coast",angle,sec+1,distance-last,v.speed,slip,std::sqrt(rms),peak,rut,crush);
        if(recover&&sec==3){spin=slip;speed=v.speed;assert(rut>0.&&crush>0.);}
        if(recover&&sec==5)assert(slip<spin&&v.speed>speed);
        if(!recover&&sec==7)early=rms;
        if(!recover&&sec==15)assert(rms<early);
        last=distance;
    }
}
void repeatDrops(){
    SoilPatch p(.1,400,0.);
    p.ConfigureProceduralField([](auto,auto){return FieldMaterial::PlanetSnow;},true);
    p.SetPlanetTrace(FieldMaterial::PlanetSnow);
    SoilMobility mob(p,ReceptionMud);
    AtcSoilDrive d(p,ReceptionMud,0.,0.);
    d.setup=FourTraxSoilSetup();
    d.BindMobility(mob);
    constexpr double dt=FourTraxDynamics::Tick;
    double previousRut=0.,previousCrush=0.;
    // Reuse the same physical columns, supplying a fresh drop each time.
    for(int cycle=0;cycle<4;++cycle){
        AtcSoilMotion m{20.,20.};
        AtcSoilDrive ramp(d.setup);
        ramp.SetRoadPlane(.5,0.,0.,0.,0.);
        ramp.Resolve(m,0.,0.,0.,dt);
        d.ContinueFrom(ramp,0.);
        double bounce=0.,rut=0.,crush=0.;
        for(int i=0;i<int(5./dt);++i){
            d.Resolve(m,0.,0.,0.,dt);mob.Step(dt);
            bounce=std::max(bounce,d.VerticalVelocity());
        }
        for(auto& [k,c]:p.Edits()){
            rut=std::max(rut,-p.SurfaceRelief(k));
            crush+=c.snowCompressionM*p.CellSize()*p.CellSize();
        }
        assert(rut>previousRut&&crush>previousCrush);
        assert(bounce<std::sqrt(2.*d.setup.gravity*.5));
        previousRut=rut;previousCrush=crush;
        printf("drop %d peak up %.4f final vy %.5f rut %.4f crushed L %.3f\n",
            cycle+1,bounce,d.VerticalVelocity(),rut,1000.*crush);
    }
}

int main(){
    repeatDrops();
    for(double angle:{0.,.5})for(bool recover:{true,false})test(angle,recover);
}
