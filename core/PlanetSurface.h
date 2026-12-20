#pragma once
#include "WorldCoordinates.h"
#include <array>
#include <functional>
#include <optional>
#include <set>
#include <algorithm>
#include <vector>
namespace OASIS {
struct PlanetSurface {
    Planet body;
    using Color=std::array<float,3>;
    std::function<Color(WorldPoint)> color;
    std::function<double(WorldPoint)> elevation;
    static constexpr double Step=50.,Page=2000.;
    static constexpr int Cells=int(Page/Step);
    WorldPoint Origin()const{return body.center+WorldPoint{0.,Planet::Radius-Page*.5,0.};}
    WorldPoint Warp(WorldPoint p)const{return elevation?p+body.Up(p)*elevation(p):p;}
    static WorldPoint Nearest(WorldPoint p,WorldPoint lo,double size){
        return {std::clamp(p.x,lo.x,lo.x+size),std::clamp(p.y,lo.y,lo.y+size),std::clamp(p.z,lo.z,lo.z+size)};
    }
    bool Intersects(WorldPoint lo,double size)const{
        const auto delta=lo-body.center;
        const auto farthestDistance=[&](double d){return std::max(std::abs(d),std::abs(d+size));};
        const double r2=Planet::Radius*Planet::Radius;
        return Distance2(Nearest(body.center,lo,size)-body.center)<=r2&&
            Distance2({farthestDistance(delta.x),farthestDistance(delta.y),farthestDistance(delta.z)})>=r2;
    }
    double HorizonChord(WorldPoint viewer)const{
        const auto d=(viewer-body.center).Length();
        return d>Planet::Radius?Planet::Radius*std::sqrt(2.*(d-Planet::Radius)/d):0.;
    }
    template<class Emit> void Select(WorldPoint viewer,double reach,double projection,
                                    const std::set<GpuTileKey>& resident,Emit emit)const{
        if(!(reach>0.)||!(projection>0.))return;
        using Node=std::array<int64_t,4>;
        const auto origin=Origin(),ground=body.Surface(viewer);
        const auto lower=[&](Node n){
            return origin+WorldPoint{double(n[0])*Step,double(n[1])*Step,double(n[2])*Step};
        };
        const auto base=GpuTileKey::At(body.center-origin,Page);
        int64_t half=Cells;
        while(double(half)*Step<Planet::Radius+Page)half*=2;
        const Node root{base.x*Cells-half,base.y*Cells-half,base.z*Cells-half,2*half};
        std::set<Node> split,owners;
        for(auto k:resident){
            const Node page{k.x*Cells,k.y*Cells,k.z*Cells,Cells};
            owners.insert(page);
            for(auto n=root;n[3]>Cells;){
                split.insert(n);
                n[3]/=2;
                for(int a=0;a<3;++a)if(page[a]>=n[a]+n[3])n[a]+=n[3];
            }
        }
        std::vector<Node> selected;
        const auto visit=[&](auto&& self,Node n)->void{
            const double side=double(n[3])*Step;
            const auto lo=lower(n);
            if(Distance2(Nearest(ground,lo,side)-ground)>reach*reach||!Intersects(lo,side))return;
            if(n[3]==Cells&&owners.contains(n))return;
            const auto depth=(Nearest(viewer,lo,side)-viewer).Length();
            const double sag=3.*side*side/(8.*Planet::Radius);
            bool refine=n[3]>Cells&&split.contains(n);
            if(n[3]>1&&!refine){
                refine=sag*projection>depth;
                if(!refine&&elevation){
                    const auto mid=lo+WorldPoint{side,side,side}*.5;
                    const auto height=[&](WorldPoint p){
                        return body.Altitude(Warp(body.Surface(p)));
                    };
                    const double h=height(mid);
                    for(auto v:{WorldPoint{side*.5,0,0},WorldPoint{0,side*.5,0},WorldPoint{0,0,side*.5}}){
                        const double residual=std::abs(h-.5*(height(mid-v)+height(mid+v)));
                        if((sag+residual)*projection>depth){refine=true;break;}
                    }
                }
            }
            if(!refine){selected.push_back(n);return;}
            split.insert(n);
            const auto step=n[3]==5?1:n[3]/2;
            for(int64_t z=0;z<n[3];z+=step)for(int64_t x=0;x<n[3];x+=step)
                for(int64_t y=0;y<n[3];y+=step)self(self,{n[0]+x,n[1]+y,n[2]+z,step});
        };
        visit(visit,root);
        const auto nativePage=[&](Node n){
            if(n[3]>Cells)return false;
            for(int i=0;i<3;++i)n[i]=SectorIndex(double(n[i]),double(Cells))*Cells;
            n[3]=Cells;
            return owners.contains(n);
        };
        for(auto n:selected){
            const auto lo=lower(n);
            bool seam=false;
            if(n[3]>1)for(int axis=0;axis<3&&!seam;++axis)for(int sign:{-1,1}){
                auto adj=n;adj[axis]+=sign*n[3];
                if(split.contains(adj)||nativePage(adj)){seam=true;break;}
            }
            if(!seam){Polygon(lo,emit,double(n[3])*Step);continue;}
            const auto face=[&](auto&& self,Node adjacent,int axis,int sign,auto& edge)->void{
                const int a=(axis+1)%3,b=(axis+2)%3;
                const auto span=adjacent[3];
                if(span>1&&split.contains(adjacent)){
                    const int64_t child=span==5?1:span/2;
                    for(int64_t i=0;i<span;i+=child)for(int64_t j=0;j<span;j+=child){
                        Node next=adjacent;next[3]=child;
                        if(sign<0)next[axis]+=span-child;
                        next[a]+=i;next[b]+=j;
                        if(Intersects(lower(next),double(child)*Step))self(self,next,axis,sign,edge);
                    }
                    return;
                }
                const int64_t stride=nativePage(adjacent)?1:span;
                if(sign<0)adjacent[axis]+=span;
                for(int64_t i=0;i<=span;i+=stride){
                    Node u=adjacent,v=adjacent;u[a]+=i;v[b]+=i;
                    edge(lower(u),b,double(span)*Step);
                    edge(lower(v),a,double(span)*Step);
                }
            };
            const auto contour=[&](auto& edge){
                for(int axis=0;axis<3;++axis)for(int sign:{-1,1}){
                    auto adj=n;adj[axis]+=sign*n[3];
                    face(face,adj,axis,sign,edge);
                }
            };
            Stitch(emit,contour);
        }
    }
private:
    template<class Emit,class Contour> void Stitch(Emit& emit,Contour contour)const{
        constexpr std::array<WorldPoint,3> axes{{{1,0,0},{0,1,0},{0,0,1}}};
        const auto dot=[](WorldPoint a,WorldPoint b){return a.x*b.x+a.y*b.y+a.z*b.z;};
        const auto cross=[](WorldPoint a,WorldPoint b){
            return WorldPoint{a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};
        };
        std::vector<WorldPoint> points;
        const auto edge=[&](WorldPoint start,int axis,double length){
            const auto u=axes[axis],p=start-body.center;
            const double a=dot(p,u),b2=Planet::Radius*Planet::Radius-Distance2(p-u*a);
            if(b2<0.)return;
            const double root=std::sqrt(b2);
            for(double t:{-root-a,root-a}){
                if(t<0.||t>length)continue;
                const auto point=start+u*t;
                if(std::none_of(points.begin(),points.end(),[&](WorldPoint v){return Distance2(v-point)<1e-16;}))
                    points.push_back(point);
            }
        };
        contour(edge);
        if(points.size()<3)return;
        WorldPoint center{};
        for(auto q:points)center=center+q;
        center=body.Surface(center*(1./double(points.size())));
        const auto n=body.Up(center);
        const auto u=cross(n,std::abs(n.x)<.9?axes[0]:axes[1]),v=cross(n,u);
        const auto angle=[&](WorldPoint q){return std::atan2(dot(q-center,v),dot(q-center,u));};
        std::sort(points.begin(),points.end(),[&](WorldPoint a,WorldPoint b){return angle(a)<angle(b);});
        for(size_t i=0;i<points.size();++i){
            const auto a=points[i],b=points[(i+1)%points.size()];
            if(dot(cross(a-center,b-center),n)<=0.)continue;
            emit(center,a,b);
        }
    }
    template<class Emit> void Polygon(WorldPoint lo,Emit& emit,double side=Step)const{
        constexpr std::array<WorldPoint,3> axes{{{1,0,0},{0,1,0},{0,0,1}}};
        const auto dot=[](WorldPoint a,WorldPoint b){return a.x*b.x+a.y*b.y+a.z*b.z;};
        const auto cross=[](WorldPoint a,WorldPoint b){
            return WorldPoint{a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};
        };
        std::array<WorldPoint,12> points{};
        unsigned n=0;
        for(int axis=0;axis<3;++axis)for(int i=0;i<4;++i){
            const auto begin=lo+axes[(axis+1)%3]*((i&1)*side)+axes[(axis+2)%3]*((i>>1)*side);
            const auto direction=axes[axis],p=begin-body.center;
            const auto q=p+direction*side;
            const double r2=Planet::Radius*Planet::Radius;
            if((Distance2(p)<r2)==(Distance2(q)<r2))continue;
            const double a=dot(p,direction);
            const double b=std::copysign(std::sqrt(std::max(0.,r2-Distance2(p-direction*a))),a+side*.5);
            const auto point=begin+direction*std::clamp(b-a,0.,side);
            if(std::none_of(points.begin(),points.begin()+n,[&](WorldPoint v){return Distance2(v-point)<1e-18;}))
                points[n++]=point;
        }
        if(n<3)return;
        WorldPoint center{};
        for(unsigned i=0;i<n;++i)center=center+points[i];
        center=center*(1./n);
        const auto normal=body.Up(center);
        const auto u=cross(normal,std::abs(normal.x)<.9?axes[0]:axes[1]),v=cross(normal,u);
        const auto angle=[&](WorldPoint a){return std::atan2(dot(a-center,v),dot(a-center,u));};
        std::sort(points.begin(),points.begin()+n,[&](WorldPoint a,WorldPoint b){return angle(a)<angle(b);});
        for(unsigned j=2;j<n;++j)emit(points[0],points[j-1],points[j]);
    }
};
}
