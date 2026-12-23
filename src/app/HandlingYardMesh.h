#pragma once
#include "EarthSoilMesh.h"
#include "HandlingYard.h"

namespace OASIS::Yard {
// Cut at the exact portal/abutment plane before assigning either level.
// Otherwise a native 50 m triangle would stretch across the opening.
template<class Emit> void Highway(WorldPoint center,WorldPoint a,WorldPoint b,WorldPoint c,
                                 Emit output,int depth=0,size_t after=0){
    const auto roadSite=Canada::At((a+b+c)*(1./3.)-center);
    if(roadSite.end>100.||roadSite.Distance()>(roadSite.layby?162.:106.)){output(a,b,c,0.f);return;}
    const auto m=(a+b+c)*(1./3.);
    const double reach=std::max({(a-m).Length(),(b-m).Length(),(c-m).Length()});
    if(Canada::touring&&roadSite.Distance()<=reach+49.){
        const double target=roadSite.Distance()<=reach+22.?4.:10.;
        if(depth<5&&reach>target){
            const auto ab=(a+b)*.5,bc=(b+c)*.5,ca=(c+a)*.5;
            Highway(center,a,ab,ca,output,depth+1);Highway(center,ab,b,bc,output,depth+1);
            Highway(center,ca,bc,c,output,depth+1);Highway(center,ab,bc,ca,output,depth+1);
            return;
        }
        const auto& ends=Canada::network.ends;
        const auto& path=Canada::Spine();
        auto it=std::lower_bound(ends.begin()+after,ends.end(),roadSite.station-reach-12.,
            [&](size_t i,double station){return path[i].station<station;});
        for(;it!=ends.end()&&path[*it].station<=roadSite.station+reach+12.;++it){
            const auto& k=path[*it];
            if((m-center-k.p).Length()>Planet::Radius*.001+reach)continue;
            const auto axis=Canada::NormalAt(*it);
            const auto test=[&](WorldPoint v){return EarthGeo::Dot(v-center-k.p,axis);};
            const double u=test(a),v=test(b),w=test(c);
            if(std::min({u,v,w})>=-1.e-6||std::max({u,v,w})<=1.e-6)continue;
            for(double sign:{-1.,1.}){
                WorldPoint q[4];int n=0;
                auto prev=c;double d=w*sign;
                for(auto p:{a,b,c}){
                    const double e=test(p)*sign;
                    if((d<0.)!=(e<0.))q[n++]=prev+(p-prev)*(d/(d-e));
                    if(e>=0.)q[n++]=p;
                    prev=p;d=e;
                }
                for(int j=2;j<n;++j)Highway(center,q[0],q[j-1],q[j],output,depth+1,size_t(it-ends.begin())+1);
            }
            return;
        }
    }
    const auto conform=[&](WorldPoint p){
        if(!Canada::touring||roadSite.Distance()>reach+48.)return p;
        auto s=Canada::At(p-center);
        if(!Canada::Formed(s))return p;
        // A vertex shared by two levels belongs to the side of its face.
        s.start=roadSite.start;s.finish=roadSite.finish;s.bridge=roadSite.bridge;
        s.width=roadSite.width;
        const auto d=p-center;
        const double h=Canada::Terrain(s).surface;
        const double fade=Canada::Smooth((s.Distance()-32.)/16.);
        return center+Canada::UnitVector(d)*(Planet::Radius+std::lerp(h,d.Length()-Planet::Radius,fade));
    };
    const auto emit=[&](WorldPoint x,WorldPoint y,WorldPoint z,float color){
        output(conform(x),conform(y),conform(z),color);
    };
    if(roadSite.flags&Canada::Ferry){output(a,b,c,0.f);return;}
    // Here the planet is only the bed or the roof. The independently
    // clipped pavement and structural faces are emitted by RouteWorks.
    if(Canada::touring&&roadSite.Structure()){
        emit(a,b,c,0.f);return;
    }
    // The two closest roads can have opposite lateral signs even on
    // the same grassy median. Never interpolate a new centreline there.
    if(Canada::touring&&!roadSite.layby&&!roadSite.inTown&&
       roadSite.Distance()>reach+std::max(roadSite.width,9.)+1.65){
        emit(a,b,c,0.f);return;
    }
    struct V {WorldPoint p;double x,along;};
    std::array<V,16> q{},next{},left{};
    int count=0;
    for(auto p:{a,b,c}){
        const auto s=Canada::At(p-center);
        double lateral=std::copysign(std::max(0.,s.Distance()-s.width+roadSite.width),s.lateral);
        if(Canada::touring){
            const double radius=(p-m).Length()+.01;
            if(roadSite.Distance()+s.Distance()>radius&&s.lateral*roadSite.lateral<0.)
                lateral=std::copysign(std::abs(lateral),roadSite.lateral);
        }
        q[count++]={p,lateral,-s.end};
    }
    const auto fan=[&](const auto& points,int n,float color){
        for(int i=2;i<n;++i)emit(points[0].p,points[i-1].p,points[i].p,color);
    };
    const auto clip=[&](double x,float color,bool end=false){
        if(!count)return;
        int n=0,l=0;
        auto u=q[count-1];
        for(int j=0;j<count;++j){
            const auto v=q[j];
            const double lo=end?u.along:u.x,hi=end?v.along:v.x;
            if((lo<x)!=(hi<x)){
                const double t=(x-lo)/(hi-lo);
                const V p{u.p+(v.p-u.p)*t,end?std::lerp(u.x,v.x,t):x,std::lerp(u.along,v.along,t)};
                next[n++]=left[l++]=p;
            }
            if(hi<x)left[l++]=v;else next[n++]=v;
            u=v;
        }
        if(color<0.f){
            // Longitudinal cuts across the right verge. The apron and
            // sidewalk share an edge, so no coplanar overlays are needed.
            const auto strip=[&](double lo,double hi,float mat){
                auto poly=left,tmp=left;
                int m=l;
                for(int plane=0;plane<2&&m;++plane){
                    const auto dist=[&](const V& v){
                        const double u=EarthGeo::Dot(v.p-center-Canada::network.village.p,Canada::network.village.along);
                        return plane==0?u-lo:hi-u;
                    };
                    int nout=0;auto prev=poly[m-1];
                    for(int j=0;j<m;++j){
                        const auto cur=poly[j];const double a0=dist(prev),a1=dist(cur);
                        if((a0>=0.)!=(a1>=0.)){
                            const double t=a0/(a0-a1);
                            tmp[nout++]={prev.p+(cur.p-prev.p)*t,std::lerp(prev.x,cur.x,t),0.};
                        }
                        if(a1>=0.)tmp[nout++]=cur;
                        prev=cur;
                    }
                    m=nout;poly=tmp;
                }
                fan(poly,m,mat);
            };
            constexpr double span=Canada::Village::forecourt;
            strip(-span,span,67.f);
            const float verge=color== -1.f?0.f:68.f;
            strip(-1000.,-span,verge);
            strip(span,1000.,verge);
        }else fan(left,l,color);
        count=n;q=next;
    };
    if(roadSite.end>-100.)clip(0.,0.f,true);
    const double edge=roadSite.width;
    // Clip the station apron and two sidewalk strips into the same native
    // triangles as the 138. Leave the access open through the right sidewalk.
    const bool town=Canada::touring&&roadSite.station<215.&&roadSite.end<20.;
    if(town){
        clip(-Canada::Village::depth,0.f);
        clip(-edge-1.65,-1.f);
        clip(-edge,-2.f);
    }else{
        if(Canada::touring)clip(-edge-1.6,0.f);
        clip(-edge,0.f);
    }
    if(roadSite.dock){clip(edge,19.f);fan(q,count,0.f);return;}
    if(Canada::touring)clip(edge,19.f);
    else{
        clip(-edge+.85,67.f);clip(-edge+1.02,74.f);
        if(!(roadSite.flags&Canada::Ramp)){
            clip(-.085,67.f);clip(.085,roadSite.flags&Canada::Motorway?74.f:73.f);
        }
        clip(edge-1.02,67.f);clip(edge-.85,74.f);clip(edge,67.f);
    }
    if(town)clip(edge+1.65,68.f);
    else if(Canada::touring&&!roadSite.layby)clip(edge+1.6,0.f);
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
