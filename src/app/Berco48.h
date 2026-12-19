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
    // Seconds of material queued at rated flow. Adjust these independently
    // of terrain density, the FourTrax clutch and the 2200 rpm governor.
    static constexpr double packStartS=.012,packFullS=.070;
    static constexpr double packRiseS=.12,packReleaseS=.45;
    static constexpr double packedRpm=1900.,packedFeedLoss=.24;
    double packing{};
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
    double Step(double demand,double density,double cuttingJkg,double bankM3=0.){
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
        // Backlog is time to empty the face at rated capacity, not demand
        // divided by a single 120 Hz tick. A short bite still gets its surge.
        const double rated=std::min(.16,20.8*(2200./rpmScale)/std::max(1.,work));
        const double backlog=bankM3/std::max(.001,rated);
        const double pressure=std::clamp((backlog-packStartS)/(packFullS-packStartS),0.,1.);
        packing+=(pressure-packing)*(1.-std::exp(-dt/(pressure>packing?packRiseS:packReleaseS)));
        const double strain=packing*std::clamp((ramp-.38)/.38,0.,1.);
        const double capacity=std::min(.16*screw*rpmScale/2200.,budget*fan/std::max(1.,work));
        const double rate=std::min(std::max(0.,demand),std::max(0.,capacity*(1.-packedFeedLoss*strain)));
        load=rate*work/std::max(fan,1.);
        // A packed auger churns and compacts the remaining face. At wide
        // open throttle the extra torque balances the GX near 1900 rpm.
        // The regulator still asks for 2200 and recovers as the face clears.
        const double packedTorque=std::clamp(21.1+.019*(rpm-packedRpm),9.,26.);
        const double fill=std::min(1.,rate/std::max(.001,capacity*.65));
        load+=strain*fill*std::max(0.,packedTorque-load);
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
    float swivelDrive{},deflectorDrive{},liftDrive{};
    unsigned stoneSerial{},stoneSeed{0xb36f91u};
    // Samples per cubic metre of actual mineral intake. Separate random
    // stream so a stone sound cannot change ignition or torque.
    void Stones(const History& h,double volume){
        const double events=volume*(175.*h.gravelFraction+6.*h.dryEarthFraction);
        if(events<=0.)return;
        stoneSeed=1664525u*stoneSeed+1013904223u;
        if(double(stoneSeed)/4294967296.<-std::expm1(-events))++stoneSerial;
    }
    std::shared_ptr<Region> source;
    Matter::SoilCellKey returnCell{};
    void Aim(double x,double y,double seconds){
        auto input=[](double v){return std::copysign(std::max(0.,std::abs(v)-.19)/.81,v);};
        const auto move=[&](double& pos,double v,double speed,double lo,double hi){
            const double old=pos;
            const double step=seconds*speed*rad;
            pos=std::clamp(pos+input(v)*step*(v>0.?.991:1.009),lo*rad,hi*rad);
            return step>0.?float((pos-old)/step):0.f;
        };
        swivelDrive=move(azimuth,x,90.,-105.,105.);
        deflectorDrive=move(elevation,y,50.,12.,75.);
    }
    void Drain(){
        if(held>0.&&source)source->patch.Deposit(returnCell,{held/(EarthSoilAdmission::Cell*EarthSoilAdmission::Cell),mixture});
        held=0.;ticks=0;source.reset();mixture={};
    }
    void Disconnect(){
        Drain();swivelDrive=deflectorDrive=liftDrive=0.f;feeding=false;attached=false;raised=true;lift=angle=13.*rad;
    }
    void Attach(bool keepRunning=false){
        Disconnect();attached=true;
        if(keepRunning)return;
        const auto seed=motor.seed;
        motor=BercoMotor{};motor.seed=seed;
    }
    struct Cost {double density,work,cohesion,bulk;};
    static Cost Resistance(const History& intake){
        const auto dry=intake.Solids();
        const auto material=Matter::MaterialForHistory(Matter::ReceptionMud,dry);
        const double roots=dry.grassFraction+dry.mossFraction;
        const double bulk=material.bulkDensityKgM3*(1.-roots)+dry.mossFraction*340.+dry.grassFraction*640.;
        const double density=std::lerp(bulk,1000.,intake.waterFraction);
        const double cohesion=material.peakCohesionPa*(1.-roots)+dry.mossFraction*4000.+dry.grassFraction*6500.;
        const double work=std::lerp(30.+cohesion*.009+dry.gravelFraction*65.+roots*18.,6.,intake.waterFraction);
        return {density,work,cohesion,bulk};
    }
    struct Jet {WorldPoint outlet,axis;};
    Jet Nozzle(const EarthSoilAdmission::Auger::Frame& pose)const{
        const auto& [root,side,ahead,vertical]=pose;
        const auto swivel=ahead*std::cos(azimuth)+side*std::sin(azimuth);
        const auto axis=swivel*std::cos(elevation)+vertical*std::sin(elevation);
        const auto hinge=root-side*.115+ahead*.320+vertical*.728+swivel*.042;
        const double delta=elevation-45.*rad;
        const auto outlet=hinge+swivel*(.198*std::cos(delta)-.237*std::sin(delta))+
            vertical*(.198*std::sin(delta)+.237*std::cos(delta));
        return {outlet,axis};
    }
    // With nobody driving, or the implement parked separately, the belt
    // still processes shovel loads. Do not sample or excavate the ground.
    void StepParked(EarthSoilAdmission* earth){
        if(!earth||earth->auger.volume<=0.){motor.Step(0.,180.,30.);return;}
        auto& supply=earth->auger;
        const auto cost=Resistance(supply.mix);
        const double rate=motor.Step(supply.volume/dt,cost.density,cost.work,supply.volume);
        const double bite=std::min(supply.volume,rate*dt);
        if(bite<=0.)return;
        const auto [outlet,axis]=Nozzle(supply.pose);
        const auto velocity=axis*motor.Jet();
        if(!earth->Launch(outlet,velocity,bite,supply.mix))return;
        Stones(supply.mix,bite);
        earth->Mist(outlet,velocity*.29+supply.pose.up*.22,supply.mix,.24,std::cbrt(bite*.2387324)*1.25);
        supply.volume-=bite;
    }
    FrontImplementLoad Step(EarthSoilAdmission* earth,const std::shared_ptr<Region>& r,
                            const AtcSoilMotion& m,const AtcSoilDrive& drive){
        if(!attached)return {};
        if(source&&source!=r){Drain();feeding=false;}
        const double beforeLift=lift;
        lift+=std::clamp((raised?13.:-8.)*rad-lift,-18.8*rad*dt,18.4*rad*dt);
        liftDrive=float((lift-beforeLift)/(18.6*rad*dt));
        const double shoeAngle=std::max(lift,angle);
        angle=lift;
        const double hoist=std::clamp(lift/(13.*rad),0.,1.);
        FrontImplementLoad forces{mass,mass*9.81*(.29+.71*hoist),0.,0.,0.};
        if(!earth||!r){StepParked(earth);return forces;}
        auto& field=r->patch;
        const double sn=std::sin(m.yaw),cs=std::cos(m.yaw);
        const auto offset=drive.BodyOffset(m.yaw);
        const double x=m.x+offset.x,z=m.z+offset.y;
        const auto local=[&](double side,double fore){return Point{x+side*cs+fore*sn,z-side*sn+fore*cs};};
        const double pitch=-drive.BodyPitch(),roll=drive.BodyRoll();
        const double height=drive.HasBodyPose()?drive.BodyWorldHeight():r->Ground({x,z});
        auto lipHeight=[&](double a){return height+.205*(1.-std::cos(a))+1.810*std::sin(a)+2.11*pitch;};
        // Use the floating head, not the commanded angle below the
        // asphalt. The two lips were separated by nearly half a cell.
        const double fore=.30+1.810*std::cos(shoeAngle)+.205*std::sin(shoeAngle);
        const double cell=field.CellSize(),area=cell*cell;
        struct Slice {Matter::SoilCellKey key;double available,top,side,along,shoe;History history;double water{},depth{};};
        std::array<Slice,96> cells{};
        size_t count=0;
        double base=lipHeight(lift);
        const double reach=.165+(std::max(0.,m.forwardMps)+.6096*std::abs(m.yawRate))*dt;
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
            auto column=field.Read(k);
            const double top=r->Ground(p)+field.SurfaceDelta(k)-side*roll;
            if(field.RootSupports(column)&&top>lipHeight(lift)&&!raised&&motor.screw>0.){
                if(field.WorkRootFace(k,field.ContactRoot(column.cover).fractureJm2))column=field.Read(k);
            }
            const double movable=Matter::SoilPatch::PackedGravel(column)?0.:Matter::SoilPatch::Movable(column);
            const double water=field.WaterDepth(k);
            // A dusting deposited on an existing stock must not make the
            // whole underlying pile rigid. Extract just the active layer,
            // but float the shoes on the actual substrate.
            const bool onPad=field.IsAsphalt(k)&&!field.RootSupports(column);
            const double supportDepth=onPad?column.thicknessM:movable;
            base=std::max(base,top-supportDepth);
            if((movable>0.||water>0.)&&count<cells.size()){
                auto history=Matter::SoilPatch::ActiveHistory(column);
                if(column.coverM>0.&&column.looseM<=0.){
                    history={};
                    history.grassFraction=column.cover==Matter::SoilCover::Grass?1.:0.;
                    history.mossFraction=column.cover==Matter::SoilCover::Moss?1.:0.;
                }
                cells[count++]={k,movable,top,side,along,
                    onPad&&!raised&&lipHeight(lift)<=top-supportDepth?top-supportDepth:top,
                    history,water};
            }
        }
        angle+=std::atan2(base-lipHeight(lift),1.81);
        double volume=0.,across=0.,obstruction=0.;
        History intake{},liquid{};liquid.waterFraction=1.;
        for(size_t i=0;i<count;++i){
            auto& s=cells[i];
            // Independent shoes follow up to 15 mm of crossfall on the pad.
            // This prevents body roll from leaving a wedge on flat asphalt.
            const double floor=std::min(base,std::max(s.shoe,base-.015));
            const double depth=std::max(0.,s.top-floor);
            s.depth=depth;
            s.available=std::min(s.available,std::min(.445,depth));
            // Free water loads the rotor, never the rigid cutting edge.
            s.water=std::clamp(s.water+std::min(0.,s.top-floor),0.,std::max(0.,.445-depth));
            if(s.water>0.){
                intake=Matter::MixSoilHistory(intake,volume,liquid,s.water*area);
                volume+=s.water*area;
            }
            const double v=s.available*area;
            intake=Matter::MixSoilHistory(intake,volume,s.history,v);
            volume+=v;across+=s.side*v;obstruction+=depth*area;
        }
        auto& supply=earth->auger;
        const double groundVolume=volume;
        if(supply.volume>0.){
            intake=Matter::MixSoilHistory(intake,volume,supply.mix,supply.volume);
            volume+=supply.volume;
        }
        const auto [density,work,cohesion,bulk]=Resistance(intake);
        const double wanted=volume/dt;
        const double rate=motor.Step(wanted,density,work,obstruction+supply.volume);
        // Clear the trailing row first. Share each row's intake across
        // its width so adjacent mud and snow still leave in the same jet.
        double rearVolume=0.;
        for(size_t i=0;i<count;++i)if(cells[i].along<-.015)rearVolume+=(cells[i].available+cells[i].water)*area;
        // Material already in the screw has priority over the next cut.
        const double bite=std::min(supply.volume,rate*dt);
        if(bite>0.){
            Stones(supply.mix,bite);
            mixture=Matter::MixSoilHistory(mixture,held,supply.mix,bite);
            if(!source){source=r;returnCell=field.Key({x,z});}
            supply.volume-=bite;held+=bite;
        }
        const double allowance=rate*dt-bite;
        const double rearFraction=rearVolume>0.?std::min(1.,allowance/rearVolume):0.;
        const double frontFraction=groundVolume>rearVolume?std::clamp((allowance-rearVolume)/(groundVolume-rearVolume),0.,1.):0.;
        const double clearSeconds=std::max(dt,obstruction/std::max(1.e-8,rate));
        double taken=bite;
        for(size_t i=0;i<count;++i){
            auto& s=cells[i];
            if(s.available<=0.&&s.water<=0.)continue;
            const double fraction=s.along<-.015?rearFraction:frontFraction;
            if(s.water>0.){
                const double water=field.TakeWater(s.key,s.water*fraction)*area;
                mixture=Matter::MixSoilHistory(mixture,held,liquid,water);
                if(water>0.&&!source){source=r;returnCell=s.key;}
                held+=water;taken+=water;
            }
            if(s.available<=0.)continue;
            const auto cut=field.Extract(s.key,s.available*fraction);
            // Do not leave a column behind the rear edge of the sweep.
            // Retain 35 mm of overlap for pitching and sub-cell turns.
            // Limit travel by clearance AND time to clear the remaining
            // volume. The same extraction keeps running at zero road speed.
            if(s.depth-cut.thicknessM>.0001){
                const double gap=std::max(0.,s.along+.060);
                // Bleed the incoming kinetic energy over the remaining
                // stroke, then advance only as fast as the face empties.
                const double speed=std::max(0.,m.forwardMps-s.side*m.yawRate);
                const double approach=speed*std::max(0.,1.-.65*speed*dt/std::max(1.e-6,gap));
                const double creep=std::min(gap/dt,std::max(approach,gap/clearSeconds));
                forces.advanceLimit=std::min(forces.advanceLimit,std::max(0.,creep+s.side*m.yawRate));
            }
            const double v=cut.thicknessM*area;
            if(v<=0.)continue;
            Stones(cut.history,v);
            mixture=Matter::MixSoilHistory(mixture,held,cut.history,v);
            if(!source){source=r;returnCell=s.key;}
            held+=v;taken+=v;
        }
        const double section=obstruction/reach;
        const double pressure=1700.+cohesion+1.9*bulk;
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
        const auto [outlet,axis]=Nozzle({root,side,ahead,vertical});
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
                const auto mouth=root+ahead*.795+side*center-vertical*.076;
                earth->Scatter(mouth,r->up,f*.35-right*(center*1.4),mixture,2.4);
                if(mixture.waterFraction>.02)earth->Ring(*r,r->Local(mouth),.48);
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
