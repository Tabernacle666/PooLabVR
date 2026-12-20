#pragma once
#include <algorithm>
#include <array>

#include <cmath>
#include <numbers>

namespace OASIS::VehicleLab {
// PATCH-015, metres in a transported east/north frame. y is the GLB keel
// datum. Forces are in N. No wheel contact, gears or reverse bucket.
struct SpxDynamics {
    struct Helm {double x{},y{},gas{},brake{};bool allBrake{};};
    struct Sample { double bed,depth; };
    struct Section { double fore,keel,beam; };
    // Six 40 cm slices of the lower hull mesh, stern to bow. Approximate
    // the submerged V by a triangle, then parallel sides above the chines.
    static constexpr Section hull[]={{-1.,.032,.91},{-.6,.010,.98},{-.2,.001,1.},
                                    {.2,.009,.98},{.6,.057,.91},{1.,.170,.66}};
    static constexpr double tick=1./120.,g=9.81,idle=1500.,rated=6600.;
    double x{},z{},y{},yaw{},pitch{},roll{},vx{},vz{},vy{},turn{},pitchRate{};
    double throttle{},steer{},rpm=idle,phase{},pump{},thrust{},normal{},displacement{};
    double Speed()const{return std::hypot(vx,vz);}
    static double Unit(double x){return std::clamp(x,0.,1.);}
    static double Approach(double a,double b,double rate){return std::lerp(a,b,1.-std::exp(-rate*tick));}

    template<class Read>
    void Step(Read&& read,bool rider,const Helm& control){
        const double gas=rider&&!control.allBrake&&control.brake<.12f?control.gas:0.;
        const double helm=rider?control.x:0.,lean=rider?control.y:0.;
        constexpr double craft=180.+14.; // dry mass plus fuel and oil
        const double driver=rider?85.:0.,mass=craft+driver;
        const double cg=(-.18*craft+driver*(-.128+.19*lean))/mass;
        const double sn=std::sin(yaw),cs=std::cos(yaw);
        const double forward=vx*sn+vz*cs,side=vx*cs-vz*sn;
        throttle=Approach(throttle,Unit(gas),17.);
        steer=Approach(steer,std::clamp(helm,-1.,1.),12.);
        double vertical=-mass*g,moment=0.,slopeForce=0.,wet=0.;
        normal=displacement=0.;
        std::array<Sample,6> water{};
        for(unsigned i=0;i<water.size();++i){
            const double s=hull[i].fore;
            water[i]=read(x+sn*s,z+cs*s);
        }
        for(unsigned i=0;i<water.size();++i){
            const auto [s,keel,beam]=hull[i];
            const auto [bed,depth]=water[i];
            const double bottom=y+keel+s*pitch,arm=s-cg;
            const double speed=vy+arm*pitchRate;
            const double h=std::clamp(bed+depth-std::max(bottom,bed),0.,.46);
            const double chine=.195;
            const double volume=.4*beam*(h<chine?.5*h*h/chine:h-.5*chine);
            displacement+=volume;
            const double immersed=Unit(h/.14);
            wet+=immersed/6.;
            const double lift=std::max(0.,1000.*g*volume+immersed*(2.6*forward*forward-385.*speed));
            const unsigned a=i?i-1:i,b=std::min(i+1,5u);
            const double slope=std::clamp((water[b].bed-water[a].bed)/(hull[b].fore-hull[a].fore),-1.,1.);
            const double reaction=bottom<bed?std::max(0.,145000.*std::min(.14,bed-bottom)-2600.*(speed-forward*slope)):0.;
            normal+=reaction;
            slopeForce-=reaction*slope;
            vertical+=lift+reaction;
            moment+=(lift+reaction)*arm;
        }
        // Intake under the aft hull. Both submergence and free clearance
        // beneath the grate are necessary. A dry impeller spins unloaded.
        const double gap=y+hull[1].keel-.6*pitch-water[1].bed;
        pump=Unit((water[1].depth-gap-.035)/.12)*Unit(gap/.055);
        const double target=idle+throttle*(rated-idle)+(1.-pump)*(800.+150.*throttle);
        rpm=Approach(rpm,target,target>rpm?6.5+5.*(1.-pump):4.2);
        phase=std::fmod(phase+rpm*tick*std::numbers::pi/30.,2.*std::numbers::pi);
        const double relative=rpm/rated;
        // Direct drive, 139.5 mm impeller. Momentum flux rho Q (Vjet-V).
        // Suppress idle creep so the unattended machine stays at the dock.
        const double jet=29.*relative;
        const double flow=.27*std::numbers::pi*.1395*.1395*.25*jet;
        thrust=1000.*pump*flow*std::max(0.,jet-std::max(0.,forward))*Unit((rpm-idle)/850.)*Unit(throttle*15.);
        const double nozzle=.34*steer;
        const double yawTorque=thrust*std::sin(nozzle)*1.12;
        const double resistance=normal*.61;
        const auto friction=[](double v,double step){return std::copysign(std::max(0.,std::abs(v)-step),v);};
        turn=friction(turn+tick*(yawTorque-(185.+42.*std::abs(forward))*turn)/151.,tick*resistance*.57/151.);
        yaw=std::remainder(yaw+turn*tick,2.*std::numbers::pi);
        roll=Approach(roll,-.4*std::tanh(turn*forward*.12),6.);
        const double drag=wet*(52.+5.4*std::abs(forward))*forward;
        const double longitudinal=thrust*std::cos(nozzle)-drag+slopeForce;
        const double lateral=-thrust*std::sin(nozzle)-wet*side*(670.+95.*std::abs(side));
        vx+=tick*(sn*longitudinal+cs*lateral)/mass;
        vz+=tick*(cs*longitudinal-sn*lateral)/mass;
        const double scale=1.-Unit(tick*resistance/(mass*std::max(Speed(),1.e-9)));
        vx*=scale;vz*=scale;
        x+=tick*vx;z+=tick*vz;
        vy+=tick*vertical/mass;
        pitchRate+=tick*(moment+.14*thrust-125.*pitchRate)/145.;
        const double prior=pitch;
        pitch=std::clamp(pitch+tick*pitchRate,-.65,.65);
        if(std::abs(pitch)>=.65)pitchRate=0.;
        y+=tick*vy-cg*(pitch-prior);
    }
};
}
