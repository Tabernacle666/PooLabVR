#pragma once
#include "EarthAtlas.h"
#include "Mg2Error.h"
#include <optional>

namespace OASIS {
// Cut the original, already displaced face in its own plane. No additional
// surface or projected texture. Coordinates stay double until page upload.
// projection is the same focal length / pixel error as PlanetSurface::Select.
struct EarthMaterialCut {
    // Reservation measured by test_earth_cut_load. Never used as a cut limit.
    static constexpr unsigned PeakTriangles=1993413u;
    const EarthAtlas& atlas;
    WorldPoint center,eye;
    double projection;
private:
    struct Point {WorldPoint p; double x,y;};
    // A triangle intersected with an axis-aligned rectangle has <= 7 corners.
    struct Face {Point v[8]; int n;};
    struct Bounds {double west,east,south,north;};
    struct Line {bool x; double value;};
    // Reserve one third of the shared angular error for non-linear
    // coordinates and the remainder for merging source cells.
    static constexpr double chartError=1./3.,cellError=1.-chartError;
    static constexpr double metres=Planet::Radius*EarthGeo::Rad;
    bool ResolveRiver(double depth)const{
        return Mg2Refine(std::sqrt(2.)*metres/(60.*8.),depth,projection,cellError);
    }
    static Bounds Box(const Face& f){
        Bounds b{f.v[0].x,f.v[0].x,f.v[0].y,f.v[0].y};
        for(int i=1;i<f.n;++i){
            const auto& q=f.v[i];
            b.west=std::min(b.west,q.x);b.east=std::max(b.east,q.x);
            b.south=std::min(b.south,q.y);b.north=std::max(b.north,q.y);
        }
        return b;
    }
    // Search the source cells, including islands enclosed by three ocean
    // corners. Split at a real discontinuity nearest the middle of the span.
    template<class Grid> static std::optional<Line> Border(const Grid& g,Bounds b,bool firstX,bool scanX,bool scanY,bool resolveRiver){
        const double dx=g.w/(g.east-g.west),dy=g.h/(g.north-g.south);
        const auto column=[&](double x){return (x-g.west)*dx;};
        const auto row=[&](double y){return (g.north-y)*dy;};
        const int x0=std::clamp(int(std::floor(column(b.west)+1.e-8)),0,int(g.w)-1);
        const int x1=std::clamp(int(std::ceil(column(b.east)-1.e-8))-1,0,int(g.w)-1);
        const int y0=std::clamp(int(std::floor(row(b.north)+1.e-8)),0,int(g.h)-1);
        const int y1=std::clamp(int(std::ceil(row(b.south)-1.e-8))-1,0,int(g.h)-1);
        for(bool x:{firstX,!firstX}){
            if(!(x?scanX:scanY))continue;
            const int lo=x?x0:y0,hi=x?x1:y1;
            for(int i=0;i<hi-lo;++i){
                const int k=(lo+hi+2)/2+((i&1)?-(i+1)/2:i/2);
                for(int j=x?y0:x0;j<=(x?y1:x1);++j){
                    const size_t a=x?size_t(j)*g.w+k:size_t(k)*g.w+j;
                    const auto l=g.Label(a),r=g.Label(a-(x?1:g.w));
                    if(((l^r)&127)||(resolveRiver&&((l|r)&128)))
                        return Line{x,x?g.west+k/dx:g.north-k/dy};
                }
            }
        }
        // Intersect single-cell river masks in the same material cut.
        // Never paint the full coarse cell just because it contains an axis.
        if(resolveRiver&&x0==x1&&y0==y1){
            const auto cell=size_t(y0)*g.w+x0;
            if(g.Label(cell)&128){
                const auto mask=g.River(cell);
                const auto at=[&](int i,int j){return (mask>>(j*8+i))&1u;};
                for(bool x:{firstX,!firstX}){
                    if(!(x?scanX:scanY))continue;
                    for(int k:{4,2,6,1,3,5,7}){
                        const auto t=x?g.west+(x0+k/8.)/dx:g.north-(y0+k/8.)/dy;
                        if(x?!(b.west<t&&t<b.east):!(b.south<t&&t<b.north))continue;
                        const double start=x?row(b.north)-y0:column(b.west)-x0;
                        const double end=x?row(b.south)-y0:column(b.east)-x0;
                        const int lo=std::clamp(int(std::floor(8.*start+1.e-8)),0,7);
                        const int hi=std::clamp(int(std::ceil(8.*end-1.e-8)),1,8);
                        for(int j=lo;j<hi;++j)
                            if(x?at(k,j)!=at(k-1,j):at(j,k)!=at(j,k-1))return Line{x,t};
                    }
                }
            }
        }
        return {};
    }
    std::optional<Line> Split(Bounds b,double depth)const{
        const double lat=std::max({0.,b.south,-b.north});
        const double w=(b.east-b.west)*metres*std::cos(lat*EarthGeo::Rad);
        const double h=(b.north-b.south)*metres;
        const bool x=Mg2Refine(w,depth,projection,cellError),y=Mg2Refine(h,depth,projection,cellError);
        if(!x&&!y)return {};
        for(double seam:{-180.,180.})if(b.west<seam&&b.east>seam)return Line{true,seam};
        const double shift=b.west>=180.?360.:b.east<=-180.?-360.:0.;
        b.west-=shift;b.east-=shift;
        if(!atlas.Global().Empty()&&ResolveRiver(depth)){
            // Separate adjacent charts before testing their categorical edges.
            const auto& world=atlas.Global();
            if(world.Intersects(b.west,b.south,b.east,b.north)){
                const double meridian=std::floor(b.west)+1.,parallel=std::floor(b.south)+1.;
                if(meridian<b.east&&meridian+shift>b.west+shift&&meridian+shift<b.east+shift)
                    return Line{true,meridian+shift};
                if(parallel<b.north)return Line{false,parallel};
                if(auto g=world.Get(int(std::floor(b.south)),int(std::floor(b.west)))){
                    if(auto line=Border(*g,b,w>=h,x,y,false)){
                        if(line->x)line->value+=shift;
                        const double lo=line->x?b.west+shift:b.south,hi=line->x?b.east+shift:b.north;
                        if(lo<line->value&&line->value<hi)return line;
                    }
                }
            }
        }
        // Split measured label transitions in the same triangle as the original
        // material cut. Unobserved cells still require the parent test below.
        // The new labels are finer than the existing river subcells.
        if(!atlas.Legacy()&&ResolveRiver(depth))
        for(int band=EarthAtlas::Band(b.south);band<=EarthAtlas::Band(b.north);++band){
            for(auto id:atlas.bands_[band]){
                const auto& g=atlas.visits_[id];
                if(b.west>=g.east||b.east<=g.west||b.south>=g.north||b.north<=g.south)continue;
                if(auto label=Border(g,b,w>=h,x,y,false)){
                    const double a=label->x?b.west:b.south,z=label->x?b.east:b.north;
                    if(a<label->value&&label->value<z){
                        if(label->x)label->value+=shift;
                        return label;
                    }
                }
            }
        }
        const auto* grid=&atlas.Parent();
        if(b.south<EarthAtlas::PolarIceLatitude&&b.north>EarthAtlas::PolarIceLatitude)
            return Line{false,EarthAtlas::PolarIceLatitude};
        // An axis occupies a subcell, not a whole 1-minute pixel. Test
        // its diagonal with the same focal/error used for the face itself.
        const bool river=ResolveRiver(depth);
        auto line=Border(*grid,b,w>=h,x,y,river);
        if(line&&line->x)line->value+=shift;
        // A split must strictly reduce the interval even after unwrapping.
        if(line){
            const double a=line->x?b.west+shift:b.south,z=line->x?b.east+shift:b.north;
            if(!(a<line->value&&line->value<z))return {};
        }
        return line;
    }
    template<class Emit> void Partition(const Face& f,double depth,std::optional<Line> line,const Emit& emit)const{
        if(!line){
            for(int i=2;i<f.n;++i)emit(f.v[0].p,f.v[i-1].p,f.v[i].p);
            return;
        }
        Face low,high;low.n=high.n=0;
        const auto distance=[&](Point p){return (line->x?p.x:p.y)-line->value;};
        for(int i=0;i<f.n;++i){
            const auto a=f.v[i],b=f.v[(i+1)%f.n];
            const double da=distance(a),db=distance(b);
            if(da<=0.)low.v[low.n++]=a;
            if(da>=0.)high.v[high.n++]=a;
            if((da<0.&&db>0.)||(da>0.&&db<0.)){
                const double t=da/(da-db);
                const Point q{a.p+(b.p-a.p)*t,line->x?line->value:std::lerp(a.x,b.x,t),
                              line->x?std::lerp(a.y,b.y,t):line->value};
                low.v[low.n++]=high.v[high.n++]=q;
            }
        }
        Partition(low,depth,Split(Box(low),depth),emit);
        Partition(high,depth,Split(Box(high),depth),emit);
    }
public:
    EarthSample Material(WorldPoint point)const{
        // An unresolved centreline must not flood its entire parent triangle.
        return atlas.At(EarthGeo::Geographic(point-center),ResolveRiver((point-eye).Length()));
    }
    template<class Emit> void Visit(WorldPoint a,WorldPoint b,WorldPoint c,const Emit& emit)const{
        const auto mid=(a+b+c)*(1./3.);
        const double radius=std::max({(a-mid).Length(),(b-mid).Length(),(c-mid).Length()});
        const double depth=std::max(0.,(eye-mid).Length()-radius);
        if(!Mg2Refine(radius,depth,projection,1.)){emit(a,b,c);return;}
        const auto origin=EarthGeo::Geographic(mid-center);
        const auto point=[&](WorldPoint p){
            const auto q=EarthGeo::Geographic(p-center);
            return Point{p,origin.lon+std::remainder(q.lon-origin.lon,360.),q.lat};
        };
        const Face f{{point(a),point(b),point(c)},3};
        // A planar interpolation of latitude and longitude is inaccurate at
        // high latitudes. Measure the displacement of each edge midpoint
        // against the sphere and refine only when a boundary can move.
        const auto line=Split(Box(f),depth);
        if(line){
            double worst=0.;int edge=0;
            for(int i=0;i<3;++i){
                const auto& u=f.v[i];const auto& v=f.v[(i+1)%3];
                const auto m=(u.p+v.p)*.5-center;
                const auto linear=EarthGeo::Direction((u.y+v.y)*.5,(u.x+v.x)*.5);
                const double error=(linear*m.Length()-m).Length();
                if(error>worst){worst=error;edge=i;}
            }
            if(Mg2Refine(worst,depth,projection,chartError)){
                const auto u=f.v[edge].p,v=f.v[(edge+1)%3].p,w=f.v[(edge+2)%3].p;
                const auto m=(u+v)*.5;
                if((u-m).Length()==0.||(v-m).Length()==0.){emit(a,b,c);return;}
                Visit(u,m,w,emit);Visit(m,v,w,emit);
                return;
            }
        }
        Partition(f,depth,line,emit);
    }
};
}
