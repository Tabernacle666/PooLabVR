#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>
#include <cstddef>

namespace OASIS::Smoke {
struct Vec {
    float x{},y{},z{};
    Vec operator+(Vec b)const{return {x+b.x,y+b.y,z+b.z};}
    Vec operator-(Vec b)const{return {x-b.x,y-b.y,z-b.z};}
    Vec operator*(float a)const{return {x*a,y*a,z*a};}
    float squared()const{return x*x+y*y+z*z;}
};
struct Parameters {
    float windFloor=3.f;
    Vec wind{2.15f,0,0};
    float rise=1.65f,settling=.38f,drag=3.f,expansion=.125f;
    float ambientC=18.f,cooling=.46f,splitHeat=.145f,mergeHeat=.17f;
    float overlap=.83f,mergeDelay=.36f,splitDelay=.68f;
    float extinction=.076f,dilution=.13f,minimumAlpha=.04f;
    float emissionsPerSecond=9.f;
};
struct Particle {
    Vec p,v;
    float mass=1,energy=1,radius=.28f,alpha{},delay{};
};
struct Field {
    Parameters law;
    std::vector<Vec> sources;
    std::vector<Particle> live;
    uint32_t seed=101;
    double last=-1.,pending{},emission{};
    float random(){
        seed=1664525u*seed+1013904223u;
        return float(seed>>8)*(2.f/16777216.f)-1.f;
    }
    void opacity(Particle& a)const{
        a.alpha=std::min(1.f,law.extinction*a.mass/(a.radius*a.radius));
    }
    bool merge(Particle& a,const Particle& b)const{
        if(a.delay>0||b.delay>0||a.energy<law.mergeHeat*a.mass||b.energy<law.mergeHeat*b.mass)return false;
        const float reach=law.overlap*(a.radius+b.radius);
        if((a.p-b.p).squared()>reach*reach)return false;
        const float mass=a.mass+b.mass;
        a.p=(a.p*a.mass+b.p*b.mass)*(1.f/mass);
        a.v=(a.v*a.mass+b.v*b.mass)*(1.f/mass);
        a.mass=mass;a.energy+=b.energy;
        // Compress the combined volume enough to avoid reducing peak opacity.
        const float volume=a.radius*a.radius*a.radius+b.radius*b.radius*b.radius;
        a.radius=std::min(std::cbrt(volume),std::sqrt(law.extinction*mass/std::max(a.alpha,b.alpha)));
        a.delay=law.mergeDelay;
        opacity(a);
        return true;
    }
    void step(float dt){
        emission+=dt*law.emissionsPerSecond;
        while(emission>=1.){
            --emission;
            for(auto p:sources){
                Particle a;
                a.p=p+Vec{random()*.12f,0,random()*.12f};
                a.v={random()*.47f,1.3f+random()*.35f,random()*.47f};
                a.energy+=random()*.24f;
                live.push_back(a);
            }
        }
        // Energy is heat above ambient. Balance total buoyancy against
        // increasing load so even a saturated parcel can accelerate.
        const float loss=std::exp(-dt*law.cooling*std::exp((18.f-law.ambientC)*.009f));
        const float response=1.f-std::exp(-dt*law.drag);
        for(auto& a:live){
            a.energy*=loss;
            a.delay-=dt;
            Vec target=a.p.y>=law.windFloor?law.wind:Vec{};
            target.y+=law.rise*std::sqrt(a.energy/std::sqrt(a.mass))-law.settling;
            a.v=a.v+(target-a.v)*response;
            a.p=a.p+a.v*dt;
            a.radius+=dt*law.expansion;
            if(a.energy<law.mergeHeat*a.mass)a.mass*=std::exp(-dt*law.dilution);
            opacity(a);
        }
        std::erase_if(live,[&](const Particle& a){return a.alpha<law.minimumAlpha;});
        const std::size_t count=live.size();
        for(std::size_t i=0;i<count;++i){
            auto& a=live[i];
            if(a.delay>0||a.energy>=law.splitHeat*a.mass)continue;
            Vec axis{random(),random()*.5f,random()};
            axis=axis*(1.f/std::sqrt(.001f+axis.squared()));
            a.energy*=.5f;a.mass*=.5f;
            a.radius=std::max(a.radius*.86f,std::sqrt(law.extinction*a.mass/(.72f*a.alpha)));a.delay=law.splitDelay;
            opacity(a);
            Particle b=a;
            a.v=a.v+axis*.82f;b.v=b.v-axis*.82f;
            a.p=a.p+axis*(a.radius*.23f);b.p=b.p-axis*(b.radius*.23f);
            live.push_back(b);
        }
        for(std::size_t i=0;i<live.size();++i){
            if(live[i].delay>0||live[i].energy<law.mergeHeat*live[i].mass)continue;
            for(std::size_t j=i+1;j<live.size();++j)if(merge(live[i],live[j])){
                live[j]=live.back();live.pop_back();break;
            }
        }
    }
    void advance(double now){
        constexpr double tick=1./36.;
        if(last>=0.)pending+=std::max(0.,now-last);
        last=now;
        // Keep the same local evolution through frame jitter. A suspended
        // session cannot trigger minutes of catch-up on the render thread.
        pending=std::min(pending,.5);
        while(pending>=tick){step(float(tick));pending-=tick;}
    }
};
}
