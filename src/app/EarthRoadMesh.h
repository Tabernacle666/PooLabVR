#pragma once
#include "../core/EarthRoadMask.h"
// Roads are generated from vector centre lines at metric widths, clipped to
// the native support triangle. No separate flat map or elevation guess.
namespace OASIS {
template<class Emit> void MontrealRoadTriangles(const Planet& body,WorldPoint a,WorldPoint b,WorldPoint c,Emit emit){
    if(!ActiveEarthRoadMask||!ActiveEarthRoadMask->HasVectors())return;
    const auto rel=(a+b+c)*(1./3.)-body.center;
    if(!ActiveEarthAtlas->MontrealIsland(rel))return;
    const auto u=b-a,v=c-a;
    const double det=u.x*v.z-u.z*v.x;
    if(std::abs(det)<1.e-8)return;
    const double minX=std::min({a.x,b.x,c.x})-body.center.x,maxX=std::max({a.x,b.x,c.x})-body.center.x;
    const double minZ=std::min({a.z,b.z,c.z})-body.center.z,maxZ=std::max({a.z,b.z,c.z})-body.center.z;
    const auto put=[&](double x,double z,double lift){
        x+=body.center.x;z+=body.center.z;
        const double dx=x-a.x,dz=z-a.z;
        const double s=(dx*v.z-dz*v.x)/det,t=(u.x*dz-u.z*dx)/det;
        return WorldPoint{x,a.y+s*u.y+t*v.y+lift,z};
    };
    ActiveEarthRoadMask->Visit(minX,minZ,maxX,maxZ,[&](const EarthRoadMask::Segment& segment){
        const double dx=segment.bx-segment.ax,dz=segment.bz-segment.az,len=std::hypot(dx,dz);
        if(len<.1)return;
        const double tx=dx/len,tz=dz/len,rx=-tz,rz=tx;
        const auto strip=[&](double offset,double half,double begin,double end,float material,double lift){
            struct P{double x,z;};
            auto point=[&](double s,double o){return P{segment.ax+tx*s+rx*o,segment.az+tz*s+rz*o};};
            std::vector<P> poly{point(begin,offset-half),point(begin,offset+half),point(end,offset+half),point(end,offset-half)};
            const WorldPoint triangle[]{a,b,c};
            for(unsigned i=0;i<3&&!poly.empty();++i){
                const auto p=triangle[i]-body.center,q=triangle[(i+1)%3]-body.center;
                auto d=[&](P t){return ((q.x-p.x)*(t.z-p.z)-(q.z-p.z)*(t.x-p.x))*(det>0.?1.:-1.);};
                std::vector<P> next;P last=poly.back();double dl=d(last);
                for(P cur:poly){
                    const double dc=d(cur);
                    if((dl>=0.)!=(dc>=0.)){const double k=dl/(dl-dc);next.push_back({last.x+(cur.x-last.x)*k,last.z+(cur.z-last.z)*k});}
                    if(dc>=0.)next.push_back(cur);last=cur;dl=dc;
                }
                poly=std::move(next);
            }
            for(size_t i=1;i+1<poly.size();++i){
                auto p=put(poly[0].x,poly[0].z,lift),q=put(poly[i].x,poly[i].z,lift),r=put(poly[i+1].x,poly[i+1].z,lift);
                const auto x=q-p,y=r-p;if(x.z*y.x-x.x*y.z<0.)std::swap(q,r);
                if(std::abs(x.x*y.z-x.z*y.x)>1.e-9)emit(p,q,r,material);
            }
        };
        const double w=segment.HalfWidth();
        strip(0.,w,-.12,len+.12,23.f,.022);
        if(segment.kind==0){
            // A divided carriageway: three normal lanes, white edges and dashes.
            strip(-w+.12,.07,0.,len,25.f,.034);strip(w-.12,.07,0.,len,25.f,.034);
            const double phase=std::fmod(std::abs(segment.ax*tx+segment.az*tz),9.);
            for(double start=-phase;start<len;start+=9.){
                const double l=std::max(0.,start),r=std::min(len,start+3.);
                if(r>l){strip(-w/3.,.075,l,r,25.f,.034);strip(w/3.,.075,l,r,25.f,.034);}
            }
        }else if(segment.kind>=2&&segment.kind<=4)strip(0.,.075,0.,len,24.f,.034);
    });
}
}
