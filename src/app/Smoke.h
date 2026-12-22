#pragma once
#include "../core/SmokeOptics.h"

namespace OASIS::Smoke {
struct Parameters {
    float windFloor=3.f;
    Vec wind{2.4f,0,0};
    float rise=2.65f,settling=.92f,drag=4.5f,expansion=.004f;
    float ambientC=18.f,cooling=.48f,splitHeat=.094f,mergeHeat=.12f;
    float diffusivity=.00058f;
    float contact=.023f,initialContact=.00025f,contactGrowth=.76f;
    float absorbSeconds=.115f,splitDelay=.78f;
    float extinction=.000195f,dilution=.34f,minimumAlpha=.012f;
    float emissionsPerSecond=3600.f,initialRadius=.00025f,flux=720.f;
};
struct Particle {
    Vec p,v;
    float mass=1,energy=1,radius=.00025f,alpha{},delay{};
    int into=-1;
    float transfer{};
    unsigned visibilityKey{};
#ifdef OASIS_SMOKE_TEST
    unsigned provenance{};
#endif
};
inline Kernel kernel(const Particle& a){
    return {a.p,1.f/(a.radius*a.radius),a.v*(.962f/std::sqrt(.21f+a.v.squared())),a.alpha};
}
struct Field {
    Parameters law;
    std::vector<Vec> sources;
    struct Vent {Vec point;float rate{};double carry{};};
    std::array<Vent,6> vents{};
    std::vector<Particle> live;
    std::vector<int> head,next;
    std::vector<unsigned> incoming;
    uint32_t seed=101,nextKey{};
    double last=-1.,pending{},emission{};
    float time{};
    float random(){
        seed=1664525u*seed+1013904223u;
        return float(seed>>8)*(2.f/16777216.f)-1.f;
    }
    void opacity(Particle& a)const{
        const float density=law.extinction*a.mass/(a.radius*a.radius);
        // Fade out at the dilution boundary instead of erasing a visible puff.
        a.alpha=std::min(1.f,density)*std::clamp((density-law.minimumAlpha)/law.minimumAlpha,0.f,1.f);
    }
    void absorb(Particle& a,Particle& b,float dt)const{
        const float share=std::min(1.f,dt/b.transfer);
        const float dm=share*b.mass,de=share*b.energy;
        const float fraction=dm/(a.mass+dm);
        a.p=a.p+(b.p-a.p)*fraction;
        a.v=a.v+(b.v-a.v)*fraction;
        a.radius=std::sqrt(a.radius*a.radius+(b.radius*b.radius-a.radius*a.radius)*fraction);
        a.mass+=dm;a.energy+=de;
        b.mass-=dm;b.energy-=de;b.transfer-=dt;
        b.v=b.v+(a.v-b.v)*share;
#ifdef OASIS_SMOKE_TEST
        a.provenance|=b.provenance;
#endif
        opacity(a);opacity(b);
    }
    // Transient contact index only. A cell is twice the capture distance;
    // each particle visits just the eight buckets touching its search cube.
    void contacts(float dt){
        const int n=int(live.size());
        incoming.assign(n,0);
        for(int i=0;i<n;++i){
            auto& b=live[i];
            if(b.into<0)continue;
            absorb(live[b.into],b,dt);
            if(b.transfer>0)++incoming[b.into];
            else {b.into=-1;b.mass=0;b.alpha=0;}
        }
        // Compact before rebuilding the hash, retaining live transfer links.
        next.resize(n);
        int end=0;
        for(int i=0;i<n;++i){
            auto& a=live[i];
            if(a.into<0&&!incoming[i]&&a.alpha<=0&&(a.mass<=0||a.energy<law.mergeHeat*a.mass))continue;
            next[i]=end;
            live[end]=a;incoming[end]=incoming[i];++end;
        }
        live.resize(end);
        for(auto& a:live)if(a.into>=0)a.into=next[a.into];
        std::size_t capacity=64;
        while(capacity<live.size()*4)capacity*=2;
        head.assign(capacity,-1);
        const auto hash=[&](int x,int y,int z){
            return (uint32_t(x)*73856093u^uint32_t(y)*19349663u^uint32_t(z)*83492791u)&(capacity-1);
        };
        const float scale=.5f/law.contact;
        for(int i=0;i<end;++i){
            auto& a=live[i];
            if(a.into>=0||incoming[i]||a.delay>0)continue;
            if(a.energy<law.splitHeat*a.mass){
                const Vec dv=Vec{random(),random()*.5f,random()}.unit()*.21f;
                a.energy*=.5f;a.mass*=.5f;a.delay=law.splitDelay;
                // A cooled, previously saturated parcel must also lose peak opacity.
                if(law.extinction*a.mass>=a.radius*a.radius)
                    a.radius=std::sqrt(law.extinction*a.mass/.8f);
                opacity(a);
                Particle b=a;b.visibilityKey=nextKey++;
                a.v=a.v+dv;b.v=b.v-dv;
                if(b.alpha>0)live.push_back(b);
                continue;
            }
            if(a.energy<law.mergeHeat*a.mass)continue;
            const Vec p=a.p*scale;
            const int x=int(std::floor(p.x)),y=int(std::floor(p.y)),z=int(std::floor(p.z));
            const int dx=p.x-x<.5f?-1:1,dy=p.y-y<.5f?-1:1,dz=p.z-z<.5f?-1:1;
            int best=-1;
            const float reach2=law.contact*law.contact;
            for(int k=0;k<8&&best<0;++k){
                const auto slot=hash(x+(k&1?dx:0),y+(k&2?dy:0),z+(k&4?dz:0));
                for(int j=head[slot];j>=0;j=next[j]){
                    const auto& b=live[j];
                    if(b.into>=0||incoming[j])continue;
                    const float d=(a.p-b.p).squared();
                    const float range=law.initialContact+law.contactGrowth*(std::min(a.radius,b.radius)-law.initialRadius);
                    if(d<range*range&&d<reach2&&(a.v-b.v).squared()<1.44f){best=j;break;}
                }
            }
            if(best>=0){
                const int receiver=live[best].mass>=a.mass?best:i;
                auto& donor=live[receiver==i?best:i];
                donor.into=receiver;donor.transfer=law.absorbSeconds*std::min(1.f,donor.radius*20.f);
                ++incoming[receiver];
            }else{
                const auto slot=hash(x,y,z);
                next[i]=head[slot];head[slot]=i;
            }
        }
    }
    void step(float dt){
        time+=dt;
        const float loss=std::exp(-dt*law.cooling*std::exp((18.f-law.ambientC)*.009f));
        const float dilution=std::exp(-dt*law.dilution);
        const float response=1.f-std::exp(-dt*law.drag);
        for(auto& a:live){
            a.energy*=loss;a.delay-=dt;
            const auto p=a.p;
            Vec target=p.y>=law.windFloor?law.wind:Vec{};
            // Two scales of divergence-free local eddies. No dependence on
            // source ID, altitude profile, target point or observer.
            target.x+=.47f*std::sin(4.1f*p.y+7.1f*p.z-3.65f*time)+.24f*std::sin(23.f*p.z+7.f*time);
            target.z+=.43f*std::sin(4.2f*p.x-3.1f*p.y+2.f*time)+.24f*std::cos(17.f*p.x-5.f*time);
            target.y+=.40f*std::sin(8.f*p.z+7.3f*p.x+time);
            target.y+=law.rise*std::sqrt(a.energy/a.mass)*(1.f+.14f*(a.mass-1.f)/(a.mass+2.f))-law.settling;
            a.v=a.v+(target-a.v)*response;
            a.p=a.p+a.v*dt;
            // Thermal expansion of the distribution, then slow diffusion.
            const float heat=a.energy/a.mass;
            a.radius=std::sqrt(a.radius*a.radius+2.f*dt*law.diffusivity*heat*heat)+dt*law.expansion;
            if(a.energy<law.mergeHeat*a.mass)a.mass*=dilution;
            opacity(a);
        }
        contacts(dt);
        for(auto& v:vents)if(v.rate>0){
            // A section contributes a fraction of one stream. The particles
            // then share every contact, solar and stereo path with the yard.
            v.carry+=dt*v.rate;
            while(v.carry>=1.){
                --v.carry;
                Particle a;a.visibilityKey=nextKey++;
                a.p=v.point+Vec{random()*.055f,random()*.018f,random()*.055f};
                a.v={random()*.35f,1.45f+random()*.32f,random()*.35f};
                a.mass=law.flux/law.emissionsPerSecond;
                a.energy=a.mass*(1.f+random()*.24f);
                const float age=float(v.carry/v.rate);
                a.p=a.p+a.v*age;
                a.radius=std::sqrt(law.initialRadius*law.initialRadius+2.f*age*law.diffusivity);
                opacity(a);live.push_back(a);
            }
        }
        emission+=dt*law.emissionsPerSecond;
        while(emission>=1.){
            --emission;
            for(std::size_t i=0;i<sources.size();++i){
                Particle a;a.visibilityKey=nextKey++;
                a.p=sources[i]+Vec{random()*.067f,random()*.018f,random()*.067f};
                a.v={random()*.35f,1.45f+random()*.32f,random()*.35f};
                a.mass=law.flux/law.emissionsPerSecond;
                a.energy=a.mass*(1.f+random()*.24f);
                a.radius=law.initialRadius;
#ifdef OASIS_SMOKE_TEST
                a.provenance=1u<<(i%32);
#endif
                // Stagger births across this interval. Fresh material has
                // a sub-millimetre support before it spreads with the air.
                const float age=float(emission/law.emissionsPerSecond);
                a.p=a.p+a.v*age;
                a.radius=std::sqrt(a.radius*a.radius+2.f*age*law.diffusivity);
                opacity(a);
                live.push_back(a);
            }
        }
    }
    void advance(double now){
        constexpr double tick=1./72.;
        if(last>=0.)pending+=std::max(0.,now-last);
        last=now;
        pending=std::min(pending,.125);
        while(pending>=tick){step(float(tick));pending-=tick;}
    }
};
}
