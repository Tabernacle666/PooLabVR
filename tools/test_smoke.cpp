// g++ -std=c++20 -O2 tools/test_smoke.cpp -o smoke && ./smoke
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
    Yard::Signs(surface,[&](auto,auto,auto,auto normal,float){
        assert(std::abs(normal.Length()-1.)<.0001);++faces;
    });
    assert(faces>900);
    const float layer=SmokeChord(3,0,1,.5f,20);
    assert(layer==.5f&&layer*layer==.25f);
    assert(SmokeChord(3,0,1,1,20)==0); // solar umbra
    assert(SmokeChord(0,0,1,1,20)==0); // eye inside
    assert(SmokeChord(3,0,1,1,1)==1); // receiver before smoke
    assert(SmokeChord(-3,0,1,1,20)==1); // behind eye
    assert(SmokeChord(3,.8f,1,.5f,20)>layer);
    assert(std::abs(SmokeChord(0,0,1,.5f,20)-std::sqrt(layer))<1.e-6f);
    Field f;
    Particle a,b;
    f.opacity(a);f.opacity(b);
    assert(f.merge(a,b)&&a.mass==2&&a.energy==2&&a.alpha==1);
    assert(!f.merge(a,b));
    a.delay=0;
    assert(f.merge(a,b)&&a.mass==3&&a.energy==3&&a.alpha==1);
    a.p.y=2.95f;b.p.y=3.f;
    f.live={a,b};f.step(.01f);
    assert(f.live[0].v.x==0&&f.live[1].v.x>0);
    assert(f.live[0].v.y>f.live[1].v.y);
    b.energy=.1f;
    f.live={b};f.step(.01f);
    assert(f.live.size()==2&&f.live[0].alpha<b.alpha&&!f.merge(f.live[0],f.live[1]));
    f=Field{};
    f.sources={{-1,.37f,0},{1,.37f,0}};
    size_t peak=0;
    int opaque=0,descending=0,dense=0,umbra=0,penumbra=0;
    const Vec sun=Vec{0,1,.88f}*(1.f/std::sqrt(1.f+.88f*.88f));
    const auto light=[&](Vec receiver){
        float result=1;
        for(auto& p:f.live){
            const auto v=p.p-receiver;
            const float t=v.y*sun.y+v.z*sun.z;
            const float q=(v-sun*t).squared()/(p.radius*p.radius);
            result*=SmokeChord(t,q,p.radius,p.alpha,100000);
        }
        return result;
    };
    for(int i=0;i<36*600;++i){
        f.step(1.f/36);
        peak=std::max(peak,f.live.size());
        bool full=false;
        for(const auto& p:f.live){
            assert(p.alpha>0&&p.alpha<=1&&std::isfinite(p.p.squared()));
            full|=p.alpha==1;
            descending+=p.v.y<0;
            dense+=p.p.y>3&&p.mass>15;
        }
        opaque+=full;
        // Probe the sand down-sun of the contact zone, between both axes.
        const float transmission=light({.6f,0,-3.6f});
        umbra+=transmission==0;
        penumbra+=transmission>0&&transmission<1;
    }
    std::printf("peak=%zu opaque_ticks=%d descending=%d dense_aloft=%d umbra=%d penumbra=%d faces=%u\n",peak,opaque,descending,dense,umbra,penumbra,faces);
    assert(peak<256&&opaque&&descending&&dense&&umbra&&penumbra);
    f.sources.clear();
    for(int i=0;i<36*30;++i)f.step(1.f/36);
    assert(f.live.empty()&&light({.6f,0,-3.6f})==1);
}
