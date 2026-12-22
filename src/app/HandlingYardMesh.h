#pragma once
#include "EarthSoilMesh.h"
#include "HandlingYard.h"

namespace OASIS::Yard {
// Cut the lane bands out of each resident support triangle. Clipping the
// original triangle avoids floating pavement and duplicate depth surfaces.
template<class Emit> void Highway(WorldPoint center,WorldPoint a,WorldPoint b,WorldPoint c,Emit emit,int depth=0){
    const auto roadSite=Canada::At((a+b+c)*(1./3.)-center);
    if(roadSite.end>100.||roadSite.Distance()>(roadSite.layby?162.:106.)){emit(a,b,c,0.f);return;}
    // The native support is 50 m. Refine only the paint where the field
    // bends, changes carriageway or meets a ramp inside a single triangle.
    // Midpoints remain on the original support plane.
    if(depth<4&&Canada::touring){
        const auto m=(a+b+c)*(1./3.);
        const double reach=std::max({(a-m).Length(),(b-m).Length(),(c-m).Length()});
        if(roadSite.Distance()<=reach+10.&&reach>3.){
            const auto A=Canada::At(a-center),B=Canada::At(b-center),C=Canada::At(c-center);
            if(std::abs((A.lateral+B.lateral+C.lateral)/3.-roadSite.lateral)>.16||
               A.flags!=B.flags||B.flags!=C.flags||A.flags!=roadSite.flags||reach>19.){
                const auto ab=(a+b)*.5,bc=(b+c)*.5,ca=(c+a)*.5;
                Highway(center,a,ab,ca,emit,depth+1);Highway(center,ab,b,bc,emit,depth+1);
                Highway(center,ca,bc,c,emit,depth+1);Highway(center,ab,bc,ca,emit,depth+1);
                return;
            }
        }
    }
    if(roadSite.flags&Canada::Ferry){emit(a,b,c,0.f);return;}
    struct V {WorldPoint p;double x,along;};
    std::array<V,16> q{},next{},left{};
    int count=0;
    for(auto p:{a,b,c}){
        const auto s=Canada::At(p-center);
        const double lateral=std::copysign(std::max(0.,s.Distance()-s.width+roadSite.width),s.lateral);
        q[count++]={p,lateral,-s.end};
    }
    const auto fan=[&](const auto& points,int n,float color){
        for(int i=2;i<n;++i)emit(points[0].p,points[i-1].p,points[i].p,color);
    };
    const auto clip=[&](double x,float color,bool end=false){
        if(!count)return;
        int n=0,l=0,hits=0;
        WorldPoint cut[2]{};
        auto u=q[count-1];
        for(int j=0;j<count;++j){
            const auto v=q[j];
            const double lo=end?u.along:u.x,hi=end?v.along:v.x;
            if((lo<x)!=(hi<x)){
                const double t=(x-lo)/(hi-lo);
                const V p{u.p+(v.p-u.p)*t,end?std::lerp(u.x,v.x,t):x,std::lerp(u.along,v.along,t)};
                next[n++]=left[l++]=p;
                if(hits<2)cut[hits++]=p.p;
            }
            if(hi<x)left[l++]=v;else next[n++]=v;
            u=v;
        }
        fan(left,l,color);
        if(hits==2&&roadSite.bridge&&!roadSite.dock&&std::abs(x)==roadSite.width){
            const auto a0=cut[0],b0=cut[1],up=(a0-center)*(1./Planet::Radius);
            const auto a1=a0+up*.68,b1=b0+up*.68;
            emit(a0,b0,a1,19.f);emit(a1,b0,b1,19.f);
            emit(a1,b0,a0,19.f);emit(b1,b0,a1,19.f);
        }
        count=n;q=next;
    };
    if(roadSite.end>-100.)clip(0.,0.f,true);
    const double edge=roadSite.width;
    clip(-edge,0.f);
    if(roadSite.dock){clip(edge,19.f);fan(q,count,0.f);return;}
    clip(-edge+.85,67.f);clip(-edge+1.02,74.f);
    if(!(roadSite.flags&Canada::Ramp)){
        clip(-.085,67.f);clip(.085,roadSite.flags&Canada::Motorway?74.f:73.f);
    }
    clip(edge-1.02,67.f);clip(edge-.85,74.f);clip(edge,67.f);
    const auto* lot=roadSite.layby;
    if(!lot||!count){fan(q,count,0.f);return;}
    // Split the remaining roadside polygon in the parking area's own frame.
    // Use the same planes for virgin terrain and the technical surface.
    const auto axis=[&](WorldPoint direction){
        for(int i=0;i<count;++i)
            q[i].x=EarthGeo::Dot(Canada::UnitVector(q[i].p-center)*Planet::Radius-lot->p,direction);
    };
    axis(lot->along);clip(-28.,0.f);
    axis(lot->along*(-1.));clip(-28.,0.f);
    axis(lot->side*(-1.));clip(lot->winter?-31.:-62.,0.f);
    if(lot->winter){fan(q,count,67.f);return;}
    axis(lot->side);clip(32.,19.f);
    axis(lot->along);clip(0.,19.f);
    fan(q,count,14.f);
}

// Use the native triangle on both sides of the apron. Clip only the paint
// boundary, after replacement of any edited 2 m detail leaves.
template<class Emit> void Paint(WorldPoint centre,WorldPoint a,WorldPoint b,WorldPoint c,Emit emit){
    const auto m=(a+b+c)*(1./3.)-centre-Centre();
    if(std::abs(m.x)>160.||std::abs(m.z)>160.||std::abs(m.y)>500.){
        emit(a,b,c,false);return;
    }
    const auto edge=Up()*(HalfPad/Planet::Radius);
    const WorldPoint planes[]{East()+edge,edge-East(),North()+edge,edge-North()};
    std::vector<WorldPoint> poly{a,b,c},inside,outside;
    for(auto n:planes){
        if(poly.empty())return;
        inside.clear();outside.clear();
        auto u=poly.back();auto du=EarthGeo::Dot(n,u-centre);
        for(auto v:poly){
            const double dv=EarthGeo::Dot(n,v-centre);
            if((du>=0.)!=(dv>=0.)){
                const auto hit=u+(v-u)*(du/(du-dv));
                inside.push_back(hit);outside.push_back(hit);
            }
            (dv>=0.?inside:outside).push_back(v);
            u=v;du=dv;
        }
        EarthSoilCut::Fan(outside,[&](auto x,auto y,auto z){emit(x,y,z,false);});
        poly.swap(inside);
    }
    EarthSoilCut::Fan(poly,[&](auto x,auto y,auto z){emit(x,y,z,true);});
}
template<class Emit> void Surface(const Planet& body,WorldPoint a,WorldPoint b,WorldPoint c,Emit emit){
    const auto road=[&](WorldPoint x,WorldPoint y,WorldPoint z,bool lot){
        if(lot)emit(x,y,z,67.f);
        else Highway(body.center,x,y,z,emit);
    };
    const auto urban=[&](WorldPoint x,WorldPoint y,WorldPoint z,Pavement::Bed bed){
        if(bed==Pavement::Bed::Native)Paint(body.center,x,y,z,road);
        else emit(x,y,z,40.f+float(bed));
    };
    if(Canada::touring)Highway(body.center,a,b,c,emit);
    else if(!Pavement::Partition(body,a,b,c,urban))Paint(body.center,a,b,c,road);
}
}
