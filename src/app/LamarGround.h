#pragma once
#include <climits>
#include "EarthSoilAdmission.h"
#include "BisonModel.h"
#include <unordered_set>

namespace OASIS::Lamar {
struct Ground {
    PlanetSurface surface;
    LamarValley v;
    WorldPoint ToWorld(double x,double z,double elevation)const{
        return surface.body.center+v.Relative(x,z)*(1.+elevation/Planet::Radius);
    }
    WorldPoint Floor(double x,double z)const{
        const auto p=ToWorld(x,z,0.);
        if(auto h=surface.RadialContact(p))return *h;
        return surface.Warp(p);
    }
    struct Tile {WorldPoint center,x,z;};
    // Cache terrain in a moving window of fixed world samples. Translation
    // stays continuous between MT2 updates, including when a group changes tier.
    struct Sample {int index=INT_MIN;Tile t;};
    std::vector<Sample> cache=std::vector<Sample>(lanes/block*2048);
    Tile SampleAt(double x,unsigned strip){
        constexpr double step=16.;
        int k=int(std::floor(x/step));
        auto get=[&](int i){
            auto& s=cache[strip*2048+(unsigned(i)&2047u)];
            if(s.index!=i){
                const double a=i*step,b=(strip+.5)*block*breadth;
                auto sample=[&](double u,double w){
                    auto p=ToWorld(u,w,0.);
                    return surface.Warp(p);
                };
                s.t={sample(a,b),(sample(a+8,b)-sample(a-8,b))*(1./16.),
                    (sample(a,b+10)-sample(a,b-10))*.05};
                s.index=i;
            }
            return s.t;
        };
        auto a=get(k),b=get(k+1);
        const double f=x/step-k;
        auto mix=[f](WorldPoint m,WorldPoint n){return m+(n-m)*f;};
        return {mix(a.center,b.center),mix(a.x,b.x),mix(a.z,b.z)};
    }
};
// Quantized historical contacts are materialized on approach, including
// paused inspection. Edits belong to SoilPatch and survive flying away.
struct Tracks {
    std::unordered_set<uint64_t> struck;
    unsigned budget{},applied{};
    double previous{};
    void Begin(){budget=16;applied=0;}
    template<class Impact> void Visit(Ground& g,EarthSoilAdmission& soil,WorldPoint viewer,
            double time,unsigned id,double x,double z,Animal m,double phase,Impact impact){
        if(!budget)return;
        const double cycles=time*speed/stride+phase;
        for(unsigned leg=0;leg<4;++leg){
            const double step=cycles-Lead(leg);
            const auto last=int64_t(std::floor(step));
            for(int back=0;back<3&&budget;++back){
                const auto k=last-back;
                const double age=(step-double(k))*stride/speed;
                if(age>time)continue;
                const double a=x-speed*age+FootX(leg,m.scale,0.);
                const double b=z+FootZ(leg,m.scale);
                if(std::abs(viewer.x-a)>8.||std::abs(viewer.z-b)>8.)continue;
                const uint64_t token=(uint64_t(id)<<34)|(uint64_t(leg)<<32)|uint32_t(k);
                if(struck.contains(token))continue;
                const auto point=g.Floor(a,b);
                if(std::abs(viewer.y-g.surface.body.Altitude(point))>14.)continue;
                const double mass=1200.*m.scale*m.scale*m.scale;
                const double load=mass*9.81*(leg<2?.29:.21)/stance;
                if(soil.Hoof(point,g.v.along,g.v.across,load,stance*stride/speed)){
                    struck.insert(token);--budget;++applied;
                    if(time-age>previous)impact(point,load);
                }
            }
        }
    }
};
}
