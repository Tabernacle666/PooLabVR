#pragma once
#include "EarthSoilAdmission.h"
#include "FSeries94Rig.h"
#include "SpxDynamics.h"
#include "G27Controls.h"

namespace OASIS::VehicleLab {
// The contact is localized per tyre, not per vehicle. A long bus can
// already be on a second chart while the rear duals are still on the first.
struct TouringTyre {
    Matter::SoilWheelState state;
    std::shared_ptr<EarthSoilAdmission::Region> region;
    double sink{},drag{},grip=1.;
    double Step(EarthSoilAdmission* soil,WorldPoint at,WorldPoint forward,double normal,
                double width,double radius,double speed,double roll,double phase,unsigned index,double dt){
        if(!soil)return 0.;
        const auto site=Canada::touring?Canada::At(at-soil->Body().center):Canada::Site{};
        const bool road=Canada::OnRoadLevel(site,soil->Body().Altitude(at));
        if(!region||road!=(region->key.layer==BridgeTrial::Layer::Route)||!region->Owns(region->Local(at))){
            region=site.Layered()?soil->Acquire(at):soil->AcquireGround(at);state.contacts.clear();
        }
        sink=drag=0.;grip=1.;
        if(!region||normal<=0.)return 0.;
        auto& r=*region;
        const auto p=r.Local(at);
        const auto c=r.patch.Read(r.patch.Key(p));
        if(c.thicknessM<=0.||r.patch.Sealed(r.patch.Key(p))){
            const double fx=EarthGeo::Dot(forward,r.east),fz=EarthGeo::Dot(forward,r.north);
            r.drive.tirePrint.Observe(index,p,{fx,fz},phase,radius,std::clamp(normal/(width*230000.),.13,radius*.70),
                0.,std::abs(speed-roll),std::abs(speed),true,width);
            if(Canada::Formed(site)&&r.patch.HasEditedColumn(r.patch.Key(p)))
                return r.soil.Height(p)-(road?site.height:Canada::Terrain(site).surface);
            return 0.;
        }
        const auto m=r.patch.BearingMaterial(c,Matter::ReceptionMud);
        const auto& h=Matter::SoilPatch::ActiveHistory(c);
        const double length=std::clamp(normal/(width*230000.),.13,radius*.70);
        const double fx=EarthGeo::Dot(forward,r.east),fz=EarthGeo::Dot(forward,r.north);
        auto patch=Matter::StepSoilWheel(r.patch,Matter::ReceptionMud,state,p,std::atan2(fz,fx),
            length,width,.018,normal,{fx*speed,fz*speed},roll,dt,&r.mobility);
        sink=std::min(patch.sinkageM,radius*.64);
        grip=std::clamp(m.peakFrictionTan*(1.-h.excessPressureRatio),.07,1.);
        drag=normal*std::min(.86,sink/(2.*length));
        r.drive.tirePrint.Observe(index,p,{fx,fz},phase,radius,length,sink,std::abs(speed-roll),
            std::abs(speed),normal>0.,width);
        const double base=Canada::Formed(site)?(road?site.height:Canada::Terrain(site).surface):r.Ground(p);
        return r.soil.Height(p)-base-sink;
    }
};
struct CanadaDrive {
    bool bus{},shortFrame{},frost{},gt{},rally{};
    FSeries94::BusPowertrain diesel{};
    double speed{},yaw{},steer{},rpm=820.,throttle{},brake{},load{},shift{},spin[4]{};
    int gear=1;
    double drag{},adhesion=1.;
    double Radius()const{return gt?(rally?.32695:.32615):bus?.5095:frost?.2826:.2876;}
    double Front()const{return gt?1.24:bus?0.:frost?1.232:1.28;}
    double Rear()const{return shortFrame?-FSeries94::geometry(FSeries94::Variant::F190).wb:gt?-1.24:bus?-6.5024:frost?-1.338:-1.29;}
    double Track(bool front)const{return shortFrame?(front?2.03454:1.814):gt?(front?(rally?1.605:1.585):(rally?1.657:1.617)):bus?1.95:front?1.475:1.465;}
    double Mass()const{return shortFrame?4200.:gt?1280.:bus?FSeries94::BusPowertrain::mass:1040.;}
    // GT94. The converter locks the pump to the turbine. The two
    // overdrives and the axle still turn at their own ratios.
    static constexpr double axle=2.95, ratios[]{3.40,3.55,2.27,1.54,1.,.73,.521};
    static constexpr double airDensity=1.225, dragArea=1.09, efficiency=.88;
    double turbine{},lock{},holdGear{},turboRpm{},boost{},gate{},afr=14.7;
    double torqueNm{},slipSpeed{},cruiseTrim{};
    double airGps{},fuelGps{},manifoldBar=-.78,exhaustBar{},intakeK=298.,exhaustK=650.;
    double compressorKgS{},tipMach{},surgeMargin=1.,chokeMargin=1.;
    // Shared by the live session and offline renderer. Keep clutch torque
    // out of the cylinder charge: a disconnected crank still pumps air.
    template<class T> void Sound(T& t)const{
        t.rpm=float(rpm);t.throttle=float(throttle);t.combustionLoad=float(load);
        t.gear=gear;t.fanRpm=float(turboRpm);t.boostBar=float(boost);t.afr=float(afr);
        t.turbineRpm=float(turbine);t.lock=float(lock);t.rollingSpeed=float(std::abs(speed));
        t.slipSpeed=float(slipSpeed);t.braking=float(brake);t.rally=rally;
        t.airGps=float(airGps);t.fuelGps=float(fuelGps);t.exhaustBar=float(exhaustBar);
        t.manifoldBar=float(manifoldBar);t.intakeK=float(intakeK);t.exhaustK=float(exhaustK);
        t.compressorKgS=float(compressorKgS);t.tipMach=float(tipMach);
        t.surgeMargin=float(surgeMargin);t.chokeMargin=float(chokeMargin);
    }
    double RoadLoad(double v)const{
        return .0145*9.81*Mass()+.5*airDensity*dragArea*v*v+drag;
    }
    // Fairlady V0.10.1 shaft energy balance, with the 3.5 L GT air
    // demand and a reduced exhaust-enthalpy map. Pressure is gauge bar.
    void Charge(double dt,double pedal){
        constexpr double rad=2.*std::numbers::pi/60.,inertia=2.2e-5;
        const double omega=turboRpm*rad;
        const double opening=.04+.96*pedal;
        const double flow=.0035*rpm/120.*.84*1.18*opening*(1.+boost);
        const double compressor=flow*1005.*293.*(std::pow(1.+boost,2./7.)-1.)/.70;
        const double losses=compressor+95.+5.5e-6*omega*omega;
        const double raw=flow*pedal*145000.*.68;
        const double needed=losses+std::clamp((.72-boost)*30000.,-5000.,5000.);
        const double bypass=std::clamp((1.-needed/std::max(1.,raw))/.985,0.,1.);
        gate+=-std::expm1(-dt*5.)*(bypass-gate);
        const double net=raw*(1.-.985*gate)-losses;
        turboRpm=std::min(165000.,std::sqrt(std::max(0.,omega*omega+2.*dt*net/inertia))/rad);
        const double spool=turboRpm/165000.;
        boost+=-std::expm1(-dt*18.)*(.94*spool*spool-boost);
        const double rich=std::clamp((pedal*(1.+boost)-.61)/.98,0.,1.);
        afr+=-std::expm1(-dt*16.)*(14.7-2.4*rich-afr);
        const auto lag=[dt](double& y,double x,double rate){y+=-std::expm1(-dt*rate)*(x-y);};
        const double bypassAir=std::clamp(180./std::max(550.,rpm),.04,.28);
        lag(manifoldBar,std::lerp(bypassAir,1.+boost,pedal)-1.,18.);
        lag(intakeK,298.+boost*72.*.42,2.8);
        airGps=1000.*.0035*rpm/120.*.84*(1.+manifoldBar)*100000./(287.05*intakeK);
        const bool cut=pedal<.01&&rpm>1600.&&turbine>1300.&&shift<=0.;
        lag(fuelGps,cut?0.:airGps/afr,16.);
        const double charge=std::clamp((1.+manifoldBar)/1.72,0.,1.);
        lag(exhaustK,410.+500.*charge+115.*(rpm/8800.)*load,2.2);
        const double exhaustKgS=.001*(airGps+std::min(fuelGps,airGps/14.7));
        lag(exhaustBar,.02+std::min(1.8,exhaustKgS/.27)*(.34+.82*(1.-gate)),6.);
        const double tip=std::numbers::pi*.060*turboRpm/60.;
        const double phi=flow*287.05*intakeK/(100000.*std::numbers::pi*.023*.023*std::max(1.,tip));
        compressorKgS=flow*std::sqrt(intakeK/288.15);
        tipMach=tip/std::sqrt(1.4*287.05*intakeK);
        surgeMargin=std::clamp((phi-.03)/.03,-1.,3.);
        chokeMargin=std::clamp((.125-phi)/.125,-1.,1.);
    }
    AtcSoilSetup GTSetup()const{
        AtcSoilSetup s{};
        s.fourWheel=s.touringTyres=true;s.massKg=Mass();s.frontLoadFraction=.48;
        s.frontRadiusM=s.wheelRadiusM=Radius();
        s.frontOffsetM=Front();s.rearOffsetM=Rear();s.frontTrackM=Track(true);s.rearTrackM=Track(false);
        s.frontWidthM=rally?.225:.245;s.rearWidthM=rally?.275:.315;
        s.frontLengthM=s.rearLengthM=.13;
        s.rollingN=.0145*s.gravity*s.massKg;s.aeroFactor=.5*airDensity*dragArea;
        s.frontBrakeN=.62*7.6*s.massKg;s.rearBrakeN=.38*7.6*s.massKg;
        // Initial chassis and tyre estimates, independent of ground material.
        s.undersideClearanceM=.14;s.centerOfMassHeightM=.49;
        s.yawInertia=1850.;s.pitchInertia=1700.;s.rollInertia=580.;
        s.frontInertia=2.6;s.rearInertia=3.4;
        s.radialStiffnessNPerM=145000.;s.radialDampingNsPerM=3400.;
        s.treadShearDepthM=rally?.018:.008;s.treadPitchM=rally?.061:.032;
        return s;
    }
    AtcSoilMotion motion{};
    double GTStep(double dt,int range,int requested,double coupling,double slope,G27::Controls* wheel,bool physicalAxle){
        const double shaft=std::abs(physicalAxle?motion.rearOmega:speed/Radius())*60.*axle/(2.*std::numbers::pi);
        if(requested&&(requested>6||shaft*ratios[requested]>8800.)){
            requested=0;
            if(wheel->manual){coupling=0.;wheel->gear=0;range=0;}
            else wheel->hold=0.;
        }
        int next=gear;
        holdGear=std::max(0.,holdGear-dt);
        if(requested)next=requested;
        else if(range<0&&speed<.15)next=0;
        else if(range>0&&gear==0&&speed>-.15)next=1;
        else if(range>0&&gear>0&&coupling>.7&&holdGear<=0.){
            // Schedule by turbine speed so converter flare cannot trigger an upshift.
            constexpr double up[]{0.,2150.,2100.,2120.,1940.,1950.,0.};
            const double kick=std::clamp((throttle-.84)/.15,0.,1.);
            const double shaftRpm=shaft*ratios[gear];
            const double required=(RoadLoad(speed)-Mass()*9.81*std::sin(slope))*Radius()/(axle*efficiency);
            if(gear<6&&shaftRpm>std::lerp(up[gear],7900.,kick)&&
               (shaftRpm>7800.||throttle<.12||required<ratios[gear+1]*485.))++next;
            else if(gear>1&&shaftRpm<std::lerp(1020.,4400.,kick)&&
                    shaft*ratios[gear-1]<std::lerp(up[gear-1],7900.,kick)-200.)--next;
        }
        if(next!=gear){gear=next;shift=.16;holdGear=1.05;lock=0.;}
        shift=std::max(0.,shift-dt);
        if(!range)coupling=0.;
        turbine=shaft*ratios[gear];
        const bool manual=wheel&&wheel->manual;
        const bool apply=!manual&&gear>=3&&std::abs(speed)>=15.&&turbine>1050.&&
                         shift==0.&&coupling>.99&&throttle<.945&&brake<.05;
        lock+=-std::expm1(-dt*(apply?2.8:8.))*((apply?1.:0.)-lock);
        if(manual)lock=coupling;
        const double clutch=coupling*std::clamp(1.-shift/.16,0.,1.);
        const double fuel=throttle*std::clamp((8800.-rpm)/240.,0.,1.);
        Charge(dt,fuel);
        // Naturally aspirated base torque plus the actual trapped boost.
        const double base=rpm<2200.?std::lerp(160.,365.,std::clamp((rpm-550.)/1650.,0.,1.)):
            rpm<6000.?std::lerp(365.,279.,(rpm-2200.)/3800.):
            std::max(0.,279.-.031*(rpm-6000.));
        const double assist=manual&&brake<.03?std::clamp((550.-turbine)/1400.,0.,.38):0.;
        torqueNm=base*(1.+boost)*std::max(fuel,assist)*clutch;
        const double slip=std::clamp(1.-turbine/std::max(rpm,550.),0.,1.);
        const double k=std::lerp(252.,164.,std::sqrt(slip));
        const double stall=std::min(2150.,k*std::sqrt(torqueNm));
        // Approximate the fluid coupling with the Fairlady K factors.
        // Both stall flare and torque multiplication vanish at full lock.
        const double fluid=std::max(std::max(550.,stall),turbine+slip*stall*.24+fuel*125.);
        const double coupled=std::lerp(fluid,std::max(550.,turbine),manual?1.:lock);
        const double target=std::lerp(550.+8250.*throttle,coupled,coupling);
        rpm=apply&&lock>.985?turbine:std::lerp(rpm,target,-std::expm1(-dt*15.));
        load=std::clamp(torqueNm/628.,0.,1.);
        const double multiplication=manual?1.:1.+1.10*std::pow(slip,1.35)*(1.-lock);
        return (gear?1.:-1.)*torqueNm*multiplication*ratios[gear]*axle*efficiency/(Radius()*Mass());
    }
    void Cruise(double dt,double target,double slope,AtcSoilDrive* contact=nullptr){
        const double delta=target-speed;
        const double required=RoadLoad(speed)-Mass()*9.81*std::sin(slope);
        const double demand=required*Radius()/(axle*ratios[gear]*efficiency);
        if(std::abs(delta)>3.)cruiseTrim=0.;
        else cruiseTrim=std::clamp(cruiseTrim+dt*.19*delta,-.45,.45);
        const double pedal=demand/525.+.32*delta+cruiseTrim;
        Step(dt,0.,std::clamp(pedal,0.,1.),std::clamp(-pedal,0.,1.),false,slope,nullptr,contact);
    }
    void Step(double dt,double steerInput,double gas,double reverse,bool hold,double slope,G27::Controls* wheel=nullptr,AtcSoilDrive* contact=nullptr){
        const double pedal=gas-reverse;
        int range=std::abs(speed)>.10?(speed<0.?-1:1):pedal<-.05?-1:1;
        brake=hold?1.:speed*pedal<-.025?std::abs(pedal):0.;
        throttle=brake>0.?0.:std::abs(pedal);
        int requested=0;
        double coupling=1.;
        if(wheel){
            // A brake pedal never selects reverse. A blocked H selection
            // coasts in neutral until the driver actually moves the lever.
            range=wheel->Neutral()?0:wheel->manual&&wheel->gear<0?-1:1;
            if(wheel->Override()&&wheel->gear>0)requested=wheel->gear;
            // The GT in D (including temporary paddle overrides) has
            // a converter. Only the H box has a pedal-operated clutch.
            coupling=gt&&!wheel->manual?1.:wheel->Engage(dt);
            brake=hold?1.:reverse;
            throttle=brake>.05?0.:gas;
        }
        steer+=std::clamp((bus?.46:.58)*steerInput/(1.+.004*speed*speed)-steer,-dt*1.6,dt*1.6);
        double acceleration=0.;
        if(bus){
            if(requested&&(requested>4||std::abs(speed)*60.*diesel.finalDrive*diesel.ratios[requested-1]/
                    (2.*std::numbers::pi*Radius())>2850.)){
                requested=0;
                if(wheel->manual){range=0;wheel->gear=0;}
                else wheel->hold=0.;
            }
            acceleration=diesel.step(dt,speed,Radius(),hold||(!wheel&&brake>0.)?0:range,
                                     throttle,true,requested,coupling);
            // The converter reports acceleration for the reference coach.
            // Reuse its wheel force with an estimated bare chassis mass.
            if(shortFrame)acceleration*=FSeries94::BusPowertrain::mass/Mass();
            rpm=diesel.rpm;gear=range<0?0:diesel.gear;
            load=std::clamp(diesel.engineTorqueNm/546.,0.,1.);
        }else if(gt){
            acceleration=GTStep(dt,range,requested,coupling,slope,wheel,contact!=nullptr);
            if(contact){
                const auto& s=contact->setup;
                const double front=motion.frontOmega,rear=motion.rearOmega;
                // Converter output drives the rear axle. Only the tyre reactions
                // in Resolve accelerate or turn the chassis.
                motion.rearOmega+=dt*acceleration*Mass()*Radius()/s.rearInertia;
                const double coast=.48*coupling*std::max(0.,1.-throttle*20.)*Mass()/s.rearBrakeN;
                contact->Resolve(motion,steer,brake,brake+coast,dt);
                const double df=.5*dt*(front+motion.frontOmega),dr=.5*dt*(rear+motion.rearOmega);
                contact->AdvanceTread(motion,steer,df,dr);
                speed=motion.forwardMps;slipSpeed=motion.rearOmega*Radius()-speed;
                for(int i=0;i<4;++i)spin[i]=std::remainder(spin[i]-(i<2?df:dr),2.*std::numbers::pi);
                return;
            }
        }else{
            // Five physical ratios, assisted clutch and rev matching for VR.
            constexpr double ratios[]{3.153,3.250,1.761,1.172,.909,.702};
            const double shaft=std::abs(speed)*60./(2.*std::numbers::pi*Radius())*4.058;
            int next=gear;
            if(range<0&&speed<.15)next=0;
            else if(gear==0&&speed>-.15)next=1;
            else if(gear>0&&shift<=0.){
                if(gear<5&&rpm>3100.+2900.*throttle)++next;
                else if(gear>1&&rpm<1450.+650.*throttle)--next;
            }
            if(next!=gear){gear=next;shift=.24;}
            shift=std::max(0.,shift-dt);
            const double ratio=ratios[gear];
            rpm=std::lerp(rpm,std::clamp(shaft*ratio,820.+920.*throttle,6800.),1.-std::exp(-dt*14.));
            load=throttle*std::clamp(1.-shift/.18,0.,1.)*(rpm<6670.?1.:0.);
            const double torque=std::max(73.,125.-.000003*(rpm-4400.)*(rpm-4400.));
            acceleration=(gear?1.:-1.)*load*torque*ratio*4.058*.89/(Radius()*Mass());
        }
        const double traction=9.81*adhesion*(bus?.58:.62);
        if(gt){
            const double excess=acceleration-std::clamp(acceleration,-traction,traction);
            slipSpeed+=-std::expm1(-dt*9.)*(2.5*excess-slipSpeed);
        }
        speed+=dt*(std::clamp(acceleration,-traction,traction)+9.81*std::sin(slope));
        // In a manually selected diesel range, the converter at idle
        // already accounts for engine drag, including creep on firm ground.
        const double engineDrag=wheel&&bus&&wheel->manual?0.:.48*coupling;
        const double resist=(gt?RoadLoad(speed)/Mass():.13+(shortFrame?2.6:bus?4.8:.395)*speed*speed/Mass()+drag/Mass())+brake*7.6+(gt?engineDrag*std::max(0.,1.-throttle*20.):throttle<.01?engineDrag:0.);
        speed=std::copysign(std::max(0.,std::abs(speed)-resist*dt),speed);
        if(hold)speed=0.;
        const double turn=speed*std::tan(steer)/(Front()-Rear());
        yaw=std::remainder(yaw+turn*dt,2.*std::numbers::pi);
        for(int i=0;i<4;++i)spin[i]-=dt*(speed+(i>=2?slipSpeed:0.)-(i%2?1.:-1.)*.5*Track(i<2)*turn)/Radius();
    }
};
// A small local slip off the Saint Lawrence bank doubles as the display
// berth. The Pacific craft uses the very same hull and pump model.
inline SpxDynamics::Sample SeaBed(WorldPoint relative){
    const auto geo=ActiveEarthAtlas->At(relative);
    const auto site=Canada::At(relative);
    if(site.bridge&&Canada::touring){
        const auto bed=Canada::Terrain(site).surface;
        return {bed,geo.Water()||MarineSurvey::seabed(geo)?std::max(0.,geo.WaterLevel()-bed):0.};
    }
    if(site.Paved())return {site.height,0.};
    if(geo.Lake()||MarineSurvey::seabed(geo)){
        const double bed=Canada::Grade(relative,geo.height,MarineSurvey::seabed(geo));
        return {bed,std::max(0.,geo.WaterLevel()-bed)};
    }
    if(geo.Water())return {geo.height-geo.waterDepth,geo.waterDepth};
    return {std::max(0.,double(geo.height)),0.};
}
}

