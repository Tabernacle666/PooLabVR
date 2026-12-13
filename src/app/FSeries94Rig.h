#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace OASIS::FSeries94 {
inline constexpr double pi=3.14159265358979323846;
inline constexpr double tiltMax=62*pi/180;
enum class Variant { F190,F256,FT154 };
struct Layout {
    double wb, radius, offset, tail;
    int axles;
    double rear(int i)const {return i==0?0.:axles==2?wb:wb+(i==1?-.65024:.68072);}
};
constexpr Layout geometry(Variant id) {
    if(id==Variant::FT154)return {3.9116,.527,.16815,5.3086,3};
    if(id==Variant::F256)return {6.5024,.5095,.16358,9.8044,2};
    return {4.826,.5095,.16358,6.731,2};
}
struct Contact {
    double height{},pitch{},roll{};
    std::array<double,3> rise{},bank{};
    std::array<double,2> equaliser{};
};
// Height in metres at (right, forward) from front axle. Each dual is
// supported by its higher patch. Axle rotations are relative to the body.
template<class Height> Contact support(Layout g, Height ground) {
    std::array<double,3> h{},slope{};
    for(int i=0;i<g.axles;++i){
        const double track=i?1.814:2.03454;
        auto patch=[&](double sign){
            if(!i)return ground(sign*track*.5,0.);
            return std::max(ground(sign*(.907-g.offset),-g.rear(i)),
                            ground(sign*(.907+g.offset),-g.rear(i)));
        };
        const double l=patch(-1.),r=patch(1.);
        h[i]=(l+r)*.5;
        slope[i]=(r-l)/(i?track+2.*g.offset:track);
    }
    Contact out;
    const double tail=g.axles==2?h[1]:(h[1]+h[2])*.5;
    const double span=(g.rear(1)+g.rear(g.axles-1))*.5;
    out.height=h[0];out.pitch=std::atan2(tail-h[0],span);
    out.roll=std::atan((slope[0]+(slope[1]+slope[g.axles-1])*.5)*.5);
    for(int i=0;i<g.axles;++i) {
        out.rise[i]=std::clamp(h[i]-h[0]-g.rear(i)*std::tan(out.pitch),-.085,.085);
        out.bank[i]=std::clamp(std::atan(slope[i])-out.roll,-.075,.075);
    }
    if(g.axles==3)for(int i=0;i<2;++i){
        const double x=i?.462:-.462;
        out.equaliser[i]=std::atan2(out.rise[1]-out.rise[2]+x*(std::sin(out.bank[1])-std::sin(out.bank[2])),1.33096);
    }
    return out;
}

struct Point { double y,z; };  // forward, up in the chassis frame
using Chain=std::array<Point,33>;
inline Point anchor(double a) {
    return {.628-.526*std::cos(a)+.462*std::sin(a),.783+.526*std::sin(a)+.462*std::cos(a)};
}
inline Chain restraint(double open) {
    Chain p{};
    p.front()={-.065,1.001};
    const Point a=p.front(),b=anchor(std::clamp(open,0.,1.)*tiltMax),end=anchor(tiltMax);
    const double pitch=std::hypot(end.y-a.y,end.z-a.z)/32;
    const double dy=(b.y-a.y)/pitch,dz=(b.z-a.z)/pitch;
    if(open>=.9999999){
        for(int j=1;j<=32;++j)p[j]={a.y+(b.y-a.y)*j/32.,a.z+(b.z-a.z)*j/32.};
        return p;
    }
    // Solve the discrete equilibrium once per change in angle, for both sides.
    double low=0.,high=8192.,h=0.,v=0.;
    for(int k=0;k<34;++k){
        h=(low+high)/2;
        double vl=-8*h-32,vh=8*h+32,sumY=0.;
        for(int it=0;it<34;++it){
            v=(vl+vh)/2;
            double sumZ=0.;sumY=0.;
            for(int j=0;j<32;++j){
                const double t=v+j-15.5,n=1./std::sqrt(h*h+t*t);
                sumZ+=t*n;sumY+=h*n;
            }
            if(sumZ<dz)vl=v;else vh=v;
        }
        if(sumY<dy)low=h;else high=h;
    }
    for(int j=0;j<32;++j) {
        const double t=v+j-15.5,s=pitch/std::hypot(h,t);
        p[j+1]={p[j].y+h*s,p[j].z+t*s};
    }
    return p;
}

// Hook for body builders. A mask bit selects one of the eight prewired
// dash lamps. Supplying new equipment does not require editing the GLB.
struct Panel {
    unsigned installed{},lit{};
    double fuel=.68,temperature=.22,oilPsi=40.,airPsi=106.5;
    bool warnOil{},warnAir{};
    bool active(unsigned i)const{return i<8&&(installed&lit&(1u<<i))!=0;}
};

struct Door {
    double open{},window{},lift{};
    std::array<double,4> screw{};
    // One unit per screw includes thread travel and a separate withdrawal.
    double detached()const {
        return *std::min_element(screw.begin(),screw.end())>=1.?std::clamp(lift,0.,1.):0.;
    }
};
inline double approach(double value,double target,double step){
    return value+std::clamp(target-value,-step,step);
}
// Lab drive for validation of the visual rig. A physical drivetrain can
// provide speed and wheel phase directly without using step().
struct Motion {
    double x{},z{},yaw{},speed{},steer{},brake{},pedal{},rpm{},hood{};
    double combustionLoad{},busRpm{};
    int automaticGear{1};
    int range{}; // R, N, D represented by -1, 0, +1
    std::array<Door,2> doors{};
    std::array<double,6> spin{};
    double frontAngle(Layout g,int side)const {
        const double t=std::tan(steer);
        return std::atan2(g.wb*t,g.wb-(side?.899:-.899)*t);
    }
    void step(Layout g,double dt,double wheel,double gas,double stop,bool running,bool bus=false){
        dt=std::clamp(dt,0.,.1);
        const bool service=hood>0.||doors[0].detached()>0.||doors[1].detached()>0.;
        pedal=running&&!service?std::clamp(gas,0.,1.):0.;
        brake=running&&!service?std::clamp(stop,0.,1.):1.;
        steer=approach(steer,std::clamp(wheel,-1.,1.)*.40/(1.+.005*speed*speed),1.3*dt);
        rpm=running?std::min(3200.,700.+pedal*1650.+std::abs(speed)*42.):0.;
        double accel=range*pedal*1.75;
        if(bus){
            // 6.6 L turbo diesel / AT545-style four ratios, 5.57 final drive.
            // The converter is a coupled slip approximation, not a rigid RPM map.
            constexpr double mass=10000.,finalDrive=5.57,eff=.83;
            constexpr double ratios[]={3.45,2.25,1.41,1.0};
            const double wheelRpm=std::abs(speed)*60./(2.*pi*g.radius);
            automaticGear=std::clamp(automaticGear,1,4);
            if(range<=0)automaticGear=1;
            double ratio=range<0?5.02:ratios[automaticGear-1];
            double coupled=wheelRpm*ratio*finalDrive;
            if(range>0&&coupled>2350.&&automaticGear<4)++automaticGear;
            else if(range>0&&coupled<1150.&&automaticGear>1) --automaticGear;
            ratio=range<0?5.02:ratios[automaticGear-1];
            coupled=wheelRpm*ratio*finalDrive;
            const double target=running?std::clamp(range==0?700.+pedal*1900.:std::max(coupled,700.+pedal*850.),700.,3000.):0.;
            // Keep the previous value across ticks; governor settles naturally.
            rpm=approach(busRpm,target,dt*(target>busRpm?1250.:800.));busRpm=rpm;
            const double torque=550.*std::clamp(1.-.35*std::abs(rpm-1700.)/1300.,.45,1.);
            const double creep=running&&range!=0&&brake<.05?.035:0.;
            accel=range*(pedal+creep)*torque*ratio*finalDrive*eff/(mass*g.radius);
            combustionLoad=running?(pedal>.015?pedal*(.40+.60*std::clamp((coupled+500.)/1800.,0.,1.)):
                (range!=0&&coupled>rpm+40.?-.25:0.)):0.;
        }else combustionLoad=running?pedal:0.;
        speed=std::clamp(approach(speed+dt*accel,0.,dt*(brake*5.8+.095+.0016*speed*speed)),-4.,26.);
        const double travel=speed*dt,turn=std::tan(steer)*travel/g.wb;
        // Rotate around the rear axle group. The root is on the front axle.
        x+=travel*std::sin(yaw+.5*turn)+g.wb*(std::sin(yaw+turn)-std::sin(yaw));
        z+=travel*std::cos(yaw+.5*turn)+g.wb*(std::cos(yaw+turn)-std::cos(yaw));
        yaw=std::remainder(yaw+turn,2*pi);
        for(int i=0;i<g.axles*2;++i){
            const double side=(i%2?1.:-1.)*(i<2?1.01727:.907);
            const double distance=(travel-side*turn)/(i<2?std::cos(frontAngle(g,i)):1.);
            spin[i]=std::remainder(spin[i]-distance/g.radius,2*pi);
        }
    }
};
} // namespace OASIS::FSeries94
