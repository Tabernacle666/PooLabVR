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
        if(!region||!region->Owns(region->Local(at))){
            region=soil->AcquireGround(at);state.contacts.clear();
        }
        sink=drag=0.;grip=1.;
        if(!region||normal<=0.)return 0.;
        auto& r=*region;
        const auto p=r.Local(at);
        const auto c=r.patch.Read(r.patch.Key(p));
        if(c.thicknessM<=0.){
            const double fx=EarthGeo::Dot(forward,r.east),fz=EarthGeo::Dot(forward,r.north);
            r.drive.tirePrint.Observe(index,p,{fx,fz},phase,radius,std::clamp(normal/(width*230000.),.13,radius*.70),
                0.,std::abs(speed-roll),std::abs(speed),true,width);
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
        return r.soil.Height(p)-r.Ground(p)-sink;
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
    void Step(double dt,double steerInput,double gas,double reverse,bool hold,double slope,G27::Controls* wheel=nullptr){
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
            coupling=wheel->Engage(dt);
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
            constexpr double ratios[]{3.40,3.55,2.27,1.65,1.26,1.01,.76};
            int next=gear;
            const double shaftBase=std::abs(speed)*60.*3.92/(2.*std::numbers::pi*Radius());
            if(requested&&(requested>6||shaftBase*ratios[requested]>8800.)){
                requested=0;
                if(wheel->manual){coupling=0.;wheel->gear=0;}
                else wheel->hold=0.;
            }
            if(requested)next=requested;
            else if(range<0&&speed<.15)next=0;
            else if(gear==0&&speed>-.15)next=1;
            else if(gear>0&&shift<=0.&&(!wheel||coupling>.7)){
                // Blend pedal demand with measured drawbar load for the
                // return from paddle override. Separate up/down thresholds.
                const double demand=wheel?std::clamp(throttle+
                    (drag-Mass()*9.81*std::sin(slope))*Radius()/
                    (365.*ratios[gear]*3.92*.89),0.,1.):throttle;
                if(gear<6&&rpm>2900.+5520.*demand)++next;
                else if(gear>1&&rpm<1350.+2100.*demand&&
                        (!wheel||shaftBase*ratios[gear-1]<8800.))--next;
            }
            if(next!=gear){gear=next;shift=.15;}
            shift=std::max(0.,shift-dt);
            const double ratio=ratios[gear]*3.92;
            const double shaft=std::abs(speed)*60.*ratio/(2.*std::numbers::pi*Radius());
            const double coupledRpm=std::clamp(shaft,550.+2300.*throttle,8900.);
            const double target=wheel?std::lerp(550.+8250.*throttle,coupledRpm,coupling):coupledRpm;
            rpm=std::lerp(rpm,target,1.-std::exp(-dt*22.));
            load=throttle*std::clamp(1.-shift/.13,0.,1.)*std::clamp((8800.-rpm)/240.,0.,1.);
            const double torque=rpm<2000.?std::lerp(90.,240.,(rpm-550.)/1450.):
                rpm<6000.?365.-125.*std::pow((rpm-6000.)/4000.,2.):365.-.000003*(rpm-6000.)*(rpm-6000.);
            if(wheel){
                // Idle governor picks up a slipping clutch. The extra bite
                // decays with shaft slip, never writes directly to speed.
                const double slip=std::clamp((rpm-shaft)/550.,0.,1.);
                const double idle=wheel->manual&&brake<.03?.42*slip:0.;
                load=std::max(load,idle*std::clamp(1.-shift/.13,0.,1.))*coupling;
            }
            acceleration=(gear?1.:-1.)*load*torque*ratio*.89/(Radius()*Mass());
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
        speed+=dt*(std::clamp(acceleration,-traction,traction)+9.81*std::sin(slope));
        // In a manually selected diesel range, the converter at idle
        // already accounts for engine drag, including creep on firm ground.
        const double engineDrag=wheel&&bus&&wheel->manual?0.:.48*coupling;
        const double resist=.13+(shortFrame?2.6:bus?4.8:.395)*speed*speed/Mass()+drag/Mass()+brake*7.6+(throttle<.01?engineDrag:0.);
        speed=std::copysign(std::max(0.,std::abs(speed)-resist*dt),speed);
        if(hold)speed=0.;
        const double turn=speed*std::tan(steer)/(Front()-Rear());
        yaw=std::remainder(yaw+turn*dt,2.*std::numbers::pi);
        for(int i=0;i<4;++i)spin[i]-=dt*(speed-(i%2?1.:-1.)*.5*Track(i<2)*turn)/Radius();
    }
};
// A small local slip off the Saint Lawrence bank doubles as the display
// berth. The Pacific craft uses the very same hull and pump model.
inline SpxDynamics::Sample SeaBed(WorldPoint relative){
    const auto geo=ActiveEarthAtlas->At(relative);
    const auto site=Canada::At(relative);
    if(site.Paved())return {site.height,0.};
    if(site.island&&std::abs(site.west-123.95)<.007){
        const double bottom=Canada::Landing(relative,geo.Water()?-12.:geo.height,true);
        return {bottom,std::max(0.,-bottom)};
    }
    if(geo.Water()){
        const double surface=Canada::Grade(relative,ActiveEarthAtlas->TerrainHeight(relative,geo.height));
        return {surface-12.,12.};
    }
    return {std::max(0.,double(geo.height)),0.};
}
}
