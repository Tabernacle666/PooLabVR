#pragma once
#include "EarthSoilAdmission.h"
#include "SoilWheel.h"
#include "AdventureAxle.h"

namespace OASIS::VehicleLab {
struct AdventureDrive {
    using Region=EarthSoilAdmission::Region;
    static constexpr double radius=.44831,section=.328,track=1.552,base=2.36;
    static constexpr double ratio[]{-3.429,0.,3.692,2.132,1.397,1.,.770};
    static constexpr double pi=std::numbers::pi;
    // Nominal two-inch kit. Longitudinal envelope even at full lock is
    // bounded by the diagonal swept by one shoulder of the tread.
    static constexpr double lift=.0508,jounce=.0462+lift;
    static_assert(radius*radius+section*section*.25<.546*.546);
    static_assert(.423+jounce+radius<1.087);
    int gear=1,range=1; // -1 reverse / low, 0 neutral, +1 first / high
    bool locked{},park{},spare{};
    double x{},z{},height{},pitch{},roll{},yaw{},speed{},steer{},acc{},heave{},springV{},shock{};
    double rpm=790.,clutch{},shift{},slip{},gas{},load{},road{},wet{},bend{},bendV{},sideBend{},sideV{};
    double propAngle[2]{},angle[4]{},spin[4]{},travel[4]{},compression[4]{};
    Matter::SoilWheelState tyre[4];
    static double Follow(double a,double b,double t){return a+(b-a)*(1.-std::exp(-t));}
    static double Side(int i){return (i%2?.5:-.5)*track;}
    static double Axle(int i){return (i<2?.5:-.5)*base;}
    Matter::Tangent2 Point(double u,double f)const{
        return {x+cos(yaw)*u+sin(yaw)*f,z+cos(yaw)*f-sin(yaw)*u};
    }
    double Reduction()const{return ratio[gear+1]*(range==1?1.411:range==-1?3.320:0.)*3.54;}
    void Select(int g){
        if(g< -1||g>5||(speed>1.&&g<0)||(speed< -1.&&g>0))return;
        if(g!=gear){gear=g;shift=.125;clutch=0.;}
    }
    void Locate(Region& r,WorldPoint p,WorldPoint heading,bool first){
        auto at=r.Local(p);x=at.x;z=at.y;
        yaw=atan2(EarthGeo::Dot(heading,r.east),EarthGeo::Dot(heading,r.north));
        for(auto& t:tyre)t={};
        if(first){
            height=r.soil.Height(at);
            pitch=atan((r.soil.Height(Point(0,1.18))-r.soil.Height(Point(0,-1.18)))/base);
            roll=atan((r.soil.Height(Point(.776,0))-r.soil.Height(Point(-.776,0)))/track);
        }
    }
    void Step(Region& r,double throttle,double brake,double turn,double dt){
        constexpr double g=9.81;
        const double mass=1695.+80.+54.+(spare?48.:0.);
        const double v=std::abs(speed);
        gas=Follow(gas,std::clamp((throttle-.025)/.975,0.,1.),dt*14.);
        steer=Follow(steer,.399*turn,dt*13.);
        // Steering stops constrain the inside tyre. Roll about the rear axle.
        const double curvature=tan(steer)/base;
        const auto swivel=AdventureAxle::steer(atan2(base*curvature,1.-.5*track*std::abs(curvature)));
        const double lateral=std::clamp(speed*speed*curvature,-6.,6.);
        const double yawRate=speed*curvature;
        shift=std::max(0.,shift-dt);
        const double reduction=Reduction(),ratioAbs=std::abs(reduction);
        const double rollingRadius=radius-.025;
        const double coupled=(v+slip)*ratioAbs*30./(pi*rollingRadius);
        const double engage=reduction!=0.&&shift==0.&&!park?std::clamp(gas*4.+coupled/1050.,0.,1.):0.;
        clutch=Follow(clutch,engage,dt*(engage>clutch?6.:20.));
        const double freeRev=790.+gas*3540.;
        const double target=std::lerp(freeRev,std::max(790.+gas*390.,coupled),clutch);
        rpm=Follow(rpm,std::clamp(target,775.,4480.),dt*8.);
        const double torque=std::lerp(151.,255.,std::clamp((rpm-780.)/1020.,0.,1.))-
            .027*std::max(0.,rpm-1800.);
        load=gas*std::clamp((4350.-rpm)/420.,0.,1.)*(.25+.75*clutch);
        const double request=torque*load*reduction*.87*clutch/rollingRadius;
        const double front=std::clamp(.524-acc*.034-.29*sin(pitch)-(spare?.025:0.),.24,.78);
        double grip[4],ground[4],drag=0.,hard=0.,water=0.;
        for(int i=0;i<4;i++){
            const double side=Side(i),axle=Axle(i);
            auto p=Point(side,axle);
            const auto key=r.patch.Key(p);
            const auto col=r.patch.Read(key);
            const double normal=mass*g*(i<2?front:1.-front)*
                std::clamp(.5-std::copysign(1.,side)*(.046*lateral+.41*sin(roll)),.06,.94);
            const double flooded=std::clamp(r.patch.WaterDepth(key)/.7,0.,1.);
            water+=flooded*.25;
            compression[i]=std::clamp(normal/175000.,.004,.057);
            const double radiusNow=radius-compression[i];
            ground[i]=r.soil.Height(p)+.025-compression[i];
            const double chord=2.*sqrt(compression[i]*(radius+radiusNow));
            const double path=1.-side*curvature;
            angle[i]=i<2?swivel[i]:0.;
            const double heading=yaw+angle[i],dx=sin(heading),dz=cos(heading);
            const double rolling=speed*path/cos(angle[i]);
            const double belt=rolling+(reduction<0.?-slip:slip);
            const double rotation=dt*belt/radiusNow;
            spin[i]=std::remainder(spin[i]+rotation,2.*pi);
            // The crown wheel follows the mean half-shaft rotation. Integrate
            // before wrapping the individual wheels to avoid a 3.54:1 jump.
            propAngle[i/2]=std::remainder(propAngle[i/2]+.5*3.54*rotation,2.*pi);
            grip[i]=normal*.86;
            const auto kind=r.patch.FieldAt(key);
            const bool marsh=kind==Matter::FieldMaterial::PlanetMarsh,sand=kind==Matter::FieldMaterial::PlanetSand;
            if(!marsh&&!sand&&col.thicknessM<.17)hard+=.25;
            if(col.thicknessM>.001){
                const auto& bed=marsh?Matter::TrailMarsh:Matter::ReceptionMud;
                const auto material=r.patch.BearingMaterial(col,bed);
                const auto& history=Matter::SoilPatch::ActiveHistory(col);
                const auto bearing=Matter::SolveSoilBearing(material,history,normal,radius,section,chord);
                const double length=std::clamp(bearing.contactLengthM,chord,radius*1.34);
                const Matter::Tangent2 velocity{rolling*dx,rolling*dz};
                const double slope=(r.soil.Height({p.x+.21*dx,p.y+.21*dz})-r.soil.Height({p.x-.21*dx,p.y-.21*dz}))/.42;
                const Matter::TreadFrame tread{900u+unsigned(i),p,velocity,ground[i]+radiusNow,heave,
                    atan2(dz,dx),radius,section,.01905,2.*pi*radius/36.,spin[i],belt/radiusNow,length*.5};
                r.mobility.AdvanceTread(tread);
                const auto hit=Matter::StepSoilWheel(r.patch,bed,tyre[i],p,
                    tread.heading,length,section,.046,normal,velocity,belt,dt,&r.mobility,&tread,slope);
                const double sink=std::clamp(hit.sinkageM,0.,marsh?std::min(.375,col.thicknessM):.265);
                ground[i]-=sink;
                if(marsh){
                    // Bearing set is already in Height. Both set and fresh
                    // penetration still push a bow of mud ahead of the tyre.
                    const double buried=std::min({radius,col.thicknessM+col.bearingSetM,sink+col.bearingSetM});
                    const double intact=std::exp(-history.plasticTravelM/material.remouldingLengthM);
                    const double effective=normal*(1.-history.excessPressureRatio);
                    const double cohesion=std::lerp(material.residualCohesionPa,material.peakCohesionPa,intact);
                    const double friction=std::lerp(material.residualFrictionTan,material.peakFrictionTan,intact);
                    // Static grip exists at zero slip. After yield blend into
                    // the shear reaction actually carried by the loaded lugs.
                    const double limit=effective*friction+cohesion*length*section;
                    const double measured=std::abs(hit.forceN.x*dx+hit.forceN.y*dz);
                    const double yielded=std::clamp(slip/(.6+v),0.,1.)*(1.-intact);
                    grip[i]=std::lerp(limit,std::min(limit,measured),yielded);
                    const double face=section*buried;
                    const double pressure=cohesion+material.bulkDensityKgM3*(g*buried+.36*v*v);
                    const double plough=face*pressure;
                    const double suction=normal*(.034+.195*buried/radius+.11*history.excessPressureRatio);
                    drag+=plough+suction;
                }else{
                    grip[i]=normal*std::clamp(material.peakFrictionTan*(1.-history.excessPressureRatio),.15,.91);
                    drag+=normal*(sink*.49+(sand?.027:.002));
                }
            }else tyre[i].contacts.clear();
            grip[i]*=1.-.37*flooded;
        }
        // Open axle differentials. The LT230 lock allows the other axle
        // to contribute when either end has reached its shear limit.
        const double a=2.*std::min(grip[0],grip[1]),b=2.*std::min(grip[2],grip[3]);
        const double capacity=locked?a+b:2.*std::min(a,b);
        const double excess=std::max(0.,std::abs(request)-capacity);
        slip=Follow(slip,std::min(8.,excess/2100.)*gas,dt*10.);
        const double level=.25*(ground[0]+ground[1]+ground[2]+ground[3]);
        const double prev=heave;
        heave+=dt*(135.*(level-height)-19.*heave);
        height+=heave*dt;
        shock=(heave-prev)/dt;
        pitch=Follow(pitch,atan((ground[0]+ground[1]-ground[2]-ground[3])/(2.*base))+.005*acc,dt*9.);
        roll=Follow(roll,atan((ground[1]+ground[3]-ground[0]-ground[2])/(2.*track))+.008*lateral,dt*10.);
        for(int i=0;i<4;i++){
            // 97 mm maximum jounce from lifted ride height, uncut arch.
            travel[i]=std::clamp(ground[i]-height-Axle(i)*sin(pitch)-Side(i)*sin(roll),-.155,jounce);
        }
        wet=water;road=Follow(road,hard*(1.-wet),dt*7.);
        const double drive=std::clamp(request,-capacity,capacity);
        const double resistance=.014*mass*g+drag+(.69+water*470.)*v*v+
            (1.-gas)*clutch*ratioAbs*19./rollingRadius+mass*7.*brake;
        const double coast=speed+dt*(drive/mass-g*sin(pitch));
        const double next=park?0.:coast-std::clamp(coast,-dt*resistance/mass,dt*resistance/mass);
        acc=Follow(acc,(next-speed)/dt,dt*7.);
        speed=std::clamp(next,-14.,46.);
        yaw+=yawRate*dt;
        x+=(speed*sin(yaw)+yawRate*base*.5*cos(yaw))*dt;
        z+=(speed*cos(yaw)-yawRate*base*.5*sin(yaw))*dt;
        // Cantilever forced by acceleration and suspension movement.
        bendV+=dt*(-77.*bend-4.2*bendV-.72*acc-.23*shock-.014*speed*v);
        sideV+=dt*(-81.*sideBend-4.5*sideV-.88*lateral-.17*shock);
        bend=std::clamp(bend+bendV*dt,-.62,.62);
        sideBend=std::clamp(sideBend+sideV*dt,-.53,.53);
    }
};
}
