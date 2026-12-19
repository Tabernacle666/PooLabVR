#pragma once
#include "EarthSoilAdmission.h"

namespace OASIS::VehicleLab {
// All three angular velocities and inertias are reflected to the crank.
// Fixed physical clock. Neither ignition nor governor runs at render cadence.
struct BercoMotor {
    static constexpr double pi=std::numbers::pi,dt=1./120.,rpmScale=30./pi;
    static constexpr double crankJ=.059,fanJ=.032,screwJ=.014;
    double crank=1400./rpmScale,fan=crank,screw=crank;
    double throttle=.10,charge=.10,torque=2.5,load{},integral{};
    double phase{},beltTravel{},fanPhase{},screwPhase{},cycle{},missWait=1.2,hold{},surge{},ramp{};
    double rock{},rockRate{},variation=1.,idleTrim{},previousLoad{},deceleration{};
    unsigned seed=0x471a943u,misses{};
    bool skipped{};
    struct Splice {double x,height,angle;};
    Splice Mark(double shift)const{
        constexpr double driverRadius=.043,ptoRadius=.1075,h=.592,l=.249;
        static const double a=std::asin((ptoRadius-driverRadius)/(h-l));
        static const double run=(h-l)*std::cos(a),top=driverRadius*(pi-2.*a),bottom=ptoRadius*(pi+2.*a);
        double d=std::fmod(beltTravel+shift,top+bottom+2.*run);
        if(d<0.)d+=top+bottom+2.*run;
        double theta{},u{},z{},r{};
        if(d<top){theta=a+d/driverRadius;z=h;r=driverRadius;}
        else if(d<top+run){theta=pi-a;z=h;r=driverRadius;u=d-top;}
        else if(d<top+run+bottom){theta=pi-a+(d-top-run)/ptoRadius;z=l;r=ptoRadius;}
        else{theta=a;z=l;r=ptoRadius;u=d-top-run-bottom;}
        return {(r+.0056)*std::cos(theta)-u*std::sin(theta),
            z+(r+.0056)*std::sin(theta)+u*std::cos(theta),theta};
    }
    double Rpm()const{return crank*rpmScale;}
    double Jet()const{return .68*.1905*.4*fan;}
    double Rand(){
        seed^=seed<<13;seed^=seed>>17;seed^=seed<<5;
        return double(seed)/4294967296.;
    }
    static void Couple(double& a,double& b,double ja,double jb,double lag){
        const double impulse=(a-b)*(1.-std::exp(-dt/lag))/(1./ja+1./jb);
        a-=impulse/ja;b+=impulse/jb;
    }
    // Throughput in m³/s. Work includes lift, breakup and exit kinetic energy.
    double Step(double demand,double density,double cuttingJkg){
        const bool contact=demand>1.e-9;
        if(contact&&hold<=0.){
            surge=36.+54.*Rand();ramp=0.;
        }
        hold=contact?.24:std::max(0.,hold-dt);
        if(hold>0.&&(ramp>0.||Rpm()>=2075.))ramp+=dt;
        const double rpm=Rpm();
        const double goal=hold>0.?2200.+surge*std::exp(-std::pow((ramp-.25)/.29,2)):1400.+idleTrim;
        const double work=density*(cuttingJkg+9.81+.5*Jet()*Jet())/.65;
        // Let the belt take up progressively. A little torque reserve while
        // accelerating allows even a heavy charge to cross governed speed.
        const double budget=std::lerp(12.,20.8,std::clamp((rpm-1740.)/450.,0.,1.))-
            (hold>0.?2.2*std::clamp(1.-ramp/.53,0.,1.):0.);
        const double capacity=std::min(.16*screw*rpmScale/2200.,budget*fan/std::max(1.,work));
        const double rate=std::min(std::max(0.,demand),std::max(0.,capacity));
        load=rate*work/std::max(fan,1.);
        const double losses=1.25+.005*crank+.000024*fan*fan;
        const double error=goal-rpm;
        const double full=std::clamp(25.8-.003*std::abs(2400.-rpm),18.,25.8);
        const double command=std::clamp((losses+load)/full+integral+.00165*error,0.,1.);
        if((command<1.||error<0.)&&(command>0.||error>0.))
            integral=std::clamp(integral+.00038*error*dt,-.045,.045);
        throttle+=(command-throttle)*(1.-std::exp(-dt/.073));
        charge+=(throttle-charge)*(1.-std::exp(-dt/.033));
        cycle+=crank*dt;
        missWait-=dt;
        if(cycle>=4.*pi){
            cycle-=4.*pi;
            variation=.981+.038*Rand();
            idleTrim=.78*idleTrim+17.*(Rand()-.5);
            skipped=(hold<=0.&&rpm<1540.&&missWait<=0.)||
                (rpm<1220.&&throttle>.82&&missWait<=0.&&Rand()<.1);
            if(skipped){missWait=1.25+2.2*Rand();++misses;}
        }
        torque=skipped?0.:full*charge*variation;
        crank+=(torque-losses)*dt/crankJ;
        fan-=.72*load*dt/fanJ;
        screw-=.28*load*dt/screwJ;
        Couple(fan,screw,fanJ,screwJ,.012);
        Couple(crank,fan,crankJ,fanJ,.019);
        crank=std::max(0.,crank);fan=std::max(0.,fan);screw=std::max(0.,screw);
        const double dip=std::max(0.,rpm-Rpm());
        const double kick=std::max(0.,load-previousLoad);
        previousLoad=load;
        // Damped rubber mounts, with a little variation per power stroke.
        const double onset=std::max(0.,dip-deceleration);
        deceleration+=.24*(dip-deceleration);
        rockRate+=(dip*.0035+onset*.025+kick*.019)*(.72+.56*Rand())-dt*(25.*rockRate+1370.*rock);
        rock=std::clamp(rock+rockRate*dt,-.022,.022);
        beltTravel-=crank*.043*dt;
        phase=std::remainder(phase+crank*dt,2.*pi);
        fanPhase=std::remainder(fanPhase+fan*.4*dt,2.*pi);
        screwPhase=std::remainder(screwPhase+screw*.08*dt,2.*pi);
        return rate;
    }
};

struct Berco48 {
    using Region=EarthSoilAdmission::Region;
    using History=Matter::SoilHistory;
    using Point=Matter::Tangent2;
    static constexpr double dt=BercoMotor::dt,rad=std::numbers::pi/180.;
    static constexpr double mass=103.; // estimated wet implement mass in kg
    BercoMotor motor;
    bool attached{},raised{true};
    double lift=13.*rad,angle=lift,azimuth=45.*rad,elevation=45.*rad;
    double held{};
    History mixture{};
    unsigned ticks{};
    bool feeding{};
    std::shared_ptr<Region> source;
    Matter::SoilCellKey returnCell{};
    void Aim(double x,double y,double seconds){
        auto input=[](double v){return std::copysign(std::max(0.,std::abs(v)-.19)/.81,v);};
        azimuth=std::clamp(azimuth+input(x)*seconds*90.*rad,-105.*rad,105.*rad);
        elevation=std::clamp(elevation+input(y)*seconds*50.*rad,12.*rad,75.*rad);
    }
    void Drain(){
        if(held>0.&&source)source->patch.Deposit(returnCell,{held/(EarthSoilAdmission::Cell*EarthSoilAdmission::Cell),mixture});
        held=0.;ticks=0;source.reset();mixture={};
    }
    void Disconnect(){
        Drain();feeding=false;attached=false;raised=true;lift=angle=13.*rad;
    }
    void Attach(){
        Disconnect();attached=true;
        const auto seed=motor.seed;
        motor=BercoMotor{};motor.seed=seed;
    }
    FrontImplementLoad Step(EarthSoilAdmission* earth,const std::shared_ptr<Region>& r,
                            const AtcSoilMotion& m,const AtcSoilDrive& drive){
        if(!attached)return {};
        if(source&&source!=r){Drain();feeding=false;}
        lift+=std::clamp((raised?13.:-8.)*rad-lift,-18.6*rad*dt,18.6*rad*dt);
        angle=lift;
        const double hoist=std::clamp(lift/(13.*rad),0.,1.);
        FrontImplementLoad forces{mass,mass*9.81*(.29+.71*hoist),0.,0.,0.};
        if(!earth||!r){motor.Step(0.,180.,30.);return forces;}
        auto& field=r->patch;
        const double sn=std::sin(m.yaw),cs=std::cos(m.yaw);
        const auto offset=drive.BodyOffset(m.yaw);
        const double x=m.x+offset.x,z=m.z+offset.y;
        const auto local=[&](double side,double fore){return Point{x+side*cs+fore*sn,z-side*sn+fore*cs};};
        const double pitch=-drive.BodyPitch(),roll=drive.BodyRoll();
        const double height=drive.HasBodyPose()?drive.BodyWorldHeight():r->Ground({x,z});
        auto lipHeight=[&](double a){return height+.205*(1.-std::cos(a))+1.810*std::sin(a)+2.11*pitch;};
        const double fore=.30+1.810*std::cos(lift)+.205*std::sin(lift);
        const double cell=field.CellSize(),area=cell*cell;
        struct Slice {Matter::SoilCellKey key;double available,top,side;History history;};
        std::array<Slice,96> cells{};
        size_t count=0;
        double base=lipHeight(lift);
        const double reach=.13+std::max(0.,m.forwardMps)*dt;
        const auto mid=local(0.,fore);
        const auto lo=field.Key({mid.x-.62-reach,mid.y-.62-reach});
        const auto hi=field.Key({mid.x+.62+reach,mid.y+.62+reach});
        // Unique cells inside the cutting strip. No repeated strip sampling
        // or forward-speed multiplier on a stationary auger in a bank.
        for(auto j=lo.y;j<=hi.y;++j)for(auto i=lo.x;i<=hi.x;++i){
            const Point p{(i+.5)*cell,(j+.5)*cell};
            const double dx=p.x-mid.x,dz=p.y-mid.y;
            const double along=dx*sn+dz*cs,side=dx*cs-dz*sn;
            if(along<-.095||along>reach-.095||std::abs(side)>.6096)continue;
            const Matter::SoilCellKey k{i,j};
            if(!field.InMatterDomain(k))continue;
            const auto column=field.Read(k);
            const double top=r->Ground(p)+field.SurfaceDelta(k)-side*roll;
            const double movable=Matter::SoilPatch::PackedGravel(column)?0.:Matter::SoilPatch::Movable(column);
            if(field.RootSupports(column)&&top>base&&!raised&&m.forwardMps>.05){
                field.WorkRootFace(k,field.ContactRoot(column.cover).fractureJm2);
            }
            // A dusting deposited on an existing stock must not make the
            // whole underlying pile rigid. Extract just the active layer,
            // but float the shoes on the actual substrate.
            const double supportDepth=field.IsAsphalt(k)&&!field.RootSupports(column)?
                column.thicknessM:movable;
            base=std::max(base,top-supportDepth);
            if(movable>0.&&count<cells.size())
                cells[count++]={k,movable,top,side,Matter::SoilPatch::ActiveHistory(column)};
        }
        angle+=std::atan2(base-lipHeight(lift),1.81);
        double volume=0.,across=0.,obstruction=0.;
        History intake{};
        for(size_t i=0;i<count;++i){
            auto& s=cells[i];
            const double depth=std::max(0.,s.top-base);
            s.available=std::min(s.available,std::min(.445,depth));
            const double v=s.available*area;
            intake=Matter::MixSoilHistory(intake,volume,s.history,v);
            volume+=v;across+=s.side*v;obstruction+=depth*area;
        }
        const auto material=Matter::MaterialForHistory(Matter::ReceptionMud,intake);
        const double density=material.bulkDensityKgM3;
        const double work=30.+material.peakCohesionPa*.009+intake.gravelFraction*65.;
        const double wanted=volume/dt;
        const double rate=motor.Step(wanted,density,work);
        const double fraction=volume>0.?std::min(1.,rate*dt/volume):0.;
        double taken=0.;
        for(size_t i=0;i<count&&fraction>0.;++i){
            auto& s=cells[i];
            const auto cut=field.Extract(s.key,s.available*fraction);
            const double v=cut.thicknessM*area;
            if(v<=0.)continue;
            mixture=Matter::MixSoilHistory(mixture,held,cut.history,v);
            if(!source){source=r;returnCell=s.key;}
            held+=v;taken+=v;
        }
        const double section=obstruction/reach;
        const double pressure=1700.+material.peakCohesionPa+1.9*density;
        forces.drag=std::min(9500.,section*pressure*(.75+.55*std::max(0.,m.forwardMps)));
        forces.yaw=volume>0.?forces.drag*across/volume:0.;
        // Pivot chain matches the GLB. Pitch and roll are expressed in the
        // local chart, so a tilted chassis tilts the outlet and its jet.
        const auto f=r->east*sn+r->north*cs,right=r->east*cs-r->north*sn;
        const auto flat=f*std::cos(pitch)+r->up*std::sin(pitch);
        const auto normal=r->up*std::cos(pitch)-f*std::sin(pitch);
        const auto side=right*std::cos(roll)+normal*std::sin(roll);
        const auto up=normal*std::cos(roll)-right*std::sin(roll);
        const auto ahead=flat*std::cos(angle)+up*std::sin(angle);
        const auto vertical=up*std::cos(angle)-flat*std::sin(angle);
        if(held==0.&&rate==0.){feeding=false;return forces;}
        const auto mount=r->Position({x,z},height)+flat*.30+up*.205;
        const auto root=mount+ahead*.982+vertical*.007;
        const auto swivel=ahead*std::cos(azimuth)+side*std::sin(azimuth);
        const auto axis=swivel*std::cos(elevation)+vertical*std::sin(elevation);
        const auto hinge=root-side*.115+ahead*.320+vertical*.728+swivel*.042;
        const double delta=elevation-45.*rad;
        const auto outlet=hinge+swivel*(.198*std::cos(delta)-.237*std::sin(delta))+
            vertical*(.198*std::sin(delta)+.237*std::cos(delta));
        const auto velocity=axis*motor.Jet()+f*m.forwardMps+right*m.lateralMps+
            (right*EarthGeo::Dot(outlet-root+ahead*1.282,f)-f*EarthGeo::Dot(outlet-root,right))*m.yawRate;
        const double recoil=rate*density*motor.Jet();
        forces.down+=recoil*EarthGeo::Dot(axis,r->up);
        forces.side=-recoil*EarthGeo::Dot(axis,right);
        forces.forward=-recoil*EarthGeo::Dot(axis,f);
        forces.yaw+=forces.side*1.7;
        // Immediate leading edge, then one mixed packet per five physical
        // ticks (24 Hz). Flush the tail as soon as the lip leaves the bank.
        const bool first=!feeding;
        feeding=taken>0.;
        if(held>0.&&(first||++ticks>=5||!feeding)){
            if(earth->Launch(outlet,velocity,held,mixture)){
                const double radius=std::cbrt(held*.2387324);
                const double center=volume>0.?across/volume:0.;
                earth->Mist(root+ahead*.795+side*center-vertical*.076,
                    vertical*.55-side*(center*1.6)+ahead*.32,mixture,.28,radius*1.65);
                earth->Mist(root+ahead*.39+vertical*.10,side*.58+vertical*.47,mixture,.21,radius);
                earth->Mist(outlet,velocity*.29+vertical*.22,mixture,.24,radius*1.25);
                held=0.;
            }
            Drain();
        }
        return forces;
    }
};
} // namespace OASIS::VehicleLab
