// Standalone C++20 CPU probe. From the repository root:
// g++ -O3 -std=c++20 -Isrc/app tests/PlanetBearing.cpp -o bearing
// For a comparison pass -DBASELINE and point -I at the old src/app.
// Only the rolling cases impose speed. Drops start from a raised plane
// and transfer pose and momentum to the real soil chassis without a clamp.
#include "VehicleFourTraxDynamics.h"
#include <chrono>
#include <cstdio>
#include <cassert>
using namespace OASIS::Matter;
using namespace OASIS::VehicleLab;
using F=FieldMaterial;
constexpr double dt=FourTraxDynamics::Tick;
void field(SoilPatch& p,F f){
    p.ConfigureProceduralField([f](auto,auto){return f;},true);
    if(f==F::PlanetSnow||f==F::PlanetSand)p.SetPlanetTrace(f);
}
void drive(bool four,double drop,double speed){
    SoilPatch p(.1,4000,0.);
    field(p,F::PlanetSnow);
    SoilMobility mob(p,ReceptionMud);
    AtcSoilDrive d(p,ReceptionMud,0.,0.);
    if(four)d.setup=FourTraxSoilSetup();
    d.BindMobility(mob);
    AtcSoilMotion m{20.,20.};
    AtcSoilDrive ramp(d.setup);
    ramp.SetRoadPlane(drop,0.,0.,0.,0.);
    ramp.Resolve(m,0.,0.,0.,dt);
    d.ContinueFrom(ramp,0.);
    double high=-1.,low=drop,load=0.;
    const auto start=std::chrono::steady_clock::now();
    int n=int((speed?12.:5.)/dt);
    for(int i=0;i<n;++i){
        if(speed){
            m.forwardMps=speed;m.lateralMps=m.yawRate=m.yaw=0.;
            m.frontOmega=speed/d.setup.frontRadiusM;m.rearOmega=speed/d.setup.wheelRadiusM;
        }
        d.Resolve(m,0.,0.,0.,dt);
        mob.Step(dt);
        if(i>n/2)high=std::max(high,d.BodyHeight());
        low=std::min(low,d.BodyHeight());load=std::max(load,d.undersideLoadN);
        assert(std::isfinite(d.BodyHeight()));
    }
    const double us=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-start).count()/n;
    double rut=0.,bank=0.,strain=0.;
    for(auto& [k,c]:p.Edits()){
        rut=std::max(rut,-p.SurfaceRelief(k));bank=std::max(bank,p.SurfaceRelief(k));
#ifndef BASELINE
        strain=std::max(strain,c.snowCompressionM);
        assert(c.snowCompressionM>=0.&&c.snowCompressionM<=c.looseM);
#endif
    }
    if(!speed){
        assert(rut>0.&&rut<p.Read({0,0}).thicknessM);
        // Residual vertical travel projected over one second.
        assert(std::abs(d.VerticalVelocity())<p.CellSize());
        if(drop>0.)assert(load>0.);
    }
    printf("%d drop %.2f v %.1f low %.3f end %.3f vy %.4f housing %.0f rut %.4f bank %.4f comp %.4f high %.3f us %.2f\n",four?4:3,drop,speed,low,d.BodyHeight(),d.VerticalVelocity(),load,rut,bank,strain,high,us);
}
// Same footprint and force, changing only the material or contact area.
double press(F f,double force,double width){
    SoilPatch p(.1,100,0.);field(p,f);
    SoilWheelState wheel;
    for(int i=0;i<1./dt;++i)
        StepSoilWheel(p,ReceptionMud,wheel,{5.,5.},0.,width,width,.02,force,{},0.,dt);
    assert(std::abs(p.EditedVolumeDelta())<1.e-9);
    return -p.SurfaceRelief({50,50});
}
void pressureTests(){
    const double load=4000.*9.81;
    for(auto f:{F::PlanetSnow,F::PlanetMud,F::PlanetSand,F::Dry,F::Gravel}){
        const double spread=press(f,load,1.),concentrated=press(f,load,.2);
        printf("material %d 4t spread %.5f concentrated %.5f\n",int(f),spread,concentrated);
        assert(concentrated>=spread);
        if(f==F::Gravel){
            const double overload=press(f,load*4.,.2);
            printf("gravel overload %.5f\n",overload);
            assert(spread==0.&&concentrated==0.&&overload>0.);
        }
    }
}
void shallow(){
    SoilPatch p(.1,100,0.);field(p,F::PlanetSnow);
    SoilWheelState wheel;
    auto r=StepSoilWheel(p,ReceptionMud,wheel,{5.,5.},0.,.2,.2,.02,400.,{5.,0.},5.,dt);
    for(auto& [k,c]:p.Edits()){
        printf("shallow %lld %lld %a\n",(long long)k.x,(long long)k.y,p.SurfaceRelief(k));
        assert(std::abs(p.SurfaceRelief(k))<.02);
    }
    assert(r.bearingVolumeM3>0.);
    assert(p.Edits().size()==8);
    const double depth=r.bearingVolumeM3/(.2*.2);
    for(auto& [k,c]:p.Edits()){
        assert(k.x==49||k.x==50);
        assert(k.y==47||k.y==49||k.y==50||k.y==52);
        const double expected=(k.y==47||k.y==52)?depth:-depth;
        assert(std::abs(p.SurfaceRelief(k)-expected)<1.e-12);
    }
}
#ifndef BASELINE
void direction(double vx,double priorY){
    SoilPatch p(.1,100,0.);field(p,F::PlanetSnow);
    SoilWheelState wheel;
    for(int i=0;i<8;++i)StepSoilWheel(p,ReceptionMud,wheel,{5.,5.},0.,.2,.2,.02,800.,{vx,priorY},vx,dt);
    auto before=p;
    StepSoilWheel(p,ReceptionMud,wheel,{5.,5.},0.,.2,.2,.02,800.,{vx,0.},vx,dt);
    double x=0.,y=0.,side=0.;
    for(auto& [k,c]:p.Edits()){
        const double add=std::max(0.,p.SurfaceRelief(k)-before.SurfaceRelief(k));
        x+=add*(k.x-49.5);y+=add*(k.y-49.5);side+=add*std::abs(k.y-49.5);
    }
    printf("bank vx %.1f previous lateral %.1f moments %.6f %.6f\n",vx,priorY,x,y);
    assert(vx?x*vx>0.:std::abs(x)<1.e-9&&side>0.);
    assert(priorY?y*priorY>0.:std::abs(y)<1.e-9);
    const auto c=p.Read({50,50});
    assert(c.snowCompressionM>0.);
    const auto mat=p.ColumnMaterial(c,ReceptionMud);
    auto remoulded=c.looseHistory;
    remoulded.plasticTravelM=PowderSnow.remouldingLengthM;
    const auto grip=[&](SoilMaterial m){
        auto h=remoulded;
        SoilContactState state{};
        return StepSoilContact(m,h,state,200.,.01,{},dt).shearStrengthPa;
    };
    assert(grip(mat)>grip(PowderSnow));
    assert(grip(mat)<=PowderSnow.peakCohesionPa+20000.*PowderSnow.peakFrictionTan);
    assert(mat.residualFrictionTan>PowderSnow.residualFrictionTan&&mat.residualFrictionTan<=PowderSnow.peakFrictionTan);
    assert(std::abs(p.EditedVolumeDelta())<1.e-9);
}
#endif

int main(){
    shallow();
#ifndef BASELINE
    pressureTests();
    direction(0.,0.);direction(5.,0.);direction(-5.,0.);
    direction(5.,2.);direction(5.,-2.);
#endif
    for(bool four:{false,true}){
        for(double h:{0.,.5,2.})drive(four,h,0.);
        for(double v:{1.,5.,12.})drive(four,0.,v);
    }
}
