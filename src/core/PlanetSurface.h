#pragma once
#include "WorldCoordinates.h"
#include <array>
#include <optional>
#include <algorithm>
#include <vector>

namespace OASIS {
// Cartesian surface requests in the planet's translated (axis-aligned) frame.
// The campus producer owns its graded footprint. Other boxes intersect the
// analytic recipe on shared edges, including at the equator and south pole.
struct PlanetSurface {
    Planet body;
    double campusHalf{};
    static constexpr double Stock=7000.,Step=50.,Page=2000.;
    static constexpr int Cells=int(Page/Step);
    WorldPoint Origin()const{
        return body.center+WorldPoint{-campusHalf,Planet::Radius-Page*.5,-campusHalf};
    }
    WorldPoint Lower(GpuTileKey k)const{
        return Origin()+WorldPoint{double(k.x)*Page,double(k.y)*Page,double(k.z)*Page};
    }
    static double Distance2(WorldPoint a){return a.x*a.x+a.y*a.y+a.z*a.z;}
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
    bool Campus(WorldPoint lo,double size)const{
        const auto d=lo-body.center;
        return d.y>0&&d.x>=-campusHalf&&d.z>=-campusHalf&&
            d.x+size<=campusHalf&&d.z+size<=campusHalf;
    }
    std::vector<GpuTileKey> Request(WorldPoint p,double arc)const{
        const auto surface=body.Surface(p);
        const double r=2.*Planet::Radius*std::sin(arc/(2.*Planet::Radius));
        const WorldPoint span{r,r,r};
        const auto low=GpuTileKey::At(surface-Origin()-span,Page);
        const auto high=GpuTileKey::At(surface-Origin()+span,Page);
        std::vector<GpuTileKey> result;
        for(auto i=low.x;i<=high.x;++i)for(auto j=low.y;j<=high.y;++j)for(auto k=low.z;k<=high.z;++k){
            GpuTileKey key{i,k,0,j};
            const auto lo=Lower(key);
            if(!Campus(lo,Page)&&Intersects(lo,Page)&&Distance2(Nearest(surface,lo,Page)-surface)<=r*r)
                result.push_back(key);
        }
        return result;
    }
    // Vertical query used by the existing campus and vehicle contact API.
    // Select the branch closest to the query instead of folding antipodes.
    std::optional<double> ContactHeight(WorldPoint p)const{
        const auto origin=Origin();
        const auto key=GpuTileKey::At(p-origin,Step);
        const double top=body.TangentHeight(p.x,p.z);
        if(!std::isfinite(top))return {};
        const double y=p.y>=body.center.y?top:2.*body.center.y-top;
        const auto row=SectorIndex(y-origin.y,Step);
        std::optional<double> result;
        auto hit=[&](WorldPoint a,WorldPoint b,WorldPoint c){
            const auto u=b-a,v=c-a,w=p-a;
            const double det=u.x*v.z-u.z*v.x;
            if(std::abs(det)<1e-14)return;
            const double s=(w.x*v.z-w.z*v.x)/det,t=(u.x*w.z-u.z*w.x)/det;
            if(s< -1e-9||t< -1e-9||s+t>1.+1e-9)return;
            result=a.y+s*u.y+t*v.y;
        };
        for(int offset:{0,-1,1}){
            const auto lo=origin+WorldPoint{double(key.x)*Step,double(row+offset)*Step,double(key.z)*Step};
            Polygon(lo,hit);
            if(result)return result;
        }
        return {};
    }
    template<class Emit> void Generate(GpuTileKey key,Emit emit)const{
        const auto base=Lower(key);
        // Reject slabs before walking the fine lattice. There is no global
        // shell allocation. Each crossed Cartesian edge has one analytic root.
        for(int z=0;z<Cells;++z)for(int x=0;x<Cells;++x){
            const auto column=base+WorldPoint{x*Step,0,z*Step};
            const auto d=column-body.center;
            const auto nearestDistance=[](double a){return std::max({0.,a,-a-Step});};
            const auto farthestDistance=[](double a){return std::max(std::abs(a),std::abs(a+Step));};
            const auto sq=[](double a){return a*a;};
            const double maximum=sq(Planet::Radius)-sq(nearestDistance(d.x))-sq(nearestDistance(d.z));
            if(maximum<0)continue;
            const double ymax=std::sqrt(maximum);
            const double ymin=std::sqrt(std::max(0.,sq(Planet::Radius)-sq(farthestDistance(d.x))-sq(farthestDistance(d.z))));
            for(int y=0;y<Cells;++y){
                const double start=d.y+y*Step;
                if((start>ymax||start+Step<ymin)&&(start> -ymin||start+Step< -ymax))continue;
                const auto lo=column+WorldPoint{0,y*Step,0};
                if(Campus(lo,Step))continue;
                Polygon(lo,emit);
            }
        }
    }
private:
    template<class Emit> void Polygon(WorldPoint lo,Emit& emit)const{
        constexpr std::array<WorldPoint,3> axes{{{1,0,0},{0,1,0},{0,0,1}}};
        const auto dot=[](WorldPoint a,WorldPoint b){return a.x*b.x+a.y*b.y+a.z*b.z;};
        const auto cross=[](WorldPoint a,WorldPoint b){
            return WorldPoint{a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};
        };
        std::array<WorldPoint,12> points{};
        unsigned n=0;
        for(int axis=0;axis<3;++axis)for(int i=0;i<4;++i){
            const auto begin=lo+axes[(axis+1)%3]*((i&1)*Step)+axes[(axis+2)%3]*((i>>1)*Step);
            const auto direction=axes[axis],p=begin-body.center;
            const auto q=p+direction*Step;
            const double r2=Planet::Radius*Planet::Radius;
            if((Distance2(p)<r2)==(Distance2(q)<r2))continue;
            const double a=dot(p,direction);
            const double b=std::copysign(std::sqrt(std::max(0.,r2-Distance2(p-direction*a))),a+Step*.5);
            const auto point=begin+direction*std::clamp(b-a,0.,Step);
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
        for(unsigned i=2;i<n;++i)emit(points[0],points[i-1],points[i]);
    }
};
}
