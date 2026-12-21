#pragma once
#include "../nacre/Garden.h"
#include "Portal.h"

namespace OASIS::Strates {
// A common cut crystal facet shared by all the exposed boundaries. Positions
// stay planar for exact drilling. Only the optical microfacets tilt.
struct Crystal {
    static constexpr unsigned model=Nacre::Garden::Total;
    static constexpr float depth=.023f;
    static void add(MG2::SceneData& all){
        all.resize(model+2);
        for(int lod=0;lod<2;lod++){
            auto& m=all[model+lod].emplace_back();
            int steps=lod?1:16;
            for(int y=0;y<=steps;y++)for(int x=0;x<=steps;x++){
                float a=float(x)/steps,b=float(y)/steps;
                float nx=(x==0?-1:x==steps?1:.3f*std::sin(a*18+b*11));
                float ny=(y==0?-1:y==steps?1:.27f*std::cos(b*19-a*8));
                auto k=Nacre::Garden::vertex(m,{a,b,0},lod?V{0,0,1}:V{nx*.52f,ny*.52f,1}.unit());
                if(x&&y)Nacre::Garden::quad(m,k-steps-2,k-steps-1,k,k-1);
            }
        }
    }
};
}
