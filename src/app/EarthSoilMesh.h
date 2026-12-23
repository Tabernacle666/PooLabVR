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
        if(!BridgeTrial::Geographic(p.region.layer)){
            // One cut per contiguous surface. The detail grid already ends
            // exactly on these boundaries, so it needs no ownership clipping.
            const auto [w,h]=BridgeTrial::Bounds(p.region.layer);
            planes[0]=p.up*(w/r)+p.east;planes[1]=p.up*(w/r)-p.east;
            planes[2]=p.up*(h/r)+p.north;planes[3]=p.up*(h/r)-p.north;
            for(int i=4;i<8;++i)planes[i]=p.up;
            return;
        }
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
    bool Intersects(WorldPoint a,WorldPoint b,WorldPoint c)const{
        for(unsigned i=0;i<planes.size();++i)
            if(std::max({Distance(i,a),Distance(i,b),Distance(i,c)})<=0.)return false;
        return Dot(leaf->up,(a+b+c)*(1./3.)-leaf->center)>=0.;
    }
    // Subdivide only the surviving native edges, after all holes are cut.
    // Both faces use the actual 10 cm samples of the same technical column.
    static void Boundary(std::vector<WorldPoint>& poly,const EarthSoilCut& cut){
        const auto& tile=*cut.leaf;
        if(!BridgeTrial::Geographic(tile.region.layer))return;
        const auto owns=[&](WorldPoint p){
            for(unsigned j=4;j<8;++j)if(cut.Distance(j,p)<-1.e-6)return false;
            return true;
        };
        for(unsigned i=0;i<4;++i){
            const auto on=[&](WorldPoint p){return std::abs(cut.Distance(i,p))<1.e-6;};
            if(std::none_of(poly.begin(),poly.end(),on))continue;
            const auto sample=[&](int j){
                const int x=i<2?int(i)*20:j,y=i<2?j:int(i-2)*20;
                return tile.Position({tile.key.x*2.+x*.1,tile.key.y*2.+y*.1},tile.height[y*21+x]);
            };
            const auto along=[&](WorldPoint p){
                auto q=tile.Local(p);
                return 10.*(i<2?q.y-tile.key.y*2.:q.x-tile.key.x*2.);
            };
            std::vector<WorldPoint> rim;
            auto prev=poly.back();
            for(auto p:poly){
                if(on(p)){
                    const double t=along(p);
                    if(on(prev)){
                        const double u=along(prev);
                        const int step=t>u?1:-1;
                        for(int j=step>0?0:20;j>=0&&j<=20;j+=step){
                            if((j-u)*step<=1.e-5||(t-j)*step<=1.e-5)continue;
                            const auto v=sample(j);
                            if(owns(v))rim.push_back(v);
                        }
                    }
                    if(t>=-1.e-5&&t<=20.00001&&owns(p)){
                        const int j=std::clamp(int(t),0,19);
                        p=Mix(sample(j),sample(j+1),std::clamp(t-j,0.,1.));
                    }
                }
                rim.push_back(p);prev=p;
            }
            poly.swap(rim);
        }
    }
    template<class Emit> static void NativeFace(WorldPoint a,WorldPoint b,WorldPoint c,
            const std::vector<const EarthSoilCut*>& nearby,Emit emit){
        if(nearby.empty()){emit(a,b,c);return;}
        std::vector<WorldPoint> rim{a,b,c};
        for(const auto* cut:nearby)Boundary(rim,*cut);
        if(rim.size()==3){emit(rim[0],rim[1],rim[2]);return;}
        const auto middle=(a+b+c)*(1./3.);
        auto prev=rim.back();
        for(auto p:rim){emit(middle,prev,p);prev=p;}
    }
    template<class Emit> void Outside(WorldPoint a,WorldPoint b,WorldPoint c,Emit emit)const{
        if(!Intersects(a,b,c)){emit(a,b,c);return;}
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
    using Neighbours=std::array<const Leaf*,9>;
    template<class Emit> void SmoothDetail(Neighbours tiles,Emit emit)const{
        // Only read immutable heights already admitted for this page.
        tiles[4]=leaf.get();
        const auto& h=leaf->height;
        constexpr double cell=EarthSoilAdmission::Cell;
        std::array<Sample,441> v;
        std::array<unsigned,441> outside{};
        for(int y=0;y<=20;++y)for(int x=0;x<=20;++x){
            const auto i=y*21+x;
            double dx=0.,dy=0.,height=h[i];
            if(x>0&&x<20&&y>0&&y<20){
                dx=(double(h[i+1])-h[i-1])/(2.*cell);
                dy=(double(h[i+21])-h[i-21])/(2.*cell);
            }else{
                // Snapshots can differ by a fraction of a millimetre. Average
                // the incident slopes in a common order on both sides of a
                // seam, including all resident tiles at a four-way corner.
                int nx=0,ny=0,owners=0;
                double sum=0.;
                for(int ty=(y==0?-1:0);ty<=(y==20?1:0);++ty)
                for(int tx=(x==0?-1:0);tx<=(x==20?1:0);++tx){
                    const auto* t=tiles[4+ty*3+tx];
                    if(!t)continue;
                    const int u=x-20*tx,w=y-20*ty,j=w*21+u;
                    const int l=u>0,r=u<20,b=w>0,a=w<20;
                    sum+=t->height[j];++owners;
                    dx+=double(t->height[j+r])-t->height[j-l];nx+=l+r;
                    dy+=double(t->height[j+21*a])-t->height[j-21*b];ny+=b+a;
                }
                dx/=nx*cell;dy/=ny*cell;
                if(Canada::touring&&BridgeTrial::Geographic(leaf->region.layer))height=sum/owners;
            }
            const auto p=leaf->Position({leaf->key.x*2.+x*cell,leaf->key.y*2.+y*cell},height);
            const auto n=(p-leaf->center)*(1./(Planet::Radius+height))-leaf->east*dx-leaf->north*dy;
            v[i]={p,n*(1./n.Length())};
            for(unsigned j=4;j<planes.size();++j)if(Distance(j,p)<0.)outside[i]|=1u<<j;
        }
        for(int y=0;y<20;++y)for(int x=0;x<20;++x){
            const auto i=y*21+x;const unsigned k=y*20+x;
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
            emit(a.point,b.point,c.point,leaf->cover[k]);
        });
    }
};
}
