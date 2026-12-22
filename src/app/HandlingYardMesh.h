#pragma once
#include "EarthSoilMesh.h"

namespace OASIS::Yard {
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
template<class Emit> void Hearths(const PlanetSurface& surface,Emit emit){
    const auto cross=[](WorldPoint a,WorldPoint b){
        return WorldPoint{a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};
    };
    const auto face=[&](WorldPoint a,WorldPoint b,WorldPoint c,WorldPoint outward,float paint){
        auto n=cross(b-a,c-a);
        if(EarthGeo::Dot(n,outward)<0.){std::swap(b,c);n=n*(-1.);}
        emit(a,b,c,n*(1./n.Length()),paint);
    };
    const auto solid=[&](WorldPoint center,WorldPoint u,WorldPoint v,WorldPoint w,int sides,float coat,float ends){
        auto rim=[&](int i){
            const double angle=6.283185307179586*i/sides;
            return u*std::cos(angle)+v*std::sin(angle);
        };
        for(int i=0;i<sides;++i){
            const auto a=rim(i),b=rim(i+1);
            face(center+a-w,center+b-w,center+b+w,a+b,coat);
            face(center+a-w,center+b+w,center+a+w,a+b,coat);
            face(center+w,center+a+w,center+b+w,w,ends);
            face(center-w,center+a-w,center+b-w,w*(-1.),ends);
        }
    };
    const auto e=East(),u=Up(),n=North();
    for(double x:{-1.,1.}){
        const auto g=surface.RadialContact(surface.body.center+Point(FireX+x,FireZ));
        if(!g)continue;
        const auto origin=*g+u*SandHeight;
        for(int j=0;j<13;++j){
            const double a=6.283185307179586*j/13.;
            const auto radial=e*std::cos(a)+n*std::sin(a);
            const auto tangent=n*std::cos(a)-e*std::sin(a);
            const auto p=origin+radial*(.57+.022*std::sin(5.*j))+u*.054;
            solid(p,radial*.122,tangent*.136,u*(.092+.024*std::cos(4.*j))+radial*.03,6,19.f,19.f);
        }
        for(int j=0;j<3;++j){
            const double a=.31+2.094*j;
            const auto axis=e*std::cos(a)+n*std::sin(a);
            const auto side=n*std::cos(a)-e*std::sin(a);
            solid(origin+side*.104+u*(.076+.071*j),side*.071,u*.071,axis*.37+u*.036,8,21.f,20.f);
        }
    }
}
}
