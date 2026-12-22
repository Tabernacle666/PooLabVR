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
    static std::optional<Line> Border(const EarthAtlas::Grid& g,Bounds b,bool firstX,bool scanX,bool scanY,bool resolveRiver){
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
                    const auto l=g.biomes[a],r=g.biomes[a-(x?1:g.w)];
                    if(((l^r)&127)||(resolveRiver&&((l|r)&128)))
                        return Line{x,x?g.west+k/dx:g.north-k/dy};
                }
            }
        }
        // Intersect single-cell river masks in the same material cut.
        // Never paint the full coarse cell just because it contains an axis.
        if(resolveRiver&&x0==x1&&y0==y1){
            const auto cell=size_t(y0)*g.w+x0;
            if(g.biomes[cell]&128){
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
        if(!atlas.surveys_.Empty()){
            const double tol=cellError*depth/(projection*metres);
            for(bool vertical:{w>=h,w<h}){
                if(!(vertical?x:y))continue;
                const double t=atlas.surveys_.Border(vertical,b.west,b.south,b.east,b.north,
                    vertical?tol/std::max(.000001,std::cos(lat*EarthGeo::Rad)):tol);
                const double v=vertical?t+shift:t;
                if(vertical?(b.west+shift<v&&v<b.east+shift):(b.south<v&&v<b.north))return Line{vertical,v};
            }
        }
        const auto* grid=&atlas.world_;
        for(const auto& g:atlas.detail_){
            if(&g!=&atlas.detail_.front())break; // only Montreal overrides world classification
            if(b.west>=g.east||b.east<=g.west||b.south>=g.north||b.north<=g.south)continue;
            for(double t:{g.west,g.east})if(b.west<t&&t<b.east)return Line{true,t+shift};
            for(double t:{g.south,g.north})if(b.south<t&&t<b.north)return Line{false,t};
            grid=&g;break;
        }
        if(grid==&atlas.world_&&b.south<EarthAtlas::PolarIceLatitude&&b.north>EarthAtlas::PolarIceLatitude)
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
    // Refine in the existing face plane only where a bank, wetland or
    // corridor can cross it. Signed distance interpolates the last fraction.
    template<class Emit> void Regional(WorldPoint a,WorldPoint b,WorldPoint c,const Emit& emit,bool native=false)const{
        const auto mid=(a+b+c)*(1./3.);
        const double radius=std::max({(a-mid).Length(),(b-mid).Length(),(c-mid).Length()});
        const double pixel=native?0.:std::max(0.,(eye-mid).Length()-radius)/projection;
        if(radius<=std::max(1.5,pixel)){emit(a,b,c);return;}
        const auto q=EarthGeo::Geographic(mid-center);
        if(!Kenogami::Inside(q.lat,q.lon)){emit(a,b,c);return;}
        const auto col=atlas.Hydrography().Query(q.lat,q.lon);
        // Measure a 10 m change of land use only on dry faces. Keep the
        // original subdivisions at surveyed banks and rights of way.
        const bool clear=col.Margin()>1.03*radius;
        const auto coverBoundary=[&](){
            if(radius<=10.||pixel>=10./16.||col.Wet()>0.||col.wetland>0.||
               col.clearing>0.||col.launch<23.||col.bank> -4.)return false;
            const auto land=atlas.Hydrography().Land(q.lat,q.lon);
            if(!land||(land>>5)*10.>1.03*radius)return false;
            const auto differs=[&](WorldPoint p){
                const auto v=EarthGeo::Geographic(p-center);
                const auto id=atlas.Hydrography().Land(v.lat,v.lon)&31;
                return id&&id!=(land&31);
            };
            return differs(a)||differs(b)||differs(c);
        };
        if(clear&&!coverBoundary()){emit(a,b,c);return;}
        // Preserve both edges of the narrowest dry channel at native
        // resolution. Elsewhere the bank remains continuous inside a face.
        if(native&&radius<=3.&&std::abs(col.trail)>radius&&std::abs(col.stream)>radius&&
            col.launch>radius+23.){emit(a,b,c);return;}
        if(!native){
            // A straight shoreline is already exact in the signed vertex
            // field. Measure the residual, not the size of the entire face.
            const auto bank=[&](WorldPoint p){
                const auto v=EarthGeo::Geographic(p-center);
                if(!Kenogami::Inside(v.lat,v.lon))return atlas.At(v).Water()?40.:-40.;
                return atlas.Hydrography().Query(v.lat,v.lon).Wet();
            };
            const double u=bank(a),v=bank(b),w=bank(c),h=col.Wet();
            const bool mixed=std::min({u,v,w,h})<=0.&&std::max({u,v,w,h})>0.;
            const bool shore=mixed&&Mg2Refine(std::abs(h-(u+v+w)/3.),pixel,1.,1.);
            // Dry strips have categorical material, no distance channel.
            const bool strip=h<=0.&&radius>pixel*3.&&(
                (std::abs(col.trail)<=radius&&col.trail> -40.&&pixel<4.2)||
                (std::abs(col.wetland)<=radius&&std::abs(col.wetland)<40.)||
                (std::abs(col.clearing)<=radius&&std::abs(col.clearing)<40.)||
                (std::abs(col.bank+4.)<=radius&&col.bank> -40.&&pixel<4.));
            if(!clear&&!shore&&!strip&&!coverBoundary()){emit(a,b,c);return;}
        }
        const auto ab=(a+b)*.5,bc=(b+c)*.5,ca=(a+c)*.5;
        Regional(a,ab,ca,emit,native);Regional(ab,b,bc,emit,native);
        Regional(ca,bc,c,emit,native);Regional(ab,bc,ca,emit,native);
    }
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
        if(Kenogami::Inside(origin.lat,origin.lon)){
            Regional(a,b,c,emit);return;
        }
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
