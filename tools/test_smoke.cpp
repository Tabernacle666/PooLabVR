// g++ -std=c++20 -O2 tools/test_smoke.cpp -o smoke && ./smoke
#define OASIS_SMOKE_TEST
#include "../src/app/Smoke.h"
#include "../src/app/HandlingYardMesh.h"
#include "../shaders/smoke.hlsli"
#include <cassert>
#include <cstdio>
using namespace OASIS;
using namespace OASIS::Smoke;

int main(){
    Matter::SoilPatch patch(.1,1280,.01,1280);
    patch.ConfigureProceduralField([](int64_t,int64_t){return Matter::FieldMaterial::Asphalt;});
    Yard::Install(patch);
    for(double x:{-1.,1.}){
        const auto k=patch.Key({Yard::Mid+Yard::FireX+x,Yard::Mid+Yard::FireZ});
        assert(patch.Read(k).history.sandFraction>.99);
        assert(std::abs(patch.SurfaceDelta(k)-Yard::SandHeight)<1.e-6);
    }
    assert(patch.WaterDepth({640,640})>0.);
    assert(patch.WaterDepth({440,640})>0.);
    PlanetSurface surface{{{0,-Planet::Radius,0}}};
    unsigned faces=0;
    Yard::Hearths(surface,[&](auto,auto,auto,auto normal,float){
        assert(std::abs(normal.Length()-1.)<.0001);++faces;
    });
    assert(faces==2*(13*6+3*8)*4);
    const float layer=SmokeChord(3,0,1,.5f,20);
    assert(layer==.5f&&layer*layer==.25f);
    assert(SmokeChord(3,0,1,1,20)==0); // solar umbra
    assert(SmokeChord(0,0,1,1,20)==0); // eye inside
    assert(SmokeChord(3,0,1,1,1)==1); // receiver before smoke
    assert(SmokeChord(-3,0,1,1,20)==1); // behind eye
    assert(SmokeChord(3,.8f,1,.5f,20)>layer);
    assert(SmokeChord(0,0,1,.5f,20)==.75f);
    Field f;
    Particle a,b;a.radius=b.radius=.024f;
    a.mass=a.energy=8;
    f.opacity(a);f.opacity(b);
    assert(a.alpha==1);
    b.transfer=f.law.absorbSeconds;
    f.absorb(a,b,.05f);
    assert(a.alpha==1&&b.mass>0&&a.energy>8&&a.mass+b.mass==9);
    f.absorb(a,b,.2f);
    assert(a.alpha==1&&b.mass==0&&a.mass==9&&a.energy==9);
    b=Particle{};b.radius=.025f;
    a.p.y=2.95f;b.p.y=3.f;
    f.live={a,b};
    Field still=f;still.law.wind={};
    f.step(.01f);still.step(.01f);
    assert(f.live[0].v.x==still.live[0].v.x&&f.live[1].v.x>still.live[1].v.x);
    assert(f.live[0].v.y>f.live[1].v.y);
    b.energy=.06f;f.opacity(b);
    f.live={b};f.step(.01f);
    assert(f.live.size()==2&&f.live[0].alpha<b.alpha&&f.live[0].delay>0);
    f=Field{};
    f.sources={{-1,.37f,0},{1,.37f,0}};
    size_t peak=0;
    int opaque=0,descending=0,mixed=0,stable=0;
    float maxWidth=0,maxLength=0;
    for(int i=0;i<72*30;++i){
        f.step(1.f/72);
        peak=std::max(peak,f.live.size());
        bool full=false,joined=false;
        for(const auto& p:f.live){
            assert(p.alpha>=0&&p.alpha<=1&&std::isfinite(p.p.squared()));
            if(p.into>=0)assert(size_t(p.into)<f.live.size()&&f.live[p.into].into<0);
            full|=p.alpha==1;
            descending+=p.v.y<0;
            joined|=p.provenance==3&&p.p.y>3;
            maxWidth=std::max(maxWidth,p.radius*2);
            maxLength=std::max(maxLength,kernel(p).extent()*2);
        }
        opaque+=full;mixed+=joined;
        if(i>72*10){assert(f.live.size()>1000);++stable;}
    }
    assert(opaque&&descending&&mixed>stable/2&&maxWidth<.20f&&maxLength<.65f);
    std::printf("peak=%zu mixed_ticks=%d opaque_ticks=%d width_max=%.3f length_max=%.3f faces=%u\n",
                peak,mixed,opaque,maxWidth,maxLength,faces);
    Snapshot s;
    for(const auto& p:f.live)if(p.alpha>0)s.kernels.push_back(kernel(p));
    RayIndex index;
    const Vec sun{0,75000,66000};
    const auto referenceSun=solar(sun,s);
    unsigned probes=0,blocked=0,partial=0;
    // Compare exact all-particle and indexed ray integrals, including
    // stereo parallax, a near-plane crossing and rays starting inside.
    for(Vec eye:{Vec{-.032f,1.67f,-4},Vec{.032f,1.67f,-4},Vec{-1,1.65f,0},s.kernels[0].p,Vec{0,1.65f,-100}}){
        index.begin(2,{1600,1600,800,1.1f},0.);
        const Projection lens{{.5f,0,0},{0,-.5f,0},{0,0,1},eye};
        Projection eyes[2]={lens,lens};
        eyes[1].origin.x+=.064f;
        eyes[1].horizontal.z+=.03f;
        const auto solarLens=solar(sun,s,eyes,2,800,index.error,index.Side*index.bins);
        index.select(s,eyes,&solarLens);
        if(eye.z==-100){
            assert(index.compact&&index.jobs==0&&index.maskWords==0);
            assert(solarLens.horizontal.squared()<referenceSun.horizontal.squared());
            std::printf("100m jobs=%u index_bytes=%zu\n",index.jobs,index.words.size()*4);
        }else assert(!index.compact&&index.jobs>0);
        index.makeMasks();
        for(unsigned observer=0;observer<3;++observer){
            const bool mode=observer==2;
            const auto& proj=mode?solarLens:eyes[observer];
            for(unsigned j=0;j<s.kernels.size();j+=41){
                const auto& k=s.kernels[j];
                Vec o=proj.origin;
                if(mode)o=k.p+(k.p-sun)*(k.p.y/(sun.y-k.p.y));
                Vec d=(mode?sun-o:k.p-o).unit();
                Vec p=(mode?o:k.p)-proj.origin;
                const float w=proj.depth.dot(p)+proj.bias;
                if(w<=0)continue;
                const float u=.5f+proj.horizontal.dot(p)/w,v=.5f+proj.vertical.dot(p)/w;
                if(u<0||u>=1||v<0||v>=1)continue;
                const auto trace=[&](const Kernel& a){
                    const Vec r=a.p-o;
                    const float da=d.dot(a.axis),inv=1.f/(1.f-da*da);
                    const float t=(d.dot(r)-da*r.dot(a.axis))*inv;
                    const Vec m=r-d*t;
                    const float q=std::max(0.f,m.squared()-m.dot(a.axis)*m.dot(a.axis))*a.inverseR2;
                    return SmokeChord(t,q,inv/a.inverseR2,a.alpha,100000);
                };
                float exact=1,fast=1;
                for(const auto& b:s.kernels)exact*=trace(b);
                index.visit(observer,u,v,[&](unsigned id){
                    fast*=trace(s.kernels[id]);return fast!=0;
                });
                assert(std::abs(exact-fast)<.00001f);
                ++probes;
                if(mode){partial+=exact>0&&exact<1;blocked+=exact==0;}
            }
        }
    }
    std::printf("rays=%u solar_partial=%u solar_blocked=%u\n",probes,partial,blocked);
    assert(probes&&partial&&blocked);
    // MT2 may reuse a conservative bin, never a particle, opacity or pose.
    Snapshot fixed;
    for(unsigned i=0;i<67;++i)fixed.kernels.push_back({{0,0,3},2500,{},.25f});
    Projection views[4];
    for(auto& v:views)v={{.5f,0,0},{0,-.5f,0},{0,0,1},{}};
    views[1].origin.x=20;
    for(unsigned n:{1u,2u,3u,4u}){
        RayIndex temporal;
        for(unsigned tick=0;tick<6;++tick){
            if(tick==4)views[0].origin.x=1;
            if(tick==5)for(auto& k:fixed.kernels)k.alpha=1;
            temporal.begin(n,{800,800,400,1.1f},tick/72.);
            temporal.select(fixed,views,nullptr);
            temporal.makeMasks();
            if(tick==1||tick==2)assert(temporal.reused==67*(n==1?1:n-1));
            if(tick==3||tick==5)assert(!temporal.reused);
            for(unsigned j=0;j<n;++j){
                unsigned seen=0;
                temporal.visit(j,.5f-views[j].origin.x/6,.5f,[&](unsigned id){
                    assert(id==seen);++seen;return true;
                });
                assert(seen==(j==1?0:67));
            }
            if(tick==4)temporal.visit(0,.5f,.5f,[](unsigned){assert(false);return false;});
        }
        views[0].origin.x=0;
        for(auto& k:fixed.kernels)k.alpha=.25f;
    }
    // A visible shadow must survive a turn away from the emitters.
    RayIndex motion;
    for(unsigned tick=0;tick<6;++tick){
        for(auto& v:views)v.origin={tick==4?50.f:0.f,1.65f,-100};
        motion.begin(2,{1600,1600,800,1.1f},tick/72.);
        const auto sunView=solar(sun,s,views,2,800,motion.error,motion.Side*motion.bins);
        motion.select(s,views,&sunView);
        assert(motion.compact&&!motion.jobs&&!motion.planes[2].visible.empty());
        if(tick==2)assert(motion.reused>0);
        if(tick==4){
            assert(motion.planes[0].visible.x<.4f);
            for(auto& v:views)v.origin.x=200;
            motion.begin(2,{1600,1600,800,1.1f},tick/72.);
            motion.select(s,views,&sunView);
            assert(motion.planes[0].visible.empty()&&!motion.planes[2].visible.empty());
        }
        for(unsigned id=0;id<s.kernels.size();id+=23){
            const auto& k=s.kernels[id];
            const float w=1+sunView.depth.dot(k.p);
            bool seen=false;
            motion.visit(2,.5f+sunView.horizontal.dot(k.p)/w,.5f+sunView.vertical.dot(k.p)/w,
                [&](unsigned other){seen|=id==other;return true;});
            assert(seen);
        }
    }
    f.sources.clear();
    for(int i=0;i<72*30;++i)f.step(1.f/72);
    assert(f.live.empty());
}
