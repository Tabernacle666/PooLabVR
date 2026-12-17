#pragma once
#include "EarthSoilAdmission.h"
#include <array>
#include <vector>

namespace OASIS {
// The exact angular planes of one leaf and its ownership chart. Both the
// native background triangles and the detailed triangles use these cuts.
struct EarthSoilCut {
    using Leaf=EarthSoilAdmission::Leaf;
    std::shared_ptr<const Leaf> leaf;
    std::array<WorldPoint,8> planes;
    explicit EarthSoilCut(std::shared_ptr<const Leaf> l):leaf(std::move(l)){
        const auto& p=*leaf;const double r=Planet::Radius;
        const double x=p.key.x*2.-EarthSoilAdmission::Side*.5,z=p.key.y*2.-EarthSoilAdmission::Side*.5;
        planes[0]=p.east-p.up*(x/r);planes[1]=p.up*((x+2.)/r)-p.east;
        planes[2]=p.north-p.up*(z/r);planes[3]=p.up*((z+2.)/r)-p.north;
        const int axis=p.region.face/2;
        const auto unit=[](int a){return a==0?WorldPoint{1,0,0}:a==1?WorldPoint{0,1,0}:WorldPoint{0,0,1};};
        const auto face=unit(axis)*(p.region.face%2?-1.:1.);
        const double u=p.region.u*EarthSoilAdmission::ChartStep-r,v=p.region.v*EarthSoilAdmission::ChartStep-r;
        const auto eu=unit((axis+1)%3),ev=unit((axis+2)%3);
        planes[4]=eu-face*(u/r);planes[5]=face*((u+EarthSoilAdmission::ChartStep)/r)-eu;
        planes[6]=ev-face*(v/r);planes[7]=face*((v+EarthSoilAdmission::ChartStep)/r)-ev;
    }
    static double Dot(WorldPoint a,WorldPoint b){return EarthGeo::Dot(a,b);}
    double Distance(unsigned i,WorldPoint p)const{return Dot(planes[i],p-leaf->center);}
    static void Split(const std::vector<WorldPoint>& in,std::vector<WorldPoint>& inside,
                      std::vector<WorldPoint>& outside,const EarthSoilCut& cut,unsigned i){
        inside.clear();outside.clear();if(in.empty())return;
        auto a=in.back();double da=cut.Distance(i,a);
        for(auto b:in){
            const double db=cut.Distance(i,b);
            if((da>=0.)!=(db>=0.)){
                const auto q=a+(b-a)*(da/(da-db));inside.push_back(q);outside.push_back(q);
            }
            (db>=0.?inside:outside).push_back(b);a=b;da=db;
        }
    }
    template<class Emit> static void Fan(const std::vector<WorldPoint>& poly,Emit emit){
        for(size_t i=1;i+1<poly.size();++i){
            const auto a=poly[i]-poly[0],b=poly[i+1]-poly[0];
            const auto n=WorldPoint{a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};
            if(n.Length()>1.e-8)emit(poly[0],poly[i],poly[i+1]);
        }
    }
    template<class Emit> void Outside(WorldPoint a,WorldPoint b,WorldPoint c,Emit emit)const{
        if(Dot(leaf->up,(a+b+c)*(1./3.)-leaf->center)<0.){emit(a,b,c);return;}
        for(unsigned i=0;i<planes.size();++i)
            if(std::max({Distance(i,a),Distance(i,b),Distance(i,c)})<=0.){emit(a,b,c);return;}
        std::vector<WorldPoint> poly{a,b,c},inside,outside;
        for(unsigned i=0;i<planes.size()&&!poly.empty();++i){
            Split(poly,inside,outside,*this,i);Fan(outside,emit);poly.swap(inside);
        }
    }
    template<class Emit> void Inside(WorldPoint a,WorldPoint b,WorldPoint c,Emit emit)const{
        std::vector<WorldPoint> poly{a,b,c},inside,outside;
        // Leaf extents are already generated exactly, clip ownership only.
        for(unsigned i=4;i<planes.size()&&!poly.empty();++i){
            Split(poly,inside,outside,*this,i);poly.swap(inside);
        }
        Fan(poly,emit);
    }
    template<class Emit> void Detail(Emit emit)const{
        std::array<WorldPoint,441> v;
        for(int y=0;y<=20;++y)for(int x=0;x<=20;++x){
            const auto i=y*21+x;
            v[i]=leaf->Position({leaf->key.x*2.+x*.1,leaf->key.y*2.+y*.1},leaf->height[i]);
        }
        for(int y=0;y<20;++y)for(int x=0;x<20;++x){
            const auto i=y*21+x;const auto k=leaf->cover[y*20+x];
            const auto triangle=[&](WorldPoint a,WorldPoint b,WorldPoint c){emit(a,b,c,k);};
            Inside(v[i],v[i+21],v[i+22],triangle);
            Inside(v[i],v[i+22],v[i+1],triangle);
        }
    }
};
}
