#pragma once
#include "PlanetSurface.h"
namespace OASIS::Sweni {
// Clip the water to the supporting triangles at the actual level. The
// submerged mesh remains the editable native material. No extra bank or cap.
template<class Emit> void Pool(const PlanetSurface& surface,Emit emit){
    const auto& f=SweniFrame();
    const auto center=surface.body.center;
    struct V{WorldPoint r;double h;};
    surface.LocalTriangles(center+f.at({}),74.,[&](WorldPoint a,WorldPoint b,WorldPoint c){
        if(f.local(a-center).norm()>72.)return;
        auto v=[&](WorldPoint p){return V{p-center,stage-surface.body.Altitude(p)};};
        V poly[4];int n=0;V prev=v(c);
        for(auto cur:{v(a),v(b),v(c)}){
            if((prev.h>0.)!=(cur.h>0.)){
                const double t=prev.h/(prev.h-cur.h);
                poly[n++]={prev.r+(cur.r-prev.r)*t,0.};
            }
            if(cur.h>0.)poly[n++]=cur;
            prev=cur;
        }
        for(int i=2;i<n;++i)for(auto s:{poly[0],poly[i-1],poly[i]}){
            const auto u=s.r*(1./s.r.Length());
            emit(center+u*(Planet::Radius+stage),u,s.h);
        }
    });
}
}
