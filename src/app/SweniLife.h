#pragma once
#include "SavannaRig.h"

namespace OASIS::Sweni {
struct Animal {
    unsigned id{},family{},seed{};
    Species species{};
    P p{},heading{1.,0.},home{},target{};
    double mass{},scale{},velocity{},time{},cycle{},patrol{},escape{},look{},sleep{},sip{},sink{},crouch{};
    bool calf{},drinking{},watching{},fleeing{};
    int escort{};
    double random(){seed=hash(seed+1009);return unit(seed);}
    Form form()const{return Form::For(species);}
    bool guardian()const{return escort!=0;}
    // Feline prints have four toes around a heel pad, without claw tips.
    // The other contacts transfer the same total load over different shapes.
    template<class Stamp> void sole(bool front,Stamp stamp)const{
        const auto f=form();
        auto pad=[&](double x,double z,double width,double proportion){
            stamp(P{x*scale,z*scale},width*scale,proportion);
        };
        if(f.cat()){
            pad(.039,0.,.075,.54);
            for(double u:{-1.5,-.5,.5,1.5})pad(.101-.011*u*u,.029*u,.031,.115);
        }else if(f.rhino()){
            pad(.035,0.,.257,.46);
            for(double u:{-1.,0.,1.})pad(.223-.057*u*u,.114*u,.108,.18);
        }else if(f.hippo()){
            pad(.026,0.,.199,.38);
            for(double u:{-1.5,-.5,.5,1.5})pad(.201-.026*u*u,.085*u,.073,.155);
        }else{
            const int n=front?4:3;
            pad(.013,0.,front?.429:.363,.70);
            for(int i=0;i<n;++i){
                double a=(i-(n-1)*.5)*.469;
                pad(.232*std::cos(a),.198*std::sin(a),.096,.30/n);
            }
        }
    }
    Action action(P observer,double height)const{
        const auto f=form();
        Action a{};
        a.time=time;a.cycle=cycle;a.rest=sleep;a.low=crouch;
        a.gaze=look;a.calf=calf?1.:0.;
        a.drink=sip;a.breath=f.hippo()?sink:0.;
        const P to=observer-p;
        auto dot=[](P x,P y){return x.x*y.x+x.z*y.z;};
        const double limit=f.cat()?.77:f.bull()?.29:.41;
        a.turn=std::clamp(std::atan2(dot(heading.side(),to),dot(heading,to)),-limit,limit);
        a.tilt=std::clamp(std::atan2(height-f.eyeAtRest().y*scale,std::max(1.,to.norm())),-.26,.31);
        a.moving=std::min(1.,velocity/(f.cat()?.68:1.));
        a.run=smooth((velocity-1.8)/3.1);
        return a;
    }
};
struct Population {
    static constexpr unsigned lions=20,elephants=35,rhinos=14,hippos=6,count=lions+elephants+rhinos+hippos;
    static constexpr unsigned firstRhino=lions+elephants,firstHippo=firstRhino+rhinos;
    std::array<Animal,count> herd{};
    double seconds{};
    static P shade(){return LionRest();}
    static constexpr double territory=500.;
    static bool dry(P p){
        if(bank(p)>-3.)return false;
        for(const auto& t:trees())if((p-t.p).norm()<2.)return false;
        return true;
    }
    // One irregular stratum per lioness at departure. The strata are not
    // fences. Patrols can cross the entire range and skirt the water.
    static P startCat(Animal& a){
        const unsigned k=a.id-1;
        for(;;){
            const auto p=clearing+P{(k%5+a.random())*.2-.5,(k/5+a.random())*.25-.5}*territory;
            if(dry(p))return p;
        }
    }
    static P patrolCat(Animal& a){
        for(;;){
            const auto p=clearing+P{a.random()-.5,a.random()-.5}*territory;
            if(dry(p))return p;
        }
    }
    Population(){
        for(unsigned i=0;i<count;++i){
            auto& a=herd[i];a.id=i;a.seed=hash(1383+i);
            a.species=i==0?Species::Lion:i<lions?Species::Lioness:i<firstRhino?Species::Elephant:i<firstHippo?Species::Rhino:Species::Hippo;
            auto f=a.form();
            const double r=a.random();
            a.family=f.bull()?std::min(11u,(i-lions)/3):i;
            a.escort=f.bull()&&a.family<11?int((i-lions)%3)-1:0;
            a.calf=f.bull()&&a.family<11&&!a.escort;
            a.mass=i==0?219.:f.cat()?124.+46.*r:f.bull()?a.calf?153.+420.*r:
                a.family==11?4760.+1250.*r:2210.+1275.*r:f.rhino()?1670.+945.*r:1280.+614.*r;
            a.scale=std::cbrt(a.mass/(f.cat()?148.:f.bull()?3420.:f.rhino()?2200.:1530.));
            a.time=8.*a.random();a.cycle=a.random();
            a.patrol=4.+a.random()*13.;
            double theta=tau*a.random();
            a.heading={std::cos(theta),std::sin(theta)};
            if(i==0){a.home=shade();a.sleep=1.;a.heading=P{.91,-.46}.unit();}
            else if(f.cat()){
                a.home=startCat(a);
            }else if(f.hippo()){
                const double x=16.+(i-firstHippo)*5.31;
                a.home={x,centre(x)+(i%2?-2.1:2.1)};
                a.sink=smooth((mud(a.home)-.29)/1.40);
            }else{
                const unsigned lane=f.rhino()?i-firstRhino:a.family==11?i-lions-22:a.family;
                const double sign=lane%2?-1.:1.;
                a.home={sign*(48.+(lane/2)*12.3),f.rhino()?22.+9.*r:52.+13.*unit(lane+612)};
                a.heading={0.,-1.};
            }
            a.p=a.home;
            if(a.guardian())a.p=a.p+a.heading.side()*(a.escort*2.42);
            a.target=a.home+a.heading*7.;
        }
    }
    static P slot(const Animal& a){
        const bool rh=a.form().rhino();
        const unsigned index=rh?a.id-firstRhino:a.family==11?a.id-lions-22:a.family;
        // Order along the bank matches the east/west approach lanes.
        const double x=(index%2?-1.:1.)*((index/2)+.5)*(rh?2.53:6.36);
        return {x,centre(x)+12.1};
    }
    static void turn(Animal& a,P direction,double rate,double dt){
        double d=std::atan2(direction.z,direction.x)-std::atan2(a.heading.z,a.heading.x);
        double angle=std::atan2(a.heading.z,a.heading.x)+std::clamp(std::remainder(d,tau),-dt*rate,dt*rate);
        a.heading={std::cos(angle),std::sin(angle)};
    }
    void step(double dt,P observer,double height){
        if(dt<=0.)return;
        seconds+=dt;
        const double clock=std::fmod(seconds,300.);
        for(auto& a:herd){
            if(a.guardian())continue;
            const auto f=a.form();
            const bool leader=a.calf;
            auto distance=[&](const Animal& b){return std::hypot((b.p-observer).norm(),height-b.form().eyeAtRest().y*b.scale);};
            double observerDistance=distance(a);P threat=a.p;
            if(leader)for(unsigned k:{a.id-1,a.id+1}){
                double candidate=distance(herd[k]);
                if(candidate<observerDistance){observerDistance=candidate;threat=herd[k].p;}
            }
            if(observerDistance<3.)a.escape=2.4;
            else a.escape=std::max(0.,a.escape-dt);
            a.fleeing=a.escape>0.;
            a.watching=observerDistance<7.&&!a.fleeing;
            auto ease=[&](double& x,double target,double rate){x+=std::clamp(target-x,-rate*dt,rate*dt);};
            ease(a.look,a.watching?1.:0.,4.5);
            const bool nap=a.id==0&&(a.p-shade()).norm()<.47&&!a.watching&&!a.fleeing;
            ease(a.sleep,nap?1.:0.,a.fleeing?1.55:.63);
            double wave=0.;
            if(f.bull()||f.rhino()){
                const double offset=f.bull()?0.:150.;
                wave=std::fmod(clock+300.-offset,300.);
            }
            const bool visit=(f.bull()||f.rhino())&&wave<108.;
            a.patrol-=dt;
            if(a.patrol<=0.||(a.p-a.target).norm()<1.3){
                a.patrol=9.+a.random()*17.;
                if(f.cat()&&a.id){a.target=patrolCat(a);a.patrol*=5.;}
                else if(f.cat())a.target=shade();
                else if(f.hippo()){
                    const double x=a.home.x+(a.random()-.5)*3.3;
                    a.target={x,centre(x)+(a.random()<.44?18.2:1.9)*(a.id%2?1.:-1.)};
                    a.patrol+=16.;
                }else a.target=a.home+P{(a.random()-.5)*19.,(a.random()-.5)*20.};
            }
            P dest=a.id==0?shade():visit?slot(a):a.target;
            P dir=dest-a.p;
            double speed=f.cat()?.61+.29*unit(a.id+2):f.hippo()?.46:visit?1.96:wave<184.?1.85:.83;
            bool drink=visit&&dir.norm()<.52;
            if(a.fleeing){
                dir=(threat-observer).unit();
                if(dir.norm()<.1)dir=a.heading;
                speed=f.cat()?7.6:f.bull()?4.3:5.25;
            }else if(a.watching){dir=observer-a.p;speed=0.;}
            else if(drink){dir={0.,-1.};speed=0.;}
            else if(nap)speed=0.;
            else speed=std::min(speed,dir.norm()*1.54);
            a.drinking=drink&&!a.fleeing&&!a.watching;
            ease(a.sip,a.drinking?1.:0.,.85);
            ease(a.crouch,f.cat()&&a.id&&speed>0.&&speed<1.1?.62+.28*std::sin(a.time*.38):0.,1.25);
            if(a.sleep>.02||a.sip>.08)speed=0.;
            if(speed>.01){
                dir=dir.unit();
                if(f.cat()&&bank(a.p+dir*5.)>-2.5){
                    const auto outward=P{a.p.x*.1,a.p.z-centre(a.p.x)}.unit();
                    const auto tangent=outward.side();
                    dir=outward*.65+tangent*((dir.x*tangent.x+dir.z*tangent.z)<0.?-1.:1.);
                }
                if(!f.hippo())for(const auto& g:trees()){
                    P d=a.p-g.p;
                    const double radius=leader?4.5:f.cat()?1.4:2.32;
                    if(std::abs(d.x)>radius||std::abs(d.z)>radius)continue;
                    double r=d.norm();if(r<radius)dir=dir+d.unit()*(2.4*(1.-r/radius));
                }
                if(!visit&&!a.fleeing)for(const auto& b:herd){
                    if(b.id==a.id||b.guardian())continue;
                    P d=a.p-b.p;
                    const double radius=leader?6.:f.cat()?2.26:3.8;
                    if(std::abs(d.x)>radius||std::abs(d.z)>radius)continue;
                    double r=d.norm();if(r<radius)dir=dir+d.unit()*(1.8*(1.-r/radius));
                }
                double alignment=dir.unit().x*a.heading.x+dir.unit().z*a.heading.z;
                speed*=smooth((alignment+.27)/.87);
            }
            if(!nap)turn(a,dir,a.fleeing?4.1:f.cat()?1.96:leader?.54:.88,dt);
            ease(a.velocity,speed,a.fleeing?8.2:3.);
            const auto prev=a.p;
            a.p=a.p+a.heading*(dt*a.velocity);
            if(f.cat()){
                a.p.x=clearing.x+std::clamp(a.p.x-clearing.x,-territory*.5,territory*.5);
                a.p.z=clearing.z+std::clamp(a.p.z-clearing.z,-territory*.5,territory*.5);
                if(bank(a.p)>-1.5){
                    a.p=prev;
                    if(!a.fleeing)a.patrol=0.;
                }
            }
            if(f.hippo()){
                a.sink=smooth((mud(a.p)-.29)/1.40);
                a.p.x=std::clamp(a.p.x,11.,48.);
            }
            auto advance=[&](Animal& b,P from){
                b.time+=dt;
                const double stride=b.form().cycle*b.scale*(1.+(f.cat()?1.3:.58)*smooth((a.velocity-1.8)/3.1));
                b.cycle=phase(b.cycle+(b.p-from).norm()/stride);
            };
            advance(a,prev);
            if(leader)for(unsigned k:{a.id-1,a.id+1}){
                auto& b=herd[k];
                auto old=b.p;b.p=a.p+a.heading.side()*(2.42*b.escort);
                b.heading=a.heading;b.velocity=a.velocity;
                b.fleeing=a.fleeing;b.watching=a.watching;b.look=a.look;
                b.drinking=a.drinking;b.sip=a.sip;
                advance(b,old);
            }
        }
    }
};
}
