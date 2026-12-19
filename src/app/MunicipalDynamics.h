#pragma once
#include "EarthSoilAdmission.h"
#include "LocalCoop.h"
#include <numbers>

namespace OASIS::VehicleLab {
struct MunicipalCommand {
    double lx{},ly{},rx{},ry{},forward{},reverse{};
    bool seat{},coupler{},cab{},parkBrake{};
    static MunicipalCommand Pad(const Coop::Command& c){
        MunicipalCommand out{c.x,c.y,c.lookX,c.lookY,c.gas,c.brake,c.lift,false,c.lamp};
        out.parkBrake=c.allBrake;
        if(c.allBrake)out.forward=out.reverse=0;
        if(c.hitch&&std::abs(c.y)>.64f)out.coupler=true;
        else if(c.differential){
            out.coupler=true;out.ly=0;out.lx=double(c.differential)-2.;
        }
        return out;
    }
};

// Common running gear. Implements and their loads are outside this definition.
struct TractorChassis {
    struct Wheel {double side,axle,radius,width,stiffness,staticDeflection;};
    static constexpr Wheel frontTyre{.826,1.14,.477,.32,660000.,.020};
    static constexpr Wheel rearTyre{.847,-1.03,.70,.497,880000.,.023};
    static constexpr double wheelbase=frontTyre.axle-rearTyre.axle;
    double x{},z{},height{},yaw{},pitch{},roll{},speed{},steering{},spin[4]{},deflection[4]{};
    bool lock[3]{};
    static double Differential(double l,double r,bool locked){return locked?l+r:2.*std::min(l,r);}
};
struct MunicipalDynamics : TractorChassis {
    static constexpr double R=std::numbers::pi/180.,parkX=70.,parkZ=38.;
    struct Point {
        double x,f,h;
        Point operator+(Point b)const{return{x+b.x,f+b.f,h+b.h};}
        Point operator-(Point b)const{return{x-b.x,f-b.f,h-b.h};}
        Point operator*(double s)const{return{x*s,f*s,h*s};}
        Point Yaw(double degrees)const{
            const auto a=degrees*R;
            return {x*cos(a)+f*sin(a),f*cos(a)-x*sin(a),h};
        }
        Point Arm(double length,double rise,double degrees)const{
            const auto a=degrees*R;
            return {x,f+length*cos(a)-rise*sin(a),h+length*sin(a)+rise*cos(a)};
        }
    };
    static constexpr Point A{0,-.12,1.63},C{0,-1.96,.86};
    struct Payload {
        double volume{},mass{};
        Matter::SoilHistory mix{};
        void Load(Matter::SoilColumn c,double area){
            auto h=c.history;
            const double v=area*c.thicknessM;
            if(v<=0.)return;
            mix=Matter::MixSoilHistory(mix,volume,h,v);
            volume+=v;
            mass+=v*Matter::MaterialForHistory(Matter::ReceptionMud,h).bulkDensityKgM3;
        }
    };
    Payload front{},rear{};
    MunicipalDynamics(){x=parkX;z=parkZ;}
    double legAngle[2]{134.,134.};
    bool supported[2]{};
    static constexpr double ratedLiftKg=2495.,ratedReachM=4.35;
    double LiftLimit()const{
        // Lift is constrained both by pressure at the loader cylinders
        // and the restoring moment about the front tyre contact line.
        const double restoring=7320.*(wheelbase-.94)-(box?900.*3.35:0.);
        return std::min(ratedLiftKg,.80*restoring/std::max(.1,B().f+.40-frontTyre.axle));
    }
    double lift=-22,tilt=4,plowYaw{},boom=65,stick=77,curl=-30,swing{},grader=.68;
    double seat{},legs{},door[2]{},window{},wipe{},rpm=800,pressure{},shock{},shockAge{},resistance{};
    bool flipped{},blade{},box{},open[2]{},vent{},wiper{};
    unsigned strike{};
    double valve[8]{};
    bool stopped[8]{};
    Point B()const{return A.Arm(2.93,0,lift);}
    Point D()const{return C.Arm(-2.82,0,-boom);}
    Point E()const{return D().Arm(-2.03,0,stick);}
    Point Swing(Point p)const{return C+(p-C).Yaw(swing);}
    Point Teeth()const{return Swing(E().Arm(.66,-.9,curl));}
    Point Edge()const{return blade?B()+Point{0,.42,-.40}.Yaw(plowYaw):B().Arm(1.07,-.40,tilt);}
    Matter::Tangent2 Chart(Point p)const{
        p=p.Yaw(yaw/R);return {x+p.x,z+p.f};
    }
    double Y(Point p)const{return height+p.h+p.f*sin(pitch)+p.x*sin(roll);}
    static double Approach(double a,double b,double step){return a+std::clamp(b-a,-step,step);}
    bool Parked()const{return std::abs(speed)<.045&&std::hypot(x-parkX,z-parkZ)<1.75&&cos(yaw)>.90;}
    void Buttons(MunicipalCommand c){
        if(c.seat&&!box&&std::abs(speed)<.045){flipped=!flipped;speed=0;}
        if(c.coupler){
            if(std::abs(c.ly)>.64){
                if(Parked()&&!flipped&&seat==0&&legs==0){
                    if(c.ly>0&&front.volume<1.e-7&&lift< -12){blade=!blade;tilt=4;plowYaw=0;}
                    if(c.ly<0&&rear.volume<1.e-7)box=!box;
                }
            }else{
                const auto i=c.lx<-.5?0:c.lx>.5?2:1;
                lock[i]=!lock[i];
            }
        }
        if(c.cab){
            if(c.ly<-.5)vent=!vent;
            else if(std::abs(c.lx)>.5){auto i=c.lx>0?1:0;open[i]=!open[i];}
            else wiper=!wiper;
        }
    }
    void Axis(int i,double& angle,double command,double rate,double lo,double hi,double dt){
        auto& v=valve[i];
        v+=(command-v)*(1.-exp(-dt/.081));
        if(std::abs(v)<.001)v=0;
        const double requested=angle+v*rate*dt;
        angle=std::clamp(requested,lo,hi);
        const bool stop=angle!=requested&&std::abs(v)>.08;
        if(stop&&!stopped[i]){++strike;shock=std::abs(v);shockAge=0.;}
        stopped[i]=stop;
        pressure=std::max(pressure,stop?1.:.55*std::abs(v));
    }
    // Equivalent tyre springs. The chassis has no suspension travel.
    void Drive(EarthSoilAdmission::Region& region,MunicipalCommand c,double dt,bool mobile){
        const double mass=7320.+front.mass+rear.mass-(box?900.:0.);
        const double fraction=std::clamp((7320.*.94+front.mass*(B().f+1.4)+rear.mass*(Teeth().f+1.03)
            +(box?1760.:0.))/(mass*2.17),.04,.98);
        const double lateral=(speed*speed*tan(steering)/2.17*.94/9.81+rear.mass*Teeth().x/mass)/1.68;
        double ground[4],limit[4];
        for(int i=0;i<4;++i){
            const bool fore=i<2;
            const double s=i%2?1.:-1.;
            const auto tyre=fore?frontTyre:rearTyre;
            const auto p=Chart({s*tyre.side,tyre.axle,0});
            const auto key=region.patch.Key(p);
            const auto h=region.patch.Read(key);
            const double legLoad=!fore&&supported[i%2]?.76*legs:0.;
            const double n=mass*9.81*(fore?fraction:1.-fraction)*std::clamp(.5-s*lateral,0.,1.)*(1.-legLoad);
            deflection[i]=std::clamp(n/tyre.stiffness,.001,.082);
            ground[i]=region.soil.Height(p)+tyre.staticDeflection-deflection[i];
            double grip=.86;
            if(h.thicknessM>.001){
                const auto m=region.patch.BearingMaterial(h,Matter::ReceptionMud);
                const auto& mix=Matter::SoilPatch::ActiveHistory(h);
                const double chord=2.*sqrt(deflection[i]*(2.*tyre.radius-deflection[i]));
                const auto b=Matter::SolveSoilBearing(m,mix,n,tyre.radius,tyre.width,chord);
                ground[i]-=std::min({h.thicknessM,b.sinkageM,tyre.radius*.58});
                grip=std::clamp(m.peakFrictionTan*(1.-mix.excessPressureRatio),.12,.90);
            }
            if(region.patch.WaterDepth(key)>.03)grip*=.45;
            limit[i]=n*grip;
        }
        if(legs>0.){
            for(int i=0;i<2;++i){
                // Each shoe seeks the local surface independently. A drop
                // beyond cylinder travel leaves the corresponding side free.
                const double side=i?1.:-1.;
                const Point foot{side*(.696+1.09*sin(legAngle[i]*R)),-1.76,0};
                const double required=(region.soil.Height(Chart(foot))+.064-Y(foot)-.829)/1.09;
                legAngle[i]=std::clamp(acos(std::clamp(required,-1.,1.))/R,85.,154.);
                supported[i]=required>=cos(154.*R)&&required<=cos(85.*R);
            }
        }else supported[0]=supported[1]=false;
        const double available=Differential(Differential(limit[0],limit[1],lock[0]),
            Differential(limit[2],limit[3],lock[2]),lock[1]);
        double target=0;for(auto g:ground)target+=g*.25;
        height=Approach(height,target,dt*2.6);
        pitch=Approach(pitch,atan((ground[0]+ground[1]-ground[2]-ground[3])/4.34),dt*1.25);
        roll=Approach(roll,atan((ground[1]+ground[3]-ground[0]-ground[2])/3.35),dt*1.25);
        if(!mobile){speed=0;return;}
        steering=Approach(steering,.54*c.lx,1.65*dt);
        const double pedal=c.forward-c.reverse;
        const double thrust=std::min({available,38500.,53550./std::max(.5,std::abs(speed))});
        const double accel=(pedal*thrust-mass*9.81*sin(pitch))/mass;
        speed=std::clamp(speed+accel*dt,-4.,9.5);
        speed=Approach(speed,0.,dt*(.19+resistance/mass+(std::abs(pedal)<.04?1.5:0.)));
        const double turn=speed*tan(steering)/2.17;
        yaw+=turn*dt;
        x+=sin(yaw)*speed*dt;z+=cos(yaw)*speed*dt;
        // This lab machine stays in the 128 m material chart.
        if(x<9||x>119||z<9||z>119){x=std::clamp(x,9.,119.);z=std::clamp(z,9.,119.);speed=0;}
        for(int i=0;i<4;++i)
            spin[i]-=(speed-(i%2?1.:-1.)*.84*turn*(lock[i<2?0:2]?0.:1.))*dt/((i<2?.477:.70)-deflection[i]);
    }
    void Cut(EarthSoilAdmission::Region& r,Point tip,double width,double angle,double stroke,
             double dt,Payload* payload,bool back,bool dump){
        const auto across=Point{1,0,0}.Yaw(angle);
        if((!dump&&stroke<.00001)||(dump&&(!payload||payload->volume<=0.)))return;
        const double step=r.patch.CellSize(),area=step*step;
        const int n=int(std::ceil(width/step));
        const double capacity=back?.20:.89,kg=back?1120.:LiftLimit();
        const double force=back?29000.:41500.;
        const double heightAtTip=Y(tip);
        double work=0;
        if(dump&&payload&&payload->volume>0.){
            const double v=std::min(payload->volume,dt*capacity*1.6);
            for(int i=0;i<n;++i){
                auto p=Chart(tip+across*((i+.5)*width/n-width*.5));
                r.patch.Deposit(r.patch.Key(p),{v/(area*n),payload->mix});
            }
            payload->mass*=1.-v/payload->volume;payload->volume-=v;
            if(payload->volume<1.e-10)*payload={};
            return;
        }
        for(int i=0;i<n;++i){
            const auto edge=tip+across*((i+.5)*width/n-width*.5);
            const auto p=Chart(edge);
            const auto k=r.patch.Key(p);
            // Use the donor column, not a smoothed vertex shared with
            // neighbours. Otherwise a narrow cut can mine below the teeth.
            const double buried=r.Ground(p)+r.patch.SurfaceDelta(k)-heightAtTip;
            if(buried<=0.)continue;
            const auto material=r.patch.Read(k);
            if(material.thicknessM<=0.)continue;
            const double resistancePa=Matter::SoilPatch::ActiveHistory(material).gravelFraction>.5?165000.:105000.;
            work+=resistancePa*buried*width/n;
            double depth=std::min({buried,stroke*1.55,force/(width*resistancePa)});
            if(payload)depth=std::min({depth,(capacity-payload->volume)/area,(kg-payload->mass)/(area*2150.)});
            if(depth<=0.)continue;
            const auto parcel=r.patch.Extract(k,depth);
            if(payload)payload->Load(parcel,area);
            else {
                const auto to=Chart(edge+Point{0,speed<0?-.29:.29,0}.Yaw(angle));
                r.patch.Deposit(r.patch.Key(to),parcel);
            }
        }
        resistance+=std::min(work,force);
        pressure=std::max(pressure,std::min(1.,work/force));
    }
    void Step(EarthSoilAdmission::Region& r,MunicipalCommand c,double dt){
        const auto before=Edge(),teeth=Teeth();
        shockAge+=dt;shock*=exp(-dt*14.);
        pressure=0.;
        if(c.cab||c.coupler)c.lx=c.ly=c.rx=c.ry=0;
        seat=Approach(seat,flipped?1.:0.,dt*.82);
        const bool folded=boom==65&&stick==77&&curl==-30&&swing==0;
        legs=Approach(legs,flipped||!folded?1.:0.,dt*.63);
        const bool mobile=!flipped&&seat==0&&legs==0;
        const bool digging=flipped&&seat==1&&legs==1&&supported[0]&&supported[1];
        Drive(r,c,dt,mobile&&!c.parkBrake);
        resistance=0;
        for(int i=0;i<2;++i)door[i]=Approach(door[i],open[i]?1.:0.,dt*1.1);
        window=Approach(window,vent?1.:0.,dt*.9);
        wipe=wiper?fmod(wipe+dt*5.7,2*std::numbers::pi):Approach(wipe,0.,dt*6.);
        if(mobile){
            const double load=front.mass/LiftLimit();
            const auto previousLift=lift;
            Axis(0,lift,-c.ry,23.*(1.-.29*std::min(1.,load)),-27,39,dt);
            if(lift>previousLift){
                pressure=std::max(pressure,std::min(1.,load));
                if(load>1.)lift=previousLift;
            }
            Axis(1,blade?plowYaw:tilt,blade?c.rx:-c.rx,49,blade?-28.:-58.,blade?28.:38.,dt);
            if(box)Axis(2,grader,-c.ly,.48,.22,.89,dt);
        }
        if(mobile&&Edge().h<.35){
            // A rigid apron cannot be excavated. Let the linkage ride up
            // instead of drawing the teeth through the pavement.
            const auto edge=Edge();
            const auto at=Chart(edge);
            const auto bed=r.Ground(at)+r.patch.SurfaceDelta(r.patch.Key(at))-r.patch.Read(r.patch.Key(at)).thicknessM;
            if(Y(edge)<bed-.006){
                lift=std::min(39.,lift+(bed-Y(edge))/(2.93*cos(lift*R)*R));
                if(c.ry>.1)pressure=1.;
            }
        }
        if(digging){
            const double oldBoom=boom,oldStick=stick,oldCurl=curl,oldSwing=swing;
            Axis(3,swing,c.lx,41,-89,89,dt);
            Axis(4,stick,-c.ly,42,2,103,dt);
            Axis(5,boom,-c.ry,26,-47,69,dt);
            Axis(6,curl,-c.rx,64,-103,62,dt);
            const auto at=Chart(Teeth());
            const auto floor=r.Ground(at)+r.patch.SurfaceDelta(r.patch.Key(at));
            const double depth=r.patch.Read(r.patch.Key(at)).thicknessM;
            const auto minimum=std::max(height-ratedReachM,floor-(rear.volume>=.19999?.055:depth+.01));
            if(Y(Teeth())<minimum&&Y(Teeth())<Y(teeth)){
                boom=oldBoom;stick=oldStick;curl=oldCurl;swing=oldSwing;
                pressure=1.;
            }
        }else if(!flipped&&!folded){
            boom=Approach(boom,65,29*dt);stick=Approach(stick,77,41*dt);
            curl=Approach(curl,-30,55*dt);swing=Approach(swing,0,40*dt);
            pressure=.65;
        }
        if(legs>0&&legs<1)pressure=.6;
        const auto travel=[](Point p){return std::hypot(p.x,p.f,p.h);};
        if(mobile){
            Cut(r,Edge(),blade?2.5:2.08,blade?plowYaw:0.,travel(before-Edge())+std::max(0.,speed)*dt,
                dt,blade?nullptr:&front,false,!blade&&tilt<-32.);
            if(box)Cut(r,{0,-2.39,grader-.42},2.21,0,std::abs(speed)*dt,dt,nullptr,true,false);
        }
        if(digging)Cut(r,Teeth(),.61,swing,travel(teeth-Teeth()),dt,&rear,true,curl<-68.);
        const double pedal=mobile?std::abs(c.forward-c.reverse):0.;
        const double goal=800.+1400.*std::max(pedal,.84*pressure)-130.*std::min(1.,resistance/38000.);
        rpm+=(goal-rpm)*(1.-exp(-dt/.27));
    }
};
}
