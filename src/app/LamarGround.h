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
    unsigned applied{};
    int64_t lastX=INT64_MIN,lastZ=INT64_MIN;
    bool settled{};
    double previous{};
    void Begin(){applied=0;}
    // The soil already holds the integrated traffic. Only reconstruct the
    // last visible impressions in a newly resolved footprint neighbourhood.
    void Wake(Ground& g,EarthSoilAdmission& soil,WorldPoint viewer,double time,unsigned count){
        if(!count||viewer.z< -22.||viewer.z>width+22.)return;
        // Before even the earliest tail reaches this neighbourhood, live
        // contacts are sufficient. Avoid a redundant terrain ray every frame.
        const double earliest=Front(time)-double((count-1)/lanes)*spacing;
        if(earliest+spacing+85.<viewer.x+9.)return;
        const auto ix=int64_t(std::floor(viewer.x)),iz=int64_t(std::floor(viewer.z));
        if(settled&&ix==lastX&&iz==lastZ)return;
        // Do not acknowledge an area while the camera is above inspection height.
        const auto y=g.surface.body.Altitude(g.Floor(viewer.x,viewer.z));
        if(std::abs(viewer.y-y)>12.)return;
        lastX=ix;lastZ=iz;settled=true;
        const double rawZ=viewer.z-PrairieWave(float(viewer.x));
        const int strip=int(std::floor(rawZ/(block*breadth)));
        for(int s=std::max(0,strip-1);s<=std::min(int(lanes/block)-1,strip+1);++s){
            if(unsigned(s)*block>=count)continue;
            const double lead=Front(time)+Shift(s);
            for(unsigned lane=0;lane<block;++lane){
                const unsigned column=s*block+lane;
                if(column>=count||std::abs((column+.5)*breadth-rawZ)>13.)continue;
                const auto last=(count-1-column)/lanes;
                // The moving population writes live contacts. On return, its
                // integrated history plus the final animal's four footfalls
                // along each file define the settled surface. No replay queue.
                VisitStrip(count,lead,unsigned(s),last-last%block,
                    [&](unsigned base,double x,double z,unsigned pattern,double seed,unsigned){
                    const unsigned i=last%block*block+lane;
                    const auto m=Member(pattern,i);
                    const double tail=x+m.x;
                    if(tail<viewer.x+10.){settled=false;return;}
                    if(tail-speed*time>viewer.x+10.)return;
                    const double age=(tail-viewer.x-10.)/speed;
                    Visit(g,soil,viewer,time-age,base+i/block*lanes+i%block,
                        viewer.x+10.,z+m.z,m,seed+m.phase,[](WorldPoint,double){});
                });
            }
        }
    }
    template<class Impact> void Visit(Ground& g,EarthSoilAdmission& soil,WorldPoint viewer,
            double time,unsigned id,double x,double z,Animal m,double phase,Impact impact){
        const double cycles=time*speed/stride+phase;
        for(unsigned leg=0;leg<4;++leg){
            const double step=cycles-Lead(leg);
            const auto last=int64_t(std::floor(step));
            // Derive the interval from the physical inspection window.
            const double fore=x+FootX(leg,m.scale,0.)-viewer.x;
            const auto first=std::min(last,int64_t(std::floor(step-(fore-8.)/stride)));
            for(auto k=first;k>=0;--k){
                const double age=(step-double(k))*stride/speed;
                if(age>time||fore-speed*age< -8.)break;
                const double a=x-speed*age+FootX(leg,m.scale,0.);
                const double b=Across(a,z,phase)+FootZ(leg,m.scale);
                if(std::abs(viewer.x-a)>8.||std::abs(viewer.z-b)>8.)continue;
                const uint64_t token=(uint64_t(id)<<34)|(uint64_t(leg)<<32)|uint32_t(k);
                if(struck.contains(token))continue;
                const auto point=g.Floor(a,b);
                if(std::abs(viewer.y-g.surface.body.Altitude(point))>14.)continue;
                const double mass=1200.*m.scale*m.scale*m.scale;
                const double load=mass*9.81*(leg<2?.29:.21)/stance;
                const double slope=Slope(a,phase),norm=1./std::hypot(1.,slope);
                const auto forward=(g.v.along+g.v.across*slope)*norm;
                const auto side=(g.v.across-g.v.along*slope)*norm;
                if(soil.Hoof(point,forward,side,load,stance*stride/speed)){
                    struck.insert(token);++applied;
                    if(time-age>previous)impact(point,load);
                }
            }
        }
    }
};
}
