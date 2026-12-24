#pragma once
#include "EarthSoilMesh.h"
#include "HandlingYard.h"

namespace OASIS::Yard {
// Cut at the exact portal/abutment plane before assigning either level.
// Otherwise a native 50 m triangle would stretch across the opening.
template<class Emit> void Highway(WorldPoint center,WorldPoint a,WorldPoint b,WorldPoint c,
                                 Emit output,int depth=0,size_t after=0){
    const auto roadSite=Canada::At((a+b+c)*(1./3.)-center);
    const auto m=(a+b+c)*(1./3.);
    if(roadSite.end>100.||roadSite.Distance()>(roadSite.layby?162.:106.)){output(a,b,c,0.f);return;}
    const double reach=std::max({(a-m).Length(),(b-m).Length(),(c-m).Length()});
    if(Canada::touring&&roadSite.Distance()<=reach+49.){
        // Shared edges must choose identical samples before either face is
        // raised. Never use the face centre to choose a midpoint's height.
        if(!after&&depth<12){
            const auto split=[&](WorldPoint x,WorldPoint y){
                const auto d=x-y;
                const double length2=EarthGeo::Dot(d,d);
                if(length2<=36.)return false;
                const double distance=Canada::At((x+y)*.5-center).Distance();
                return distance<=48.&&(distance<=22.+.5*std::sqrt(length2)||length2>225.);
            };
            const bool ab=split(a,b),bc=split(b,c),ca=split(c,a);
            if(ab||bc||ca){
                const auto sub=[&](WorldPoint x,WorldPoint y,WorldPoint z){
                    Highway(center,x,y,z,output,depth+1);
                };
                if(ab&&bc&&ca){
                    const auto u=(a+b)*.5,v=(b+c)*.5,w=(c+a)*.5;
                    sub(a,u,w);sub(u,b,v);sub(w,v,c);sub(u,v,w);
                }else{
                    // Rotate so ab is split and ca stays whole.
                    if(bc&&!ab){const auto x=a;a=b;b=c;c=x;}
                    else if(ca&&!bc){const auto x=c;c=b;b=a;a=x;}
                    const auto u=(a+b)*.5;
                    sub(a,u,c);
                    if(int(ab)+int(bc)+int(ca)==2){
                        const auto v=(b+c)*.5;
                        sub(u,b,v);sub(u,v,c);
                    }else sub(u,b,c);
                }
                return;
            }
        }
        const auto& ends=Canada::network.ends;
        const auto& path=Canada::Spine();
        auto it=std::lower_bound(ends.begin()+after,ends.end(),roadSite.station-reach-12.,
            [&](size_t i,double station){return path[i].station<station;});
        for(;it!=ends.end()&&path[*it].station<=roadSite.station+reach+12.;++it){
            const auto& k=path[*it];
            if((Canada::UnitVector(m-center)*Planet::Radius-k.p).Length()>reach+30.)continue;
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
    const auto project=[&](WorldPoint p,Canada::Site s){
        if(!Canada::Formed(s))return p;
        // Only a point on the transverse wall has two elevations. Everywhere
        // else use the vertex's own section, including at a change of width.
        if(s.Structure()!=roadSite.Structure()||s.start!=roadSite.start){
            const auto& ends=Canada::network.ends;
            const auto& path=Canada::Spine();
            auto it=std::lower_bound(ends.begin(),ends.end(),roadSite.station-reach-12.,
                [&](size_t i,double t){return path[i].station<t;});
            for(;it!=ends.end()&&path[*it].station<=roadSite.station+reach+12.;++it){
                const auto& k=path[*it];
                if(std::abs(EarthGeo::Dot(p-center-k.p,Canada::NormalAt(*it)))>1.e-5)continue;
                s.start=roadSite.start;s.finish=roadSite.finish;s.bridge=roadSite.bridge;
                s.station=k.station;s.height=k.height;s.raw=k.raw;s.left=k.left;s.right=k.right;
                s.width=roadSite.width;s.survey=k.survey;
                break;
            }
        }
        const auto d=p-center;
        const double h=Canada::Terrain(s).surface;
        const double fade=Canada::Smooth((s.Distance()-32.)/16.);
        return center+Canada::UnitVector(d)*(Planet::Radius+std::lerp(h,d.Length()-Planet::Radius,fade));
    };
    const auto conform=[&](WorldPoint p){
        if(!Canada::touring||roadSite.Distance()>reach+48.)return p;
        return project(p,Canada::At(p-center));
    };
    if(roadSite.flags&Canada::Ferry){output(a,b,c,0.f);return;}
    const auto emit=[&](WorldPoint x,WorldPoint y,WorldPoint z,float color){
        if(std::abs(roadSite.station-Canada::network.arrival)<reach+29.&&
           Canada::At((x+y+z)*(1./3.)-center).ChristmasLot())color=22.f;
        output(conform(x),conform(y),conform(z),color);
    };
    // Here the planet is only the bed or the roof. The independently
    // clipped pavement and structural faces are emitted by RouteWorks.
    if(Canada::touring&&roadSite.Structure()){
        emit(a,b,c,0.f);return;
    }
    // A ramp and the main road can have opposite lateral signs on
    // the same bank. Clip the exposed gravel by its actual extent. The
    // toe of a fill is where the formation meets the surveyed ground.
    if(Canada::touring&&!roadSite.layby&&!roadSite.inTown&&roadSite.end<=-reach){
        if(roadSite.Distance()>reach+48.){output(a,b,c,0.f);return;}
        struct Edge {WorldPoint p,formed;double margin,lane;};
        const auto edge=[&](WorldPoint p){
            const auto s=Canada::At(p-center);
            double margin=s.width-s.Distance();
            if(Canada::Formed(s)&&!(s.flags&Canada::Ramp)&&!s.inTown&&!s.Structure()){
                const double fill=s.height-Canada::FillSlope*std::max(0.,-margin-Canada::Shoulder)-Canada::Survey(s);
                margin=std::max(margin,std::min(fill,48.-s.Distance()));
            }
            return Edge{p,project(p,s),margin,s.width-s.Distance()};
        };
        const Edge v[]={edge(a),edge(b),edge(c)};
        WorldPoint poly[2][4];int n[2]{};double lane[4]{};
        auto u=v[2];
        for(const auto& t:v){
            if((u.margin>0.)!=(t.margin>0.)){
                const double f=u.margin/(u.margin-t.margin);
                const auto p=u.p+(t.p-u.p)*f;
                lane[n[1]]=std::min(0.,std::lerp(u.lane,t.lane,f));
                poly[0][n[0]++]=poly[1][n[1]++]=conform(p);
            }
            const int side=t.margin>0.;
            if(side)lane[n[1]]=t.lane;
            poly[side][n[side]++]=t.formed;
            u=t;
        }
        for(int j=2;j<n[0];++j)output(poly[0][0],poly[0][j-1],poly[0][j],0.f);
        // Partition material only, in the plane of each already formed face.
        // The exposed toe of the fill stays gravel for every finish.
        const auto course=[&](int end){
            if(std::max({lane[0],lane[end-1],lane[end]})<=0.){
                output(poly[1][0],poly[1][end-1],poly[1][end],19.f);return;
            }
            WorldPoint part[2][4];int count[2]{};
            auto prev=poly[1][end];double d=lane[end];
            for(int j:{0,end-1,end}){
                const auto p=poly[1][j];
                const double e=lane[j];
                if((d<0.&&e>0.)||(d>0.&&e<0.)){
                    const auto q=prev+(p-prev)*(d/(d-e));
                    part[0][count[0]++]=part[1][count[1]++]=q;
                }
                if(e<=0.)part[0][count[0]++]=p;
                if(e>=0.)part[1][count[1]++]=p;
                prev=p;d=e;
            }
            for(int i=0;i<2;++i)for(int j=2;j<count[i];++j)
                if(!i&&std::abs(roadSite.station-Canada::network.arrival)<reach+29.&&
                   Canada::At((part[i][0]+part[i][j-1]+part[i][j])*(1./3.)-center).ChristmasLot())
                    output(part[i][0],part[i][j-1],part[i][j],22.f);
                else output(part[i][0],part[i][j-1],part[i][j],i?Canada::RunningCourse:19.f);
        };
        for(int j=2;j<n[1];++j)course(j);
        return;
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
    if(roadSite.dock){clip(edge,Canada::touring?Canada::RunningCourse:19.f);fan(q,count,0.f);return;}
    if(Canada::touring)clip(edge,Canada::RunningCourse);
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
