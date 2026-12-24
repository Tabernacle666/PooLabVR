#pragma once
#include "EarthSoilMesh.h"
#include "TunnelShell.h"
#include <map>

namespace OASIS::RouteWorks {
// Same page and cell keys as the native terrain. Built once after the route
// is loaded. Async edits share this immutable index with initial admissions.
class FixtureIndex {
    using Fixtures=std::multimap<GpuTileKey,std::pair<size_t,const Canada::Board*>>;
    std::map<GpuTileKey,Fixtures> pages_;
public:
    explicit FixtureIndex(const PlanetSurface& surface){
        if(!Canada::touring)return;
        const auto own=[&](size_t i,const Canada::Board* board){
            const auto p=surface.body.center+Canada::Spine()[i].p-surface.Origin();
            pages_[GpuTileKey::At(p,PlanetSurface::Page)].emplace(
                GpuTileKey::At(p,PlanetSurface::Step),std::pair{i,board});
        };
        for(const auto& board:Canada::network.boards)own(board.index,&board);
        for(const size_t i:Canada::network.works)own(i,nullptr);
    }
    const Fixtures& At(GpuTileKey key)const{
        static const Fixtures empty;
        const auto it=pages_.find(key);
        return it==pages_.end()?empty:it->second;
    }
};

// The NRN stations delimit the structure, including very short crossings.
// Shared transverse planes keep the two sides of every joint coincident.
template<class Emit> void Build(const PlanetSurface& surface,size_t i,Emit face,
                                const std::vector<EarthSoilCut>* overlays=nullptr){
    const auto& path=Canada::Spine();
    const auto& a=path[i];const auto& b=path[i+1];
    const double w=a.spanWidth,length=b.station-a.station;
    const bool first=a.station==a.start,last=b.station==a.finish;
    const auto s0=Canada::Across(Canada::Axis(i),a.p),s1=Canada::Across(Canada::Axis(i+1),b.p);
    const auto point=[&](double x,double y,double z){
        const double t=x/length;
        const auto p=a.p+(b.p-a.p)*t+(s0+(s1-s0)*t)*z;
        return surface.body.center+Canada::UnitVector(p)*(Planet::Radius+std::lerp(a.height,b.height,t)+y);
    };
    const auto quad=[&](WorldPoint p,WorldPoint q,WorldPoint r,WorldPoint s,float mat){
        face(p,q,r,mat);face(p,r,s,mat);
    };
    // Only contact leaves on this pavement replace its top. Excavating
    // below the span or driving on the hill can never punch through it.
    // A page can retain edits from many spans. Cull once per segment
    // in the same radius-only coordinates as Leaf::Mid and the spine.
    std::vector<const EarthSoilCut*> nearby;
    if(overlays&&!overlays->empty()){
        const auto mid=(a.p+b.p)*.5;
        const double reach=(b.p-a.p).Length()*.5+w+4.; // includes 2 m leaf and curvature
        for(const auto& cut:*overlays){
            const auto delta=(cut.leaf->Mid()-surface.body.center)-mid;
            if(EarthGeo::Dot(delta,delta)<=reach*reach)nearby.push_back(&cut);
        }
    }
    const auto pavement=[&](WorldPoint p,WorldPoint q,WorldPoint r,float paint){
        if(nearby.empty()){face(p,q,r,paint);return;}
        struct Piece {WorldPoint p,q,r;size_t index;};
        std::vector<Piece> stack{{p,q,r,0}};
        while(!stack.empty()){
            const auto v=stack.back();stack.pop_back();
            if(v.index==nearby.size()){
                EarthSoilCut::NativeFace(v.p,v.q,v.r,nearby,[&](WorldPoint x,WorldPoint y,WorldPoint z){
                    face(x,y,z,paint);
                });
                continue;
            }
            nearby[v.index]->Outside(v.p,v.q,v.r,[&](WorldPoint l,WorldPoint m,WorldPoint n){
                stack.push_back({l,m,n,v.index+1});
            });
        }
    };
    const auto left=point(0,0,-w),right=point(0,0,w);
    const auto endLeft=point(length,0,-w),endRight=point(length,0,w);
    pavement(left,right,endRight,Canada::RunningCourse);pavement(left,endRight,endLeft,Canada::RunningCourse);
    if(a.flags&Canada::Bridge){
        const auto slab=[&](double x,double to,double top,double bottom){
            const auto l=point(x,bottom,-w),r=point(x,bottom,w);
            const auto m=point(to,bottom,-w),n=point(to,bottom,w);
            const auto L=point(x,top,-w),R=point(x,top,w);
            const auto M=point(to,top,-w),N=point(to,top,w);
            quad(l,m,n,r,68);quad(l,L,M,m,68);quad(n,N,R,r,68);
            if(top<0.){quad(l,r,R,L,68);quad(n,m,M,N,68);}
        };
        slab(0.,length,0.,-.5);
        // Four-metre pitch is continuous over NRN edge boundaries.
        constexpr double pitch=BridgeTrial::Module;
        const double offset=a.station-a.start;
        for(double x=pitch*std::floor(offset/pitch)-offset;x<length;x+=pitch)
            if(x+.22>0.)slab(std::max(0.,x),std::min(length,x+.22),-.5,-.76);
        if(first)slab(0.,std::min(length,1.),-.5,-1.70);
        if(last)slab(std::max(0.,length-1.),length,-.5,-1.70);
        for(double z:{-w,w}){
            const double edge=std::copysign(w-.24,z);
            for(double y:{.28,.54}){
                const auto p=point(0,y,edge),q=point(length,y,edge);
                const auto r=point(length,y+.18,z),s=point(0,y+.18,z);
                quad(p,q,r,s,78);quad(s,r,q,p,78);
            }
            for(double x=std::ceil(offset/pitch)*pitch-offset;x<length;x+=pitch){
                const double e=std::min(length,x+.14);
                const auto p=point(x,0,z),q=point(e,0,z),r=point(e,.74,z),s=point(x,.74,z);
                quad(p,q,r,s,78);quad(s,r,q,p,78);
            }
        }
    }else{
        // The workshop portal and interior are swept at the measured grade.
        // Two real terminal sections are needed even for a single-edge bore.
        const int count=std::max(first&&last?2:1,int(std::ceil(length/4.)));
        for(int j=0;j<count;++j){
            const bool entry=first&&j==0,exit=last&&j==count-1;
            const double x=entry?-BridgeTrial::Portal:exit?BridgeTrial::Portal-2.:0.;
            const double step=length/count;
            const auto transform=[&](WorldPoint p){
                const double t=p.x-x;
                const double along=t<0.?t:t>2.?length+t-2.:(j+.5*t)*step;
                return point(along,p.y,p.z*(w/BridgeTrial::BoreRadius));
            };
            BridgeTrial::Lining(x,[&](WorldPoint p,WorldPoint q,WorldPoint r,WorldPoint s,float mat){
                quad(transform(p),transform(q),transform(r),transform(s),mat);
            },false);
        }
    }
    // Abutments and portal wings close the exact jump between the
    // ordinary cut/fill section outside and the natural level inside.
    const auto end=[&](double x,const Canada::Knot& k){
        Canada::Site s{};
        s.raw=k.raw;s.left=k.left;s.right=k.right;s.height=k.height;s.width=w;
        s.bridge=(a.flags&Canada::Bridge)!=0;s.start=a.start;s.finish=a.finish;s.station=k.station;
        s.survey=k.survey;
        // Close the portal above the cast arch at the actual surveyed roof.
        if(!s.bridge&&s.survey.width>0.f){
            for(double z:{-w,0.}){
                s.lateral=z;
                const auto left=point(x,Canada::Survey(s)-k.height,z);
                s.lateral=z+w;
                const auto right=point(x,Canada::Survey(s)-k.height,z+w);
                const auto l=point(x,BridgeTrial::Crown,z),r=point(x,BridgeTrial::Crown,z+w);
                quad(l,r,right,left,68);quad(left,right,r,l,68);
            }
        }
        const auto wall=[&](double z){
            s.lateral=z;
            const auto bottom=Canada::Terrain(s).surface-k.height,top=Canada::Formation(s).surface-k.height;
            return std::pair{point(x,bottom,z),point(x,top,z)};
        };
        for(double side:{-1.,1.}){
            double z=s.bridge?0.:w;
            auto prev=wall(side*z);
            const double limit=s.survey.width>0.f?48.:w+14.;
            while(z<limit){
                z=std::min(z+.5,limit);
                const auto next=wall(side*z);
                if(s.survey.width>0.f&&(prev.first-prev.second).Length()<1.e-7&&
                   (next.first-next.second).Length()<1.e-7){prev=next;continue;}
                quad(prev.first,prev.second,next.second,next.first,68);
                quad(next.first,next.second,prev.second,prev.first,68);
                prev=next;
            }
        }
    };
    if(first)end(0.,a);
    if(last)end(length,b);
}
}
