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
    struct Sample {WorldPoint point,normal;};
    static WorldPoint Point(WorldPoint p){return p;}
    static WorldPoint Point(const Sample& s){return s.point;}
    static WorldPoint Mix(WorldPoint a,WorldPoint b,double t){return a+(b-a)*t;}
    static Sample Mix(const Sample& a,const Sample& b,double t){
        // Clip both attributes at the same fraction. Shading normalizes after interpolation.
        return {Mix(a.point,b.point,t),Mix(a.normal,b.normal,t)};
    }
    template<class V> static void Split(const std::vector<V>& in,std::vector<V>& inside,
                      std::vector<V>& outside,const EarthSoilCut& cut,unsigned i){
        inside.clear();outside.clear();if(in.empty())return;
        auto a=in.back();double da=cut.Distance(i,Point(a));
        for(auto b:in){
            const double db=cut.Distance(i,Point(b));
            if((da>=0.)!=(db>=0.)){
                const auto q=Mix(a,b,da/(da-db));inside.push_back(q);outside.push_back(q);
            }
            (db>=0.?inside:outside).push_back(b);a=b;da=db;
        }
    }
    template<class V,class Emit> static void Fan(const std::vector<V>& poly,Emit emit){
        for(size_t i=1;i+1<poly.size();++i){
            const auto a=Point(poly[i])-Point(poly[0]),b=Point(poly[i+1])-Point(poly[0]);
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
    template<class V,class Emit> void Inside(V a,V b,V c,Emit emit)const{
        std::vector<V> poly{a,b,c},inside,outside;
        // Leaf extents are already generated exactly, clip ownership only.
        for(unsigned i=4;i<planes.size()&&!poly.empty();++i){
            Split(poly,inside,outside,*this,i);poly.swap(inside);
        }
        Fan(poly,emit);
    }
    struct Neighbours {const Leaf *west{},*east{},*south{},*north{};};
    template<class Emit> void SmoothDetail(Neighbours sides,Emit emit)const{
        // Only read immutable heights already admitted for this page. Share the
        // centred slope across leaf borders, using one-sided slopes at open edges.
        const auto& h=leaf->height;
        constexpr double cell=EarthSoilAdmission::Cell;
        std::array<Sample,441> v;
        std::array<unsigned,441> outside{};
        for(int y=0;y<=20;++y)for(int x=0;x<=20;++x){
            const auto i=y*21+x;
            const double left=x?h[i-1]:sides.west?sides.west->height[i+19]:h[i];
            const double right=x<20?h[i+1]:sides.east?sides.east->height[i-19]:h[i];
            const double low=y?h[i-21]:sides.south?sides.south->height[i+19*21]:h[i];
            const double high=y<20?h[i+21]:sides.north?sides.north->height[i-19*21]:h[i];
            const double dx=(right-left)/((!x&&!sides.west)||(x==20&&!sides.east)?cell:2.*cell);
            const double dy=(high-low)/((!y&&!sides.south)||(y==20&&!sides.north)?cell:2.*cell);
            const auto p=leaf->Position({leaf->key.x*2.+x*cell,leaf->key.y*2.+y*cell},h[i]);
            const auto n=(p-leaf->center)*(1./Planet::Radius)-leaf->east*dx-leaf->north*dy;
            v[i]={p,n*(1./n.Length())};
            for(unsigned j=4;j<planes.size();++j)if(Distance(j,p)<0.)outside[i]|=1u<<j;
        }
        for(int y=0;y<20;++y)for(int x=0;x<20;++x){
            const auto i=y*21+x;const auto k=leaf->cover[y*20+x];
            const auto triangle=[&](int b,int c){
                if(!(outside[i]|outside[b]|outside[c]))emit(v[i],v[b],v[c],k);
                else if(!(outside[i]&outside[b]&outside[c]))
                    Inside(v[i],v[b],v[c],[&](const Sample& a,const Sample& u,const Sample& w){emit(a,u,w,k);});
            };
            triangle(i+21,i+22);
            triangle(i+22,i+1);
        }
    }
    template<class Emit> void Detail(Emit emit)const{
        SmoothDetail({},[&](const Sample& a,const Sample& b,const Sample& c,unsigned k){
            emit(a.point,b.point,c.point,k);
        });
    }
};
}
