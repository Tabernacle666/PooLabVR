#pragma once
#include "EarthSoilAdmission.h"
#include "SoilWheel.h"
#include <numbers>

namespace OASIS::VehicleLab {
struct MunicipalCommand {
    double lx{},ly{},rx{},ry{},forward{},reverse{};
    bool seat{},coupler{},cab{};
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
    Payload front{},rear{},pads[2]{};
    unsigned endStops{},discharge[2]{};
    double biteDelay[2]{};
    double PadAngle(int i)const{return box?134.:13.+(legAngle[i]-13.)*legs;}
    Point Pad(int i)const{
        const auto a=PadAngle(i)*R;
        return {(i?1.:-1.)*(.696+1.09*sin(a)),-1.76,.829+1.09*cos(a)};
    }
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
    bool atDepot=true;
    double depotX=parkX,depotZ=parkZ,depotYaw{};
    bool Parked()const{return atDepot&&std::abs(speed)<.045&&std::hypot(x-depotX,z-depotZ)<1.75&&cos(yaw-depotYaw)>.90;}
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
        if(stop&&!stopped[i]){endStops|=1u<<i;++strike;shock=std::abs(v);shockAge=0.;}
        stopped[i]=stop;
        pressure=std::max(pressure,stop?1.:.55*std::abs(v));
    }
    Matter::SoilWheelState wheels[4];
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
            ground[i]=region.Space(p,height+tyre.radius).floor+tyre.staticDeflection-deflection[i];
            const double chord=2.*sqrt(deflection[i]*(2.*tyre.radius-deflection[i]));
            double length=chord,grip=.86;
            if(h.thicknessM>.001){
                const auto m=region.patch.BearingMaterial(h,Matter::ReceptionMud);
                const auto& mix=Matter::SoilPatch::ActiveHistory(h);
                const auto b=Matter::SolveSoilBearing(m,mix,n,tyre.radius,tyre.width,chord);
                length=std::clamp(b.contactLengthM,chord,tyre.radius*1.3);
                grip=std::clamp(m.peakFrictionTan*(1.-mix.excessPressureRatio),.12,.90);
            }
            // Resolve the whole contact patch, including a shoulder entering
            // a bank before the hub does. The rear axle is the turning origin.
            const double turn=speed*tan(steering)/wheelbase;
            const double along=speed-turn*s*tyre.side,across=turn*(tyre.axle-rearTyre.axle);
            const double angle=yaw+(fore?steering:0.);
            const double dx=sin(angle),dz=cos(angle);
            const Matter::Tangent2 velocity{sin(yaw)*along+cos(yaw)*across,cos(yaw)*along-sin(yaw)*across};
            const double rolling=velocity.x*dx+velocity.y*dz;
            const double peripheral=lock[fore?0:2]?speed:rolling;
            bool soft=h.thicknessM>0.;
            if(!soft)for(double u:{-.5,.5})for(double v:{-.5,.5}){
                const auto k=region.patch.Key({p.x+u*length*dx+v*tyre.width*dz,p.y+u*length*dz-v*tyre.width*dx});
                soft|=region.patch.Read(k).thicknessM>0.;
            }
            Matter::SoilWheelResult contact{};
            if(soft&&!region.Lower(p,height+tyre.radius)){
                contact=Matter::StepSoilWheel(region.patch,Matter::ReceptionMud,wheels[i],p,
                    std::atan2(dz,dx),length,tyre.width,.04,n,velocity,peripheral,dt,&region.mobility);
                // StepSoilWheel already subtracts the depression in the bed.
                ground[i]-=std::min(contact.sinkageM,tyre.radius*.58);
            }else wheels[i].contacts.clear();
            const double slip=std::hypot(velocity.x-dx*peripheral,velocity.y-dz*peripheral);
            constexpr unsigned wheelOrder[]{0,3,1,2};
            region.MachineTracks().Observe(wheelOrder[i],p,{dx,dz},-spin[i]-.5*std::numbers::pi,
                tyre.radius,length,contact.sinkageM,slip,std::abs(rolling),n>0.);
            if(mobile)spin[i]-=peripheral*dt/(tyre.radius-deflection[i]);
            if(region.patch.WaterDepth(key)>.03)grip*=.45;
            limit[i]=n*grip;
        }
        if(legs>0.){
            for(int i=0;i<2;++i){
                // Each shoe seeks the local surface independently. A drop
                // beyond cylinder travel leaves the corresponding side free.
                const double side=i?1.:-1.;
                const Point foot{side*(.696+1.09*sin(legAngle[i]*R)),-1.76,0};
                const double required=(region.Space(Chart(foot),height+rearTyre.radius).floor+.064-Y(foot)-.829)/1.09;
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
        const double dx=sin(yaw)*speed*dt,dz=cos(yaw)*speed*dt;
        if(!region.tunnels.empty()){
            for(const auto tyre:{frontTyre,rearTyre})for(double sign:{-1.,1.}){
                auto q=Chart({sign*tyre.side,tyre.axle,0});
                const auto before=region.Space(q,height+tyre.radius);
                q.x+=dx;q.y+=dz;
                const auto space=region.Space(q,height+tyre.radius);
                if((space.floor>height+tyre.radius&&before.floor<=height+tyre.radius)||
                    space.roof<height+2.27){speed=0.;return;}
            }
        }
        x+=dx;z+=dz;

    }
    using Region=EarthSoilAdmission::Region;
    WorldPoint Vector(const Region& r,Point v)const{
        v=v.Yaw(yaw/R);
        return r.east*v.x+r.north*v.f+r.up*v.h;
    }
    void Burst(EarthSoilAdmission& earth,Region& r,Point tip,Point direction,const Matter::SoilHistory& h,double energy){
        const auto q=Chart(tip);
        const auto at=r.Position(q,std::max(Y(tip),r.Space(q,Y(tip)).floor)+.025);
        (void)direction;
        const double dry=h.gravelFraction+h.dryEarthFraction+h.sandFraction;
        const double radius=(.055+.038*energy)*(1.+dry);
        if(h.snowFraction>0.)earth.Mist(at,.20+.24*dry,radius);
    }
    // Account for a parcel exactly once. The soil solver owns its flight,
    // impact, redistribution and any crossing into another terrain patch.
    void Shed(EarthSoilAdmission& earth,Region& r,Point tip,Point velocity,Payload& load,double amount){
        const double v=std::min(load.volume,amount);
        if(v<=0.)return;
        auto q=Chart(tip);
        auto* receiver=earth.Resolve(r,q);
        if(!receiver)return;
        const auto space=receiver->Space(q,Y(tip));
        const double level=std::max(Y(tip),space.floor+.02+std::cbrt(.239*v));
        double delivered=v;
        if(receiver->Lower(q,Y(tip))){
            const double cell=receiver->patch.CellSize();
            delivered=receiver->Backfill(receiver->patch.Key(q),Y(tip),v/(cell*cell))*cell*cell;
            if(delivered<=0)return;
        }else{
            velocity.f+=speed;
            if(!earth.Launch(receiver->Position(q,level),Vector(r,velocity),v,load.mix)){
                const double cell=receiver->patch.CellSize();
                receiver->patch.Deposit(receiver->patch.Key(q),{v/(cell*cell),load.mix});
            }
        }
        load.mass*=1.-delivered/load.volume;load.volume-=delivered;
        if(load.volume<1.e-12)load={};
    }
    void Shoes(EarthSoilAdmission& earth,Region& r,bool down){
        if(down&&!supported[0]&&!supported[1])return;
        ++strike;shockAge=0.;shock=down?.72:.94;
        const double step=r.patch.CellSize();
        for(int i=0;i<2;++i){
            const double side=i?1.:-1.;
            auto& pad=pads[i];
            const auto foot=Pad(i);
            if(down){
                if(!supported[i])continue;
                const auto q=Chart(foot);
                if(r.Lower(q,height+rearTyre.radius))continue;
                // Press a shallow layer into the shoe. Cohesive soil and
                // snow stick through the lift, dry grit mostly flies off.
                for(int a=-1;a<=1;++a)for(int b=-1;b<=1;++b){
                    const auto at=Chart(foot+Point{a*step,b*step,0});
                    const auto k=r.patch.Key(at);
                    const auto c=r.patch.Read(k);
                    if(c.thicknessM<=0.||std::abs(r.soil.Height(at)-r.soil.Height(q))>.09)continue;
                    pad.Load(r.patch.Extract(k,std::min(.012,Matter::SoilPatch::ActiveDepth(c))),step*step);
                }
                if(pad.volume<=0.)continue;
                const auto& h=pad.mix;
                const double loose=h.gravelFraction+h.dryEarthFraction+h.sandFraction;
                Burst(earth,r,foot,{side,0,0},h,1.65);
                Shed(earth,r,foot,{side*1.35,-.32,1.26},pad,pad.volume*(.19+.70*loose+.21*h.snowFraction));
            }else if(pad.volume>0.){
                Burst(earth,r,foot,{side,0,0},pad.mix,1.1);
                Shed(earth,r,foot,{side*.76,-.28,.26},pad,pad.volume*.62);
                Shed(earth,r,foot,{side*1.15,.22,.08},pad,pad.volume);
            }
        }
    }
    void Jolt(EarthSoilAdmission& earth,Region& r,Point tip,Payload& load,bool back){
        if(load.volume<=0.)return;
        const auto direction=Point{0,back?-1.:1.,0}.Yaw(back?swing:0.);
        Burst(earth,r,tip,direction,load.mix,.7+2.2*shock);
        const double amount=std::min(load.volume*.025,(back?.0009:.002)*shock);
        for(double side:{-1.,1.})
            Shed(earth,r,tip+Point{side*(back?.16:.67),0,0}.Yaw(back?swing:0.),
                direction*(.48+shock)+Point{side*.64,0,shock},load,amount*.5);
    }
    void Cut(EarthSoilAdmission::Region& r,Point tip,double width,double angle,double stroke,
             double dt,Payload* payload,bool back,bool dump,EarthSoilAdmission* world=nullptr){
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
            if(world){
                // Walk the lip in a low-discrepancy sequence, one packet per substep.
                const double u=std::fmod(++discharge[back]*.61803398875,1.)-.5;
                Shed(*world,r,tip+across*(u*width),Point{u*.4,back?-.65:.65,-.38}.Yaw(angle),*payload,v);
                return;
            }
            for(int i=0;i<n;++i){
                auto p=Chart(tip+across*((i+.5)*width/n-width*.5));
                r.patch.Deposit(r.patch.Key(p),{v/(area*n),payload->mix});
            }
            payload->mass*=1.-v/payload->volume;payload->volume-=v;
            if(payload->volume<1.e-10)*payload={};
            return;
        }
        Payload bite{};
        const bool sample=world&&biteDelay[back]<=0.;
        Point source{};
        for(int i=0;i<n;++i){
            const auto edge=tip+across*((i+.5)*width/n-width*.5);
            auto p=Chart(edge);
            auto* owner=world?world->Resolve(r,p):&r;
            if(!owner)continue;
            auto& patch=owner->patch;
            const auto k=patch.Key(p);
            const double top=owner->soil.Height(p);
            const double buried=top-heightAtTip;
            if(buried<=0.)continue;
            const auto material=patch.Read(k);
            // The cutting lip can enter below the exterior column. Use the actual
            // bucket span, not the overburden, for this substep's vertical swept band.
            const double span=back?std::hypot(.66,.9):std::hypot(1.07,.40);
            if(payload&&(buried>material.thicknessM||owner->tunnels.contains(k))){
                const double resistancePa=165000.; // Urbanisme fragment/gravel resistance
                const double density=Matter::Gravel.bulkDensityKgM3;
                const double room=std::min({stroke,force/(width*resistancePa),
                    (capacity-payload->volume)/area,(kg-payload->mass)/(area*density)});
                if(room<=0.)continue;
                const double amount=owner->Bore(k,heightAtTip,heightAtTip+span,top,room);
                if(amount>0.){
                    Matter::SoilColumn parcel{};
                    parcel.thicknessM=amount;parcel.history.gravelFraction=1.;
                    payload->Load(parcel,area);
                    if(sample)bite.Load(parcel,area);
                    work+=resistancePa*amount*width/n;
                    if(sample)source=source+edge*amount;
                }
                continue;
            }
            if(owner->Lower(p,heightAtTip))continue;
            const double depth=Matter::SoilPatch::ActiveDepth(material);
            if(depth<=0.)continue;
            const auto& h=Matter::SoilPatch::ActiveHistory(material);
            const double snow=h.snowFraction;
            const double resistancePa=std::lerp(h.gravelFraction>.5?165000.:105000.,12000.,snow);
            work+=resistancePa*std::min(buried,depth)*width/n;
            const double cut=std::min({buried,stroke*(1.55+3.*snow),force/(width*resistancePa),depth});
            double taken=0.;
            if(payload){
                const double room=std::min({cut,(capacity-payload->volume)/area,(kg-payload->mass)/(area*2150.)});
                if(room>0.){
                    const auto parcel=patch.Extract(k,room);
                    payload->Load(parcel,area);
                    taken=parcel.thicknessM;
                    if(sample)bite.Load(parcel,area);
                }
            }
            // A full loader still ploughs the exposed snow layer. Do not
            // pull up the gravel under it or cut a second layer in this pass.
            if(cut>taken&&(!payload||(!back&&snow>.5&&speed>0.))){
                const double side=(i+.5)*2./n-1.;
                auto to=Chart(edge+Point{snow*.38*side,speed<0?-.29:.29,0}.Yaw(angle));
                auto* dst=world?world->Resolve(r,to):&r;
                if(dst&&dst->patch.InMatterDomain(dst->patch.Key(to))){
                    const auto parcel=patch.Extract(k,cut-taken);
                    dst->patch.Deposit(dst->patch.Key(to),parcel);
                    taken+=parcel.thicknessM;
                    if(sample)bite.Load(parcel,area);
                }
            }
            if(sample)source=source+edge*taken;
        }
        if(world&&bite.volume>1.e-7){
            source=source*(area/bite.volume);
            const auto dir=Point{0,back?-1.:1.,0}.Yaw(angle);
            const double energy=std::clamp(stroke/dt,.45,4.);
            Burst(*world,r,source,dir,bite.mix,energy);
            if(payload)Shed(*world,r,source,dir*.83+Point{.47,0,.62},*payload,std::min(.00032,bite.volume*.06));
            biteDelay[back]=.085;
        }
        resistance+=std::min(work,force);
        pressure=std::max(pressure,std::min(1.,work/force));
    }
    void Step(EarthSoilAdmission::Region& r,MunicipalCommand c,double dt,EarthSoilAdmission* world=nullptr){
        endStops=0;
        for(auto& t:biteDelay)t-=dt;
        const double oldLegs=legs;
        const auto before=Edge(),teeth=Teeth();
        shockAge+=dt;shock*=exp(-dt*14.);
        pressure=0.;
        if(c.cab||c.coupler)c.lx=c.ly=c.rx=c.ry=0;
        seat=Approach(seat,flipped?1.:0.,dt*.82);
        const bool folded=boom==65&&stick==77&&curl==-30&&swing==0;
        legs=Approach(legs,flipped||!folded?1.:0.,dt*.63);
        const bool mobile=!flipped&&seat==0&&legs==0;
        const bool digging=flipped&&seat==1&&legs==1&&supported[0]&&supported[1];
        Drive(r,c,dt,mobile);
        if(world&&legs!=oldLegs&&(legs==1.||legs==0.))Shoes(*world,r,legs==1.);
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
            const auto edge=Edge();
            auto at=Chart(edge);
            auto* owner=world?world->Resolve(r,at):&r;
            if(!owner){owner=&r;at=Chart(edge);}
            const auto k=owner->patch.Key(at);
            const auto column=owner->patch.Read(k);
            const auto bed=owner->Space(at,height+frontTyre.radius).floor-column.thicknessM;
            if((blade||front.volume>=.89)&&Y(edge)<bed-.006){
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
            auto at=Chart(Teeth());
            auto* owner=world?world->Resolve(r,at):&r;
            if(!owner){owner=&r;at=Chart(Teeth());}
            const auto floor=owner->Space(at,Y(Teeth())).floor;
            const auto minimum=rear.volume>=.19999?std::max(height-ratedReachM,floor-.055):height-ratedReachM;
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
        if(world&&(endStops&3u)&&!blade)Jolt(*world,r,Edge(),front,false);
        if(world&&(endStops&0x78u)&&!box)Jolt(*world,r,Teeth(),rear,true);
        const auto travel=[](Point p){return std::hypot(p.x,p.f,p.h);};
        if(mobile){
            Cut(r,Edge(),blade?2.5:2.08,blade?plowYaw:0.,travel(before-Edge())+std::max(0.,speed)*dt,
                dt,blade?nullptr:&front,false,!blade&&tilt<-32.,world);
            if(box)Cut(r,{0,-2.39,grader-.42},2.21,0,std::abs(speed)*dt,dt,nullptr,true,false,world);
        }
        if(digging)Cut(r,Teeth(),.61,swing,travel(teeth-Teeth()),dt,&rear,true,curl<-68.,world);
        const double pedal=mobile?std::abs(c.forward-c.reverse):0.;
        const double goal=800.+1400.*std::max(pedal,.84*pressure)-130.*std::min(1.,resistance/38000.);
        rpm+=(goal-rpm)*(1.-exp(-dt/.27));
    }
};
}
