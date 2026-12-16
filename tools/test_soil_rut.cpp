#include "../src/app/VehicleBigRedDynamics.h"
#include <cassert>
#include <iostream>
using namespace OASIS::Matter;
using namespace OASIS::VehicleLab;

static void Geometry(){
    const double r=.3175,s=.6;
    const auto a=CircleEnvelope([&](double t){return s*t;},r,{-r,r});
    assert(std::abs(a.heightM-r*(std::hypot(1.,s)-1.))<1e-12);
    assert(std::abs(a.foreM-r*s/std::hypot(1.,s))<1e-12);
    assert(std::abs(a.slope-s)<1e-12);
    // The profile crosses two types of grid edge and the triangle diagonal.
    SoilPatch p(.1,0,0.);for(int y=0;y<10;++y)for(int x=0;x<10;++x)
        p.Deposit({x,y},{.1+.02*std::sin(x*2.+y),{}});
    SoilSurface surface(p,1);const Tangent2 c{.49,.51},d{.6,.8};
    const auto cuts=WheelProfileCuts(c,d,r,p.CellSize());
    const auto height=[&](double t){return surface.Height({c.x+d.x*t,c.y+d.y*t});};
    for(size_t j=1;j<cuts.size();++j){const double u=cuts[j-1],v=cuts[j];
        assert(std::abs(height((u+v)*.5)-.5*(height(u)+height(v)))<1e-10);}
    const auto a2=CircleEnvelope(height,r,cuts);
    for(int i=0;i<=10000;++i){const double t=r*(2.*i/10000.-1.);
        assert(a2.heightM+1e-10>=height(t)+std::sqrt(std::max(0.,r*r-t*t))-r);}
}

// A firm constructed ridge separates geometry/inertia from remoulding.
// No engine torque; the two vehicles enter with different initial speeds.
static void Coast(){
    const SoilMaterial firm{1.e6,1.e6,1.,1.,1.e10,1.e10,1.,120000.,.13};
    auto run=[&](double speed){
        SoilPatch p(.1,0,0.);
        for(int y=25;y<65;++y)for(int x=0;x<100;++x){
            const double z=(y+.5)*.1;
            const double h=std::max(0.,std::min({.20,(z-3.)*.4,(6.-z)*.4}));
            if(h>0.)p.Deposit({x,y},{h,{}});
        }
        AtcSoilDrive drive(p,firm,0.,0.);AtcSoilMotion m{5.,2.};
        m.forwardMps=speed;m.frontOmega=m.rearOmega=speed/drive.setup.wheelRadiusM;
        double peak=0.,far=m.z,vy=0.;
        for(int i=0;i<480;++i){drive.Resolve(m,0.,0.,0.,AtcDynamics::Tick);
            peak=std::max(peak,drive.BodyHeight());far=std::max(far,m.z);vy=std::max(vy,drive.VerticalVelocity());
            assert(std::isfinite(drive.VerticalEnergy()));}
        return std::array{far,peak,vy};
    };
    const auto slow=run(.35),fast=run(2.4);
    assert(fast[0]>slow[0]&&fast[1]>slow[1]&&fast[2]>slow[2]);
    std::cout<<"unpowered ridge: slow max z/height/vertical speed="<<slow[0]<<'/'<<slow[1]<<'/'<<slow[2]
        <<", fast="<<fast[0]<<'/'<<fast[1]<<'/'<<fast[2]<<'\n';
}
static void Rock(){
    const SoilMaterial mat{1500.,800.,.55,.48,450000.,90000.,1.,120000.,.13,20000.,1600.,.55,.12};
    SoilPatch p(.1,100,2.,1000);SoilMobility mobility(p,mat);
    AtcSoilDrive drive(p,mat,0.,0.);drive.BindMobility(mobility);
    AtcDynamics a{};a.x=5.;a.z=10.;a.soilDrive=&drive;
    double peakHousing=0.,peakSlope=0.;
    auto tick=[&](AtcCommand cmd){a.Step(cmd,-100.,200.,-100.,200.);mobility.Step(AtcDynamics::Tick);
        peakHousing=std::max(peakHousing,drive.undersideLoadN);
        for(double v:drive.supportSlope)peakSlope=std::max(peakSlope,std::abs(v));
        assert(std::abs(p.EditedVolumeDelta()+mobility.MobileVolume())<1e-8);
        assert(std::isfinite(drive.VerticalEnergy()));};
    for(int i=0;i<1440;++i)tick({0.,1.,1.,0.,AtcGear::SuperLow});
    const double dug=a.z;
    const SoilSurface surface(p,1);
    std::cout<<"dig z="<<dug-10.<<", body height="<<drive.BodyHeight()<<", underside gap="<<drive.undersideGapM
        <<", peak housing N="<<peakHousing<<", peak slope="<<peakSlope<<'\n';
    // Initial rut cross-sections along both original rear wheel tracks.
    for(double x:{4.58,5.42}){
        std::cout<<"rut x="<<x<<" z=8.5..10.5 step .1 m heights:";
        for(int i=0;i<=20;++i)std::cout<<' '<<surface.Height({x,8.5+.1*i});
        std::cout<<'\n';
    }
    for(int pass=0;pass<6;++pass){
        // Stop in neutral before selecting reverse or Super Low.
        for(int i=0;i<480;++i)tick({0.,0.,1.,1.,AtcGear::Neutral});
        const auto gear=AtcShift(a.gear,(pass%2)?1:-1,a.speed);
        if(gear==AtcGear::Neutral){std::cout<<"selector still moving\n";break;}
        const double before=a.z;double minZ=a.z,maxZ=a.z,maxV=0.,maxUp=0.,maxK=0.;
        for(int i=0;i<1440;++i){
            tick({0.,std::min(.5,.5*i/360.),0.,0.,gear});
            minZ=std::min(minZ,a.z);maxZ=std::max(maxZ,a.z);maxV=std::max(maxV,std::hypot(a.speed,a.lateralSpeed));
            maxUp=std::max(maxUp,drive.VerticalVelocity());maxK=std::max(maxK,.5*drive.setup.massKg*(a.speed*a.speed+a.lateralSpeed*a.lateralSpeed));
        }
        std::cout<<"pass="<<pass<<" dz="<<a.z-before<<" span="<<maxZ-minZ<<" max v="<<maxV
            <<" vertical v="<<maxUp<<" K J="<<maxK<<" housing N="<<peakHousing<<" body y="<<drive.BodyHeight()<<'\n';
    }
    assert(peakHousing>0.&&peakSlope>0.);
}
int main(){Geometry();Coast();Rock();}
