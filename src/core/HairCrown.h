#pragma once
#include "HairClips.h"

namespace OASIS::Hair02 {
// Drawing only. One record per guide and style, in scalp coordinates.
// The shader matches this layout in t7 during HairCull.
struct CrownLock {
    uint32_t leader;
    float radius,lift,gather;
    float side,back,phase,cycles;
};
static_assert(sizeof(CrownLock)==32);

inline std::vector<CrownLock> crownLocks(const Scalp& s,const HairClips& clips){
    std::vector<CrownLock> result(HairStyle::FitCount*s.guides.size());
    // Keep the same lock scale across all styles, including loose hair.
    // Use the crown barrette's actual width, including its rim, and the
    // radius used to stand it off the head. Their geometric mean is the
    // grouping radius, between the scale of a guide and the whole clasp.
    const auto& bar=clips.ranges[HairStyle::Crown];
    double span=0,top=s.earMax.y;
    for(unsigned i=0;i<bar.count;i++)
        span=std::max(span,2.*std::abs(clips.mesh[bar.first+i].p.x));
    for(auto p:s.origins)top=std::max(top,p.y);
    double gap=*std::max_element(s.reach.begin(),s.reach.end());
    double radius=std::sqrt(gap*span);
    auto build=[&](unsigned style){
        const auto begin=HairClips::pathStart(style,s.guides.size());
        auto captured=[&](unsigned g){return style!=HairStyle::Loose&&clips.paths[begin+g*HairClips::samples].w>0;};
        std::vector<unsigned> leaders;
        for(unsigned g=0;g<s.guides.size();++g){
            V p=s.origins[g];
            unsigned leader=g;
            double best=radius;
            for(auto k:leaders){
                V q=s.origins[k];
                // The live departures decide where a part opens. Never
                // gather a free section into the half-up clasp.
                if(captured(g)!=captured(k))continue;
                double d=norm(p-q);
                if(d<best){best=d;leader=k;}
            }
            if(leader==g)leaders.push_back(g);
            V q=s.origins[leader];
            // A common outward direction and wave for each group. One cycle
            // spans the geometric mean of reference length and clip width.
            // Continuous across the midline, including at the apex.
            V out=HairClips::unit({q.x,span,q.z});
            double height=top>s.earMax.y?std::clamp((p.y-s.earMax.y)/(top-s.earMax.y),0.,1.):0;
            auto& lock=result[style*s.guides.size()+g];
            lock.leader=leader;
            lock.radius=float(radius);
            lock.lift=float(radius*height*height*(3-2*height));
            lock.gather=radius>0?float(std::max(0.,1-gap/radius)):0;
            lock.side=float(out.x);lock.back=float(out.z);
            lock.phase=float(Scalp::radical(leader+1,2));
            lock.cycles=span>0?float(std::sqrt(s.guides[leader].drop/span)):0;
        }
    };
    for(unsigned style=0;style<HairStyle::FitCount;++style)build(style);
    return result;
}
}
