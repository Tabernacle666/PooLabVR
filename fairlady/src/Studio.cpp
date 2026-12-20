#include "Studio.h"
#include <algorithm>
#include <cmath>


namespace fairlady::studio {
namespace {
constexpr float pi=3.14159265f,tau=2*pi,rate=48000;
float unit(float x){return std::clamp(x,0.f,1.f);}
float wrap(float x){return x-std::floor(x);}
float db(float x){return std::pow(10.f,x*.05f);}
float smooth(float& x,float target,float k){return x+=k*(target-x);}
float helm(float c,float mm,float litres,float neck){
    float d=mm*.001f;
    return c/tau*std::sqrt(.25f*pi*d*d/(litres*.001f*(neck+.85f*d)));
}
}
float Spec::Litres()const{return displacement>0?displacement:.25f*pi*bore*bore*stroke*Count()*1.e-6f;}
float Spec::Torque(float speed)const{
    if(speed<=rpm.front())return torque.front();
    for(int i=1;i<10;i++)if(speed<=rpm[i])
        return std::lerp(torque[i-1],torque[i],(speed-rpm[i-1])/(rpm[i]-rpm[i-1]));
    return torque.back();
}
float Spec::Primary(int cylinder)const{
    if(!equal)return tube[cylinder];
    float sum=0;
    for(int i=0;i<Count();i++)sum+=tube[i];
    return sum/Count();
}
float Spec::Patch(int i)const{
    const float newtons=mass*9.81f*(i?1-loadFront:loadFront)/(i?(rearContacts?rearContacts:diesel?4:2):2);
    return newtons/(pressure*width*.85f);
}
Spec Factory(bool diesel){
    Spec s;
    s.diesel=s.automatic=diesel;
    if(!diesel){
        s.bore=92;s.stroke=75;s.compression=8;s.idle=750;s.limit=7000;s.flywheel=.28f;
        s.burn=55;s.spread=.022f;s.blockHz=184;s.loss=.31f;
        s.order={1,3,2,4,5,6};
        s.tube={.39f,1.23f,.46f,1.31f,0,0};
        s.valve=122;s.diameter=39;s.collector=1.8f;s.turbine=.58f;
        s.inlet=.31f;s.mouth=65;s.plenum=3.2f;s.boost=.92f;s.spool=.24f;
        s.down=1.02f;s.can=.51f;s.absorb=.42f;s.pipe=1.48f;s.boreOut=60;
        s.ratios={3.454f,1.947f,1.366f,.972f,.738f};
        s.axle=3.9f;s.shift=.32f;s.mass=1395;s.drag=.7f;
        s.radius=.306f;s.width=205;s.pressure=220;s.blocks=68;s.pattern=.085f;
        s.loadFront=.592f;s.glazing=.78f;s.seal=.82f;s.bodyHz=93;s.mount=44;
        s.coupling=.09f;s.wind=.25f;s.seat=.18f;s.impact=.22f;
        s.rpm={750,1500,2200,2800,3400,4000,5000,5500,6000,7000};
        s.torque={90,137,179,223,270,294,284,278,269,222};
    }
    for(int i=0;i<tracks;i++){
        auto& t=s.strips[i];
        t.route=i==Tail?Rear:i==Box||i==Shell?Structure:i==Tread?Outside:Nose;
        t.pan=i==Tail?-.19f:i==Intake?.17f:i==Rotor?.27f:i==Box?.06f:0;
    }
    if(diesel){
        s.strips[Injection].gain=5;
        s.strips[Block].gain=2;
        s.strips[Tail].gain=-3;
        s.master=-9.6f;
    }else{
        s.strips[Tail].gain=5;
        s.strips[Block].gain=3;
        s.strips[Shell].gain=-4;
        s.master=2;
    }
    return s;
}

// Net torque is a measured/full-boost envelope, not a second torque multiplier.
// The AT governor sees output speed. The 5MT has driver-assisted clutch and shifts.
void Motion::Step(const Spec& s,float dt,float gas,float stop,float slope,float dyno,float combustion){
    dt=std::clamp(dt,.00001f,.01f);pedal=unit(gas);brake=unit(stop);grade=slope;
    if(!rpm)rpm=s.idle;
    const float rad=tau/60,output=speed*s.axle/(s.radius*rad);
    hold=std::max(0.f,hold-dt);change=std::max(0.f,change-dt);
    if(hold==0 && change==0){
        int next=gear;
        if(s.automatic){
            constexpr float up[]{625,1022.5f,1665},lo[]{300,650,850},down[]{550,920,1490},dl[]{205,555,665};
            if(gear<4&&output>=std::lerp(lo[gear-1],up[gear-1],pedal*pedal))next++;
            else if(gear>1&&output<std::lerp(dl[gear-2],down[gear-2],pedal*pedal)
                &&output*s.ratios[gear-2]<s.limit*.95f)next--;
        }else{
            float coupled=output*s.ratios[gear-1];
            if(gear<5&&coupled>s.limit*(.44f+.48f*pedal))next++;
            else if(gear>1&&coupled<s.limit*(.15f+.28f*pedal)&&output*s.ratios[gear-2]<.78f*s.limit)next--;
        }
        if(next!=gear){last=gear;gear=next;change=s.shift;hold=s.shift+.42f;}
    }
    float u=unit(1-change/s.shift);
    float ratio=std::lerp(s.ratios[last-1],s.ratios[gear-1],u*u*(3-2*u));
    shaft=output*ratio;
    const float sr=shaft/std::max(1.f,rpm);
    float pumpTorque=0,outTorque=0;
    float request=pedal;
    if(s.automatic){
        float a=std::min(shaft,rpm)/std::max(rpm,shaft);
        float k=a<.8f?1-.305f*a:a<.915f?.756f-1.66f*(a-.8f):
            a<.97f?.565f-5.545f*(a-.915f):8.667f*(1-a);
        float n=std::max(shaft,rpm)/s.stall;
        pumpTorque=(sr>1?-1.f:1.f)*n*n*k;
        outTorque=pumpTorque*(1+.72f*unit(1-sr/.8f));
        clutch=0;
    }else{
        float bite=unit((rpm-s.idle-120)/1550+shaft/(s.idle*2.4f));
        if(request<.03f&&shaft<s.idle*.7f)bite=0;
        if(brake>.15f&&shaft<s.idle*1.1f)bite=0;
        if(change>0){bite*=unit((u-.57f)*2.33f);request*=unit((u-.6f)*2.5f);}
        smooth(clutch,bite,1-std::exp(-dt*35));
        // At full engagement, match the two inertias within the next step.
        const float wheelInertia=s.mass*std::pow(s.radius/(ratio*s.axle),2.f);
        const float sync=rad/(dt*(1/s.flywheel+.85f/wheelInertia));
        const float demand=std::lerp(1.5f,sync,unit((clutch-.92f)*12.5f))*(rpm-shaft);
        pumpTorque=outTorque=clutch*std::clamp(demand,-440.f,440.f);
    }
    slip=1-sr;
    const float available=s.Torque(rpm);
    const float friction=(s.diesel?45.f:12.f)+rpm*(s.diesel?.014f:.005f);
    const float target=std::sqrt(std::lerp(s.idle*s.idle,s.limit*s.limit,request));
    const float command=s.diesel?friction+std::max(0.f,pumpTorque)+1.7f*(target-rpm):
        request*(available+friction)+std::max(0.f,(s.idle+30-rpm)*.58f);
    const float rack=unit(command/(available+friction))*unit((s.limit+70-rpm)/90);
    const float charge=unit(rpm/(s.diesel?1550.f:3450.f));
    const float want=s.boost*charge*charge*rack;
    smooth(boost,want,1-std::exp(-dt/(want>boost?s.spool:.095f)));
    rotor=std::sqrt(unit(boost/(s.boost+.001f)))*(s.diesel?105000:138000);
    const float fill=(1+boost)/(1+s.boost*charge*charge);
    float indicated=combustion>=0?(available+friction)*combustion:(available+friction)*rack*fill;
    if(rpm<s.idle+100)indicated=std::max(indicated,friction+std::max(0.f,pumpTorque)+.5f*(s.idle-rpm));
    torque=indicated-friction;
    load=unit(indicated/(available+friction));
    rpm=std::clamp(rpm+(torque-pumpTorque)*dt/(s.flywheel*rad),s.idle*.75f,s.limit*1.12f);
    const float traction=std::min(outTorque*ratio*s.axle*(s.automatic?.87f:.85f)/s.radius,
        s.mass*9.81f*(s.automatic?.55f:.92f)*s.contact);
    const float resistance=9.81f*(s.rolling+slope*.01f)+.6125f*s.drag*speed*speed/s.mass;
    speed=std::max(0.f,speed+dt*((traction-dyno)/s.mass-resistance-7*brake));
    air=1.18f*s.Litres()*rpm/120*(1+boost)*.88f*(s.diesel?1.f:.16f+.84f*request);
    fuel=indicated*rpm*rad/(s.diesel?14620.f:12760.f);
    smooth(temp,360+(s.diesel?455:645)*load,1-std::exp(-dt/.38f));
}

float Synth::Noise(){
    seed^=seed<<13;seed^=seed>>17;seed^=seed<<5;
    return float(std::int32_t(seed))/2147483648.f;
}
float Synth::Delay::Tick(float x,float samples){
    samples=std::clamp(samples,1.f,2046.f);
    data[++pos&2047]=x;
    unsigned i=unsigned(samples);
    return std::lerp(data[(pos-i)&2047],data[(pos-i-1)&2047],samples-i);
}
void Synth::Mode::Tune(float hz,float damp){
    float w=tau*std::clamp(hz,10.f,15000.f)/rate,r=std::exp(-w*damp);
    a=2*r*std::cos(w);b=-r*r;k=(1-r)*std::sin(w)*2;
}
float Synth::Mode::Tick(float x){
    float v=k*x+a*y+b*z;
    z=y;y=v;
    return y;
}
void Synth::LP::Tune(float hz){k=1-std::exp(-tau*hz/rate);}

void Synth::Render(const Frame& frame,float* out,std::size_t count,Levels& levels,wiring::Ports* ports){
    const auto& s=frame.rig;const auto& f=frame.state;
    const float sound=std::sqrt(1.36f*287*std::max(295.f,f.temp));
    const int cylinders=s.Count();
    const float volume=s.Litres()/(s.externalCount?s.externalCount:cylinders);
    const float scale=std::sqrt(volume/.8f);
    const float compression=std::sqrt(s.compression/12);
    const float inletHz=helm(346,s.mouth,s.plenum,.1f);
    // Antisymmetric bending and a short-lived pressure rise at each injector.
    // Two groups of three cylinders feed one turbine, one silencer and one tail.
    if(s.diesel){
        ends.Tune(.58f*s.blockHz,.25f);cover.Tune(3.52f*s.blockHz,.125f);
        head.Tune(7.6f*s.blockHz,.16f);
        front.Tune(helm(sound,s.diameter,s.collector*.51f,.30f+s.Primary(0)),.21f);
        rear.Tune(helm(sound,s.diameter,s.collector*.49f,.14f+s.Primary(5)),.19f);
    }
    block.Tune(s.blockHz,s.loss);
    clank.Tune(s.diesel?1670:2380,.19f);
    plenum.Tune(inletHz,.26f);
    collector.Tune(helm(sound,s.diameter,s.collector,.12f),.32f);
    caseMode.Tune(s.diesel?320:570,.25f);
    body.Tune(s.bodyHz,.28f);
    mount.Tune(s.mount,.18f);
    breath.Tune(890+.014f*f.rotor,.32f);
    turbine.Tune(4800-3400*s.turbine);
    silencer.Tune(5500-4850*s.absorb);
    air.Tune(1700);road.Tune(180);tire.Tune(2600-1600*s.rubber);
    wind.Tune(730);click.Tune(2800);
    for(auto& filter:dc)filter.Tune(13);
    float delays[6]{},distance[6]{};
    for(int i=0;i<cylinders;i++){
        float m=s.Primary(i);
        delays[i]=rate*m/sound;
        distance[i]=std::exp(-.19f*m);
    }
    const bool solo=std::any_of(s.strips.begin(),s.strips.end(),[](auto& x){return x.solo;});
    const float cabin=s.outside?0.f:1-s.aperture;
    const float velocity=unit(f.speed/34);
    float gains[tracks]{},left[tracks]{},right[tracks]{};
    for(int i=0;i<tracks;i++){
        const auto& t=s.strips[i];auto& ch=channels[i];
        const bool structure=t.route==Structure, dry=t.route==Direct;
        const float insulation=dry?0:cabin*(structure?.24f:t.route==Rear?.94f:t.route==Outside?1.f:.82f);
        const float seat=dry?0.f:s.seat*(t.route==Rear?-.5f:t.route==Nose?.42f:0.f);
        const float pan=std::clamp(t.pan+seat,-1.f,1.f);
        left[i]=std::sqrt(1-pan);right[i]=std::sqrt(1+pan);
        gains[i]=t.mute||(solo&&!t.solo)?0:db(t.gain)*(1-s.seal*insulation)*(structure?.42f+.58f*cabin:1);
        ch.hp.Tune(t.hp);ch.lp.Tune(t.lp);ch.wall.Tune(18000*std::exp(-4.8f*s.glazing*insulation));
    }
    if(!initialized){rpm=f.rpm;load=f.load;lastGear=f.gear;initialized=true;}
    if(lastGear!=f.gear){bump=1;lastGear=f.gear;}
    const float patch=.5f*(s.Patch(0)+s.Patch(1));
    const float circumference=tau*s.radius,pitch=circumference/std::round(s.blocks);
    const float widthGain=std::sqrt(s.width/205);
    levels={};
    const float masterTarget=db(s.master);
    for(std::size_t j=0;j<count;j++){
        smooth(rpm,f.rpm,.00135f);smooth(load,f.load,.0015f);
        smooth(boost,f.boost,.0012f);smooth(speed,f.speed,.001f);
        smooth(brake,f.brake,.001f);smooth(shaft,f.shaft,.001f);
        const float previous=cycle;
        cycle=wrap(cycle+rpm/(120*rate));
        if(cycle<previous)for(int i=0;i<cylinders;i++)scatter[i]=Noise();
        float pressure=0,valves=0,gas=0,suction=0,rock=0,twist=0,lash=0,groups[2]{};
        float white=Noise(),low=road.Tick(white);
        float charge=std::sqrt(std::max(0.f,load));
        const float burn=s.burn*(1.11f-.24f*load);
        const float flow=unit(f.air/(s.diesel?240.f:210.f));
        for(int slot=0;slot<cylinders;slot++){
            const int id=s.order[slot]-1;
            const float age=720*wrap(cycle-float(slot)/cylinders);
            const float asym=1+s.spread*((float((id*7+2)%5)-2)*.5f+scatter[id]);
            const float side=s.diesel?(id-2.5f)*.4f:(id%2?-1.f:1.f);
            // Each pressure front excites the block and its mounts. The shorter
            // DI rise energises metal chatter. No subharmonic oscillator.
            if(age<burn*5){
                float x=age/burn;
                float front=1-std::exp(-x*(s.diesel?15.f:5.f));
                float hit=asym*charge*compression*front*std::exp(-x);
                if(s.diesel){
                    const float advance=s.rack*(.34f+.66f*load);
                    // Local attack varies with pump delivery, load and cylinder.
                    const float r=age/(3.5f+advance*(4+2*scatter[id]));
                    const float sharp=hit*std::exp(-r)*(.75f+.25f*white);
                    twist+=side*hit;
                    lash+=sharp*(1+.45f*side+advance*(.55f*scatter[id]-.22f*side));
                    hit*=1+advance*.22f*scatter[id];
                }
                pressure+=hit*(1+.18f*side);
                // First symmetric bending shape: the centre and ends
                // push in opposite directions. Order comes from the firing map.
                const float flex=s.diesel?1.8f*side*side-.84f:side;
                rock+=hit*flex;
                valves+=hit*std::exp(-x*4)*(1+white*.54f);
            }
            float exhaust=age-s.valve;
            if(exhaust<0)exhaust+=720;
            float opening=exhaust<180?(1-std::exp(-exhaust/5))*std::exp(-exhaust/(s.diesel?30.f:24.f)):0;
            const float puff=runners[id].Tick(opening*asym*(.16f+.84f*charge)*distance[id],delays[id]);
            gas+=puff;
            if(s.diesel)groups[id/3]+=puff;
            if(age>345&&age<545)suction+=std::sin((age-345)*pi/200);
        }
        float flexion=0,metal=0;
        if(s.diesel){
            const float a=front.Tick(groups[0]),b=rear.Tick(groups[1]);
            gas+=s.branches*((.74f+.48f*load)*(a-b)-.27f*gas);
            flexion=s.torsion*(1.10f*ends.Tick(twist)+1.40f*cover.Tick(twist));
            metal=s.lash*(1.65f*head.Tick(lash)+.78f*lash);
        }
        const float manifold=gas+.65f*collector.Tick(gas);
        float jet=turbine.Tick(manifold*(1-.50f*s.turbine));
        if(ports)jet=ports->Gas(jet);
        // Negative reflection of the expansion at the silencer feeds the next pulse.
        const float reflected=returnLine.Tick(reflection,s.down*rate/sound);
        float direct=down.Tick(jet+reflected,s.down*rate/sound);
        const float expansion=(s.diameter/s.boreOut)*(s.diameter/s.boreOut);
        reflection=direct*std::clamp((expansion-1)/(expansion+1),-.70f,.70f)*(1-.4f*s.absorb);
        float bounced=can.Tick(direct,2*s.can*rate/sound);
        float outlet=pipe.Tick(silencer.Tick(direct-.65f*(1-s.absorb)*bounced),s.pipe*rate/sound);
        if(ports)ports->Outlet(outlet);
        const float monitor=s.tap==1?(ports&&ports->External()?jet:manifold):s.tap==2?jet:s.tap==3?direct:outlet;
        float tail=monitor-prevJet;prevJet+=.003f*tail;
        float hit=pressure-prevBlock;prevBlock+=.003f*hit;
        float pulse=block.Tick(hit);
        float shake=mount.Tick(ports?ports->Structure(rock):rock);
        float chatter=clank.Tick(valves*3.4f);
        float hiss=air.Tick(Noise());
        float throat=intake.Tick(suction+.24f*hiss,s.inlet*rate/346);
        float gulps=plenum.Tick(throat);
        float chargeNoise=breath.Tick(white-hiss);
        rotor=wrap(rotor+f.rotor/(60*rate));
        float turbo=boost*(chargeNoise*.043f+.005f*std::sin(tau*rotor)*flow);
        float slip=unit(std::abs(f.slip));
        mesh=wrap(mesh+shaft*(16+2*f.gear)/(60*rate));
        pump=wrap(pump+rpm*21/(60*rate));
        float box=caseMode.Tick(.6f*hiss*slip+low+bump*white);
        float transmission=.07f*box+.008f*charge*std::sin(tau*mesh)*unit(speed/7)+
            (s.automatic?.005f*std::sin(tau*pump)*slip*load:0);
        bump*=.9987f;
        wheel=wrap(wheel+speed/(circumference*rate));
        const float treadPhase=wheel*std::round(s.blocks)+s.pattern*(std::sin(tau*wheel*7)+.7f*std::sin(tau*wheel*11));
        // Spatial averaging of a rectangular patch over the tread pitch.
        const float a=pi*patch/pitch;
        const float roll=unit(speed/32);
        const float concrete=s.ground==1?1.f:0.f,gravel=s.ground==2?1.f:0.f;
        const float stones=gravel*(white>.989f?white:0);
        const float pattern=std::sin(tau*treadPhase)*std::sin(a)/a;
        const float rubber=tire.Tick(white);
        const float roadNoise=s.contact*roll*widthGain*((.044f+.10f*s.rough+.052f*concrete)*rubber+
            (.075f+.19f*gravel)*low+.062f*pattern+.16f*stones+.09f*brake*white);
        float rush=wind.Tick(Noise())*velocity*velocity*s.wind*(.17f+.48f*s.aperture);
        const float vibration=pulse*.29f+rock*.30f;
        const float shell=body.Tick((ports?ports->Structure(vibration):vibration)+s.contact*roll*(low+stones*4)+s.impact*bump*white);
        const float physicalMount=s.coupling*shake;
        // Optional ear calibration only. No changes to event angles or torque.
        float colour=s.colour?1.f:0.f;
        float source[tracks]={
            scale*(.28f*hit+.41f*pulse+flexion),
            (s.diesel?.235f:.058f)*(click.Tick(valves)+chatter)+metal,
            (.03f+.056f*flow)*(gulps*.63f+.6f*hiss),
            turbo,
            scale*(.36f+.12f*colour)*std::sqrt(s.boreOut/65)*std::tanh(1.85f*tail),
            transmission,roadNoise,
            .27f*shell+((ports&&ports->External())?0.f:flexion)*.34f*s.coupling+physicalMount*(.48f+colour*1.15f)+rush
        };
        if(ports){
            constexpr int io[]={wiring::Block,wiring::Valve,wiring::Intake,wiring::Turbo,
                                 wiring::Tail,wiring::Gear,wiring::Tyre,wiring::Shell};
            wiring::Frame pins{};
            for(int i=0;i<tracks;i++)pins[io[i]]=source[i];
            ports->Route(pins);
            for(int i=0;i<tracks;i++)source[i]=pins[io[i]];
        }
        float l=0,r=0;
        for(int i=0;i<tracks;i++){
            auto& ch=channels[i];
            const float x=source[i]-ch.hp.Tick(source[i]);
            const float dry=ch.wall.Tick(ch.lp.Tick(x));
            const float y=dry*smooth(ch.gain,gains[i],.006f);
            levels.peak[i]=std::max(levels.peak[i],std::abs(y));
            levels.rms[i]+=y*y;
            l+=y*smooth(ch.l,left[i],.006f);r+=y*smooth(ch.r,right[i],.006f);
        }
        smooth(master,masterTarget,.004f);
        for(int i=0;i<2;i++){
            float x=(i?r:l)*master;x-=dc[i].Tick(x);
            levels.pre=std::max(levels.pre,std::abs(x));
            float y=std::abs(x)<.78f?x:std::copysign(.78f+.22f*std::tanh((std::abs(x)-.78f)/.22f),x);
            levels.output=std::max(levels.output,std::abs(y));
            out[j*2+i]=y;
        }
    }
    if(count)for(float& r:levels.rms)r=std::sqrt(r/count);
    levels.maxReduction=levels.pre>0?20*std::log10(levels.pre/levels.output):0;
}
}
