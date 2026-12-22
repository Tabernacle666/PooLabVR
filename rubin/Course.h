#pragma once
#include "../maree/Console.h"

namespace OASIS::Rubin {
using namespace Maree;
constexpr int circuit=12000;
constexpr float rail=16, limit=rail-1.8f;
struct Station {
    V p,r,n,f;
    V at(float x,float y) const {return p+r*x+n*y;}
};

// Resample a closed, undulating spline by 3D arc length. Indices are metres.
struct Course {
    std::vector<Station> line;
    Course():line(circuit){
        constexpr int count=circuit*3;
        std::vector<V> raw(count+1);
        std::vector<double> s(count+1);
        for(int i=0;i<=count;i++){
            float a=tau*(i%count)/count;
            float radius=1540+260*std::sin(3*a)+135*std::cos(7*a)+48*std::sin(13*a);
            raw[i]={radius*std::cos(a),90*std::sin(4*a)+26*std::cos(11*a),-radius*std::sin(a)};
            if(i)s[i]=s[i-1]+(raw[i]-raw[i-1]).len();
        }
        double scale=circuit/s.back();
        int k=1;
        for(int i=0;i<circuit;i++){
            double d=i/scale;
            while(s[k]<d)++k;
            line[i].p=mix(raw[k-1],raw[k],float((d-s[k-1])/(s[k]-s[k-1])))*float(scale);
        }
        for(int i=0;i<circuit;i++)line[i].f=(get(i+5).p-get(i-5).p).unit();
        for(int i=0;i<circuit;i++){
            auto& a=line[i];
            V right=cross(a.f,up).unit();
            float bank=std::clamp(-bend(i)*108.f,-.44f,.44f);
            a.r=axis(a.f,-bank).turn(right);
            a.n=cross(a.r,a.f);
        }
    }
    const Station& get(int i)const{return line[(i%circuit+circuit)%circuit];}
    float bend(int i)const{
        return dot(get(i+20).f-get(i-20).f,cross(get(i).f,up).unit())/40;
    }
    Station sample(double s)const{
        int i=int(std::floor(s));
        auto& a=get(i);auto& b=get(i+1);
        float t=float(s-i);
        return {mix(a.p,b.p,t),mix(a.r,b.r,t).unit(),mix(a.n,b.n,t).unit(),mix(a.f,b.f,t).unit()};
    }
};
struct Ramp {int start;float lane,peak;};
constexpr Ramp ramps[]={
    {180,0,1000},{640,-8,1100},{1050,8,1200},{1720,0,1050},{2450,8,1150},
    {3050,-8,1100},{3550,0,1200},{4210,-8,1000},{4980,8,1150},{5480,0,1100},
    {6030,8,1200},{6600,-8,1100},{7320,0,1050},{7880,8,1200},{8390,-8,1100},
    {9130,0,1050},{9720,-8,1200},{10360,8,1100},{10880,0,1150},{11580,8,1200}
};
constexpr int rampLength=60;
constexpr float rampHalf=4.6f;
struct Ship {
    double s{},time{},lastLap{},best{};
    int lap=1,contact=-1,bursts{},hits{};
    float speed=100,x{},drift{},helm{},boost{},peak{},scrape{},roll{};
    bool cruise{};
    void move(const Course& track,const Input& in,float dt){
        if(dt<=0)return;
        int steps=1+int(dt*240);
        dt/=steps;
        while(steps--){
            float turn=std::abs(in.lx)>=std::abs(in.rx)?in.lx:in.rx;
            float rudder=in.grip-in.bank;
            helm+=(turn-helm)*(1-std::exp(-12*dt));
            float brake=std::max(in.lift,std::min(in.bank,in.grip));
            float gas=cruise?1.f:in.gas;
            if(brake>.25f){cruise=false;boost=0;}
            boost=std::max(0.f,boost-dt);
            scrape=std::max(0.f,scrape-dt);
            float target=boost>0?peak:100+735*gas;
            float rate=target>speed?(boost>0?850.f:216.f):148.f;
            speed=std::clamp(speed+std::clamp(target-speed,-rate*dt,rate*dt)
                -dt*(brake*545+std::abs(rudder)*60),100.f,1200.f);
            float v=speed/3.6f;
            // The guide field holds heading. Cornering inertia displaces the hull
            // toward the outside rail and differential air brakes tighten the turn.
            float curve=track.bend(int(s));
            float lateral=(helm+.60f*rudder)*(10+.092f*v)-curve*v*v*.067f;
            drift+=(lateral-drift)*(1-std::exp(-(5+3*std::abs(rudder))*dt));
            roll+=(-.38f*helm-.22f*rudder-roll)*(1-std::exp(-7*dt));
            x+=drift*dt;
            if(std::abs(x)>limit){
                x=std::copysign(limit,x);
                if(scrape<=0){speed=std::max(100.f,speed*.76f);++hits;scrape=.38f;}
                drift=-std::copysign(9.f,x);boost=0;
            }
            s+=v*dt;time+=dt;
            if(s>=circuit){
                s-=circuit;lastLap=time-s/v;time=s/v;lap++;
                if(!best||lastLap<best)best=lastLap;
            }
            int pad=-1;
            for(auto r:ramps)if(s>=r.start&&s<r.start+rampLength){
                pad=r.start;
                if(contact!=pad&&std::abs(x-r.lane)<=rampHalf&&brake<.25f){
                    peak=r.peak;boost=1.85f;++bursts;contact=pad;
                }
            }
            if(pad<0)contact=-1;
        }
    }
};
}
