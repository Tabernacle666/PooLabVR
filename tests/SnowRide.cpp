// g++ -std=c++20 -O3 -Isrc/app tests/SnowRide.cpp -o ride
// Optional argument: total mass in kg, for a controlled comparison.
// Eight seconds on virgin level snow with automatic transmission.
// Last four seconds: RMS and peak vertical speed (m/s), RMS acceleration
// (m/s^2), unloaded wheel-ticks, plus CPU time per fixed step (us).
#include "VehicleFourTraxDynamics.h"
#include <cstdlib>
#include <cstdio>
#include <chrono>
using namespace OASIS::VehicleLab;
using namespace OASIS::Matter;
void run(bool unlocked,double throttle,double angle,double mass){
    SoilPatch patch(.1,4000,0.);
    patch.ConfigureProceduralField([](auto,auto){return FieldMaterial::PlanetSnow;},true);
    patch.SetPlanetTrace(FieldMaterial::PlanetSnow);
    SoilMobility mob(patch,ReceptionMud);
    AtcSoilDrive d(patch,ReceptionMud,0.,0.);d.BindMobility(mob);
    FourTraxDynamics v;v.x=100.;v.z=100.;v.yaw=angle;v.ChangeSoil(&d,0.);v.unlocked=unlocked;
    d.setup.massKg=mass;
    AtcAutomatic autoGear;
    constexpr double dt=FourTraxDynamics::Tick;
    double vv=0.,peak=0.,last=0.,aa=0.,air=0.;
    const auto start=std::chrono::steady_clock::now();
    const int n=int(8./dt);
    for(int i=0;i<n;++i){
        AtcCommand pedals{};pedals.throttle=throttle;
        auto command=autoGear.Select(v,pedals,false,FourTraxReduction(v.gear));
        v.Step(command,0.,400.,0.,400.);mob.Step(dt);
        double vy=d.VerticalVelocity();
        if(i>=n/2){
            peak=std::max(peak,std::abs(vy));vv+=vy*vy;aa+=std::pow((vy-last)/dt,2.);
            for(double f:d.normalLoadN)air+=f==0.;
        }
        last=vy;
    }
    printf("%d %.1f %.1f dist %.2f speed %.2f rms %.4f peak %.4f accel %.3f air %.0f us %.2f\n",
        unlocked?2:4,throttle,angle,std::hypot(v.x-100.,v.z-100.),v.speed,std::sqrt(2*vv/n),peak,std::sqrt(2*aa/n),air,
        std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-start).count()/n);
}
int main(int argc,char** argv){
    const double mass=argc>1?std::strtod(argv[1],nullptr):FourTraxSoilSetup().massKg;
    if(!std::isfinite(mass)||mass<=0.)return 1;
    for(bool unlocked:{false,true})for(double throttle:{.5,1.})for(double angle:{0.,.5})
        run(unlocked,throttle,angle,mass);
}
