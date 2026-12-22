#pragma once
#include "WorldCoordinates.h"
#include "EarthAtlas.h"
#include "KenogamiSurvey.h"
#include "MontrealExit.h"
#include "Mg2Error.h"
#include <array>
#include <optional>
#include <set>
#include <algorithm>
#include <vector>

namespace OASIS {
// Cartesian surface requests in the planet's translated (axis-aligned) frame.
// Every box intersects the same analytic recipe on shared edges, including
// at the original spawn, equator and south pole.
struct PlanetSurface {
    Planet body;
    double gridHalfOffset{}; // historical lattice phase; not a spatial boundary
    static constexpr double Stock=7000.,Step=50.,Page=2000.;
    static constexpr int Cells=int(Page/Step);
    double fineReach=Stock;
    WorldPoint Origin()const{
        return body.center+WorldPoint{-gridHalfOffset,Planet::Radius-Page*.5,-gridHalfOffset};
    }
    WorldPoint Lower(GpuTileKey k)const{
        return Origin()+WorldPoint{double(k.x)*Page,double(k.y)*Page,double(k.z)*Page};
    }
    static constexpr double SandAmplitude=90.,IceAmplitude=5.;
    static double OuterRadius(){
        // Atlas interpolation stays within the extrema of its inputs.
        // Bound both harmonics and the cross wave of the radial displacement.
        return Planet::Radius+(EarthFreeRoam()?ActiveEarthAtlas->MaximumHeight()+
            std::max(SandAmplitude,IceAmplitude)*(1.+.18+.35):0.);
    }
    WorldPoint Warp(WorldPoint p)const{
        if(!EarthFreeRoam())return p;
        const auto relative=p-body.center;
        const auto sample=ActiveEarthAtlas->At(relative);
        double height=ActiveEarthAtlas->TerrainHeight(relative,sample.height)-(sample.NativeWater()?sample.Depth():0.);
        if(KenogamiHasWorks()&&sample.Regional()){
            const auto& site=KenogamiSurvey::Works();
            const auto delta=relative-site.center;
            if(Distance2(delta)<215.*215.){
                const double s=EarthGeo::Dot(delta,site.along),n=EarthGeo::Dot(delta,site.across);
                // Both GRHQ basins have flat water levels. Carry those levels
                // through the last bank triangles; taper on dry land only.
                const double mouth=std::hypot(std::max(0.,site.half-std::abs(s)),n);
                const double shore=std::min(sample.riverAxis?0.:double(sample.bank),0.);
                const double fade=std::min({(std::abs(s)-site.half+16.)/12.,
                    (75.-std::abs(n))/16.,(207.-std::abs(s))/20.,
                    std::max(1.+shore/11.,(15.-mouth)/7.)});
                const double t=std::clamp(fade,0.,1.);
                height=std::lerp(height,site.Level(std::copysign(site.half,s))-(sample.Lake()?sample.Depth():0.),t*t*(3.-2.*t));
            }
        }
        if(sample.Desert()){
            // Kilometre-scale asymmetric wind ridges, in the planet frame.
            // The same displacements feed MG2 error estimates, the native
            // mesh, the walking surface and the suspension contact triangles.
            const auto n=body.Up(p)*Planet::Radius;
            const double drift=1.24*std::sin(n.x*.00063-n.y*.00038+n.z*.00055)
                              +.61*std::sin(n.x*.00029+n.y*.00084-n.z*.00051);
            const double a=n.x*.00235+n.y*.00133+n.z*.00182+drift;
            const double b=n.x*.00112-n.y*.00218+n.z*.00076+.4*drift;
            const double envelope=.83+.17*std::sin(n.x*.00047+n.y*.00032-n.z*.00068);
            height+=SandAmplitude*sample.duneWeight*(envelope*(std::sin(a)+.18*std::sin(2.*a+.7))
                                                   +.35*std::sin(b));
        }else if(sample.Ice()){
            const auto n=body.Up(p)*Planet::Radius;
            const double warp=1.6*std::sin(n.x*.0021-n.y*.0013+n.z*.0017)
                              +.7*std::sin(n.x*.0011+n.y*.0027-n.z*.0019);
            const double phase=n.x*.0107+n.y*.0083+n.z*.0131+warp;
            const double cross=n.x*.0051-n.y*.0097+n.z*.0043;
            const double envelope=.75+.25*std::sin(n.x*.0023+n.y*.0011-n.z*.0031);
            height+=IceAmplitude*(envelope*(std::sin(phase)+.18*std::sin(2.*phase+.7))
                               +.35*std::sin(cross));
        }
        if(UrbanReception()&&relative.y>0.){
            // Grade the pilot block before triangulation. Blend back into
            // measured relief over two stock cells, keeping radial curvature.
            constexpr double half=ReceptionGrid::Spacing*.5;
            const double x=p.x-ReceptionGrid::Anchor(body.center.x)-half;
            const double z=p.z-ReceptionGrid::Anchor(body.center.z)-half;
            const double d=std::max(std::abs(x),std::abs(z))-half-60.;
            if(d<100.){
                const double t=std::clamp(d*.01,0.,1.);
                const auto level=ActiveEarthAtlas->At(WorldPoint{0.,Planet::Radius,0.}).height;
                height=std::lerp(double(level),height,t*t*(3.-2.*t));
            }
        }
        const auto road=Canada::At(relative);
        if(MontrealExit::District(relative)){
            // Keep the through grade. The approach eases back onto the
            // municipal datum before the pool and the west intersection.
            const double t=std::clamp((road.Distance()-8.)/126.,0.,1.);
            const double d=std::max(std::abs(relative.x),std::abs(relative.z));
            const double fade=std::clamp((d-800.)/400.,0.,1.);
            height=std::lerp(std::lerp(road.height,height,t*t*(3.-2.*t)),
                             Canada::LandGrade(road,height,sample.Water()),fade);
        }else height=Canada::LandGrade(road,height,sample.Water());
        return p+body.Up(p)*height;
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
            if(Intersects(lo,Page)&&Distance2(Nearest(surface,lo,Page)-surface)<=r*r)
                result.push_back(key);
        }
        return result;
    }
    std::set<GpuTileKey> MeasuredPages()const{
        std::set<GpuTileKey> keys;
        if(!EarthFreeRoam())return keys;
        const auto offset=body.center-Origin();
        const auto y=SectorIndex(offset.y+Planet::Radius,Page);
        ActiveEarthAtlas->MeasuredLandRuns([&](double west,double east,double south,double north){
            for(auto x=SectorIndex(offset.x+west,Page);x<=SectorIndex(offset.x+east,Page);++x)
                for(auto z=SectorIndex(offset.z+south,Page);z<=SectorIndex(offset.z+north,Page);++z)
                    keys.insert({x,z,0,y});
        });
        return keys;
    }
    using CoastField=float(*)(WorldPoint);
    std::optional<WorldPoint> RadialContact(WorldPoint p,CoastField coast=nullptr,float* shore=nullptr,WorldPoint* normal=nullptr)const{
        const auto u=body.Up(p),q=body.center+u*Planet::Radius;
        const auto key=GpuTileKey::At(q-Origin(),Step);
        const auto dot=[](WorldPoint a,WorldPoint b){return a.x*b.x+a.y*b.y+a.z*b.z;};
        const auto cross=[](WorldPoint a,WorldPoint b){
            return WorldPoint{a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};
        };
        std::optional<WorldPoint> result;
        auto hit=[&](WorldPoint a,WorldPoint b,WorldPoint c){
            a=Warp(a);b=Warp(b);c=Warp(c);
            const auto e=b-a,f=c-a,h=cross(u,f);
            const auto det=dot(e,h);
            if(std::abs(det)<1e-14)return;
            const auto v=q-a,w=cross(v,e);
            const double s=dot(v,h)/det,t=dot(u,w)/det;
            if(s< -1e-9||t< -1e-9||s+t>1.+1e-9)return;
            result=q+u*(dot(f,w)/det);
            if(normal){auto n=cross(e,f);if(dot(n,u)<0.)n=n*(-1.);*normal=n*(1./n.Length());}
            // Narrow regional channels cut across this support triangle.
            if(coast&&shore&&EarthFreeRoam()){
                const auto c=EarthGeo::Geographic(u);
                if(Kenogami::Inside(c.lat,c.lon)||ActiveEarthAtlas->At(c).inferredLake){*shore=coast(q-body.center);return;}
            }
            // Interpolate the exact three UV1 samples used by the fine mesh.
            if(coast&&shore)*shore=float((1.-s-t)*coast(a-body.center)+
                s*coast(b-body.center)+t*coast(c-body.center));
        };
        // The chord lies inward of q, sometimes across a cell boundary.
        for(int x:{0,-1,1})for(int y:{0,-1,1})for(int z:{0,-1,1}){
            const auto lo=Origin()+WorldPoint{double(key.x+x)*Step,double(key.y+y)*Step,double(key.z+z)*Step};
            if(!Intersects(lo,Step))continue;
            Polygon(lo,hit,Step,&q);
            if(result)return result;
        }
        return {};
    }
    // Small physical chart: enumerate the same native triangles once,
    // rather than re-running the planetary intersection for every wheel sample.
    template<class Emit> void LocalTriangles(WorldPoint point,double reach,Emit emit)const{
        const auto q=body.Surface(point);
        const auto key=GpuTileKey::At(q-Origin(),Step);
        const int n=int(std::ceil(reach/Step))+1;
        auto warped=[&](WorldPoint a,WorldPoint b,WorldPoint c){emit(Warp(a),Warp(b),Warp(c));};
        for(int x=-n;x<=n;++x)for(int y=-n;y<=n;++y)for(int z=-n;z<=n;++z){
            const auto lo=Origin()+WorldPoint{double(key.x+x)*Step,double(key.y+y)*Step,double(key.z+z)*Step};
            if(Intersects(lo,Step))Polygon(lo,warped);
        }
    }
    // Vertical query used by the existing campus and vehicle contact API.
    // Select the branch closest to the query instead of folding antipodes.
    std::optional<double> ContactHeight(WorldPoint p)const{
        if(EarthFreeRoam()){
            // Solve the existing vertical-query contract at fixed XZ, using
            // the radial contact of the same relief-bearing rendered triangles.
            auto q=p;
            for(unsigned i=0;i<4;++i){const auto h=RadialContact(q);if(!h)return {};q.y=h->y;}
            return q.y;
        }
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
                Polygon(lo,emit);
            }
        }
    }
    double HorizonChord(WorldPoint viewer)const{
        const auto d=(viewer-body.center).Length();
        return d>Planet::Radius?Planet::Radius*std::sqrt(2.*(d-Planet::Radius)/d):0.;
    }
    // One hierarchy in planet coordinates, including the editable 50 m
    // leaves. 'resident' names subtrees already provided by the scene
    // catalogue or by the material editor. Never sample them a second time.
    template<class Emit> void Select(WorldPoint viewer,double reach,double projection,
                                    const std::set<GpuTileKey>& resident,Emit emit)const{
        if(!(reach>0.)||!(projection>0.))return;
        using Node=std::array<int64_t,4>; // lower corner and side, in native steps
        const auto origin=Origin(),ground=body.Surface(viewer);
        const auto lower=[&](Node n){
            return origin+WorldPoint{double(n[0])*Step,double(n[1])*Step,double(n[2])*Step};
        };
        // The hierarchy is addressed on the reference sphere. At elevation
        // its distance to the eye can exceed the actual clearance by kilometres.
        // Keep the physical support cell and its immediate seams at contact
        // resolution while a metre of error is visible at the local surface.
        bool contactDetail=false;
        if(EarthFreeRoam()){
            const auto geo=ActiveEarthAtlas->At(ground-body.center);
            const double support=geo.NativeWater()?geo.height-geo.Depth():geo.height;
            contactDetail=Mg2Refine(1.,std::abs(body.Altitude(viewer)-support),projection,1.);
        }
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
            const double footprint2=Distance2(Nearest(ground,lo,side)-ground);
            if(footprint2>reach*reach||!Intersects(lo,side))return;
            if(n[3]==Cells&&owners.contains(n))return;
            const auto depth=(Nearest(viewer,lo,side)-viewer).Length();
            // Sphere sagitta at the cell diagonal. Also measure actual atlas
            // relief against linear interpolation along the three axes.
            const double sag=3.*side*side/(8.*Planet::Radius);
            bool refine=(n[3]>Cells&&split.contains(n))||
                (n[3]>1&&contactDetail&&footprint2<=Step*Step);
            if(n[3]>1&&!refine){
                refine=Mg2Refine(sag,depth,projection,1.);
                if(!refine&&EarthFreeRoam()){
                    const auto mid=lo+WorldPoint{side,side,side}*.5;
                    const auto height=[&](WorldPoint p){
                        return body.Altitude(Warp(body.Surface(p)));
                    };
                    const double h=height(mid);
                    for(auto v:{WorldPoint{side*.5,0,0},WorldPoint{0,side*.5,0},WorldPoint{0,0,side*.5}}){
                        const double residual=std::abs(h-.5*(height(mid-v)+height(mid+v)));
                        if(Mg2Refine(sag+residual,depth,projection,1.)){refine=true;break;}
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
        // Consult the selected neighbour on each face. A shared edge is
        // evaluated at the exact same analytic roots on both sides.
        for(auto n:selected){
            const auto lo=lower(n);
            bool seam=false;
            if(n[3]>1)for(int axis=0;axis<3&&!seam;++axis)for(int sign:{-1,1}){
                auto adj=n;adj[axis]+=sign*n[3];
                if(split.contains(adj)||nativePage(adj)){seam=true;break;}
            }
            // Interior cells at every scale use the same analytic edges and
            // triangulation as contacts. Only a split face needs stitching.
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
    bool SplitMountEdge(WorldPoint mid)const{
        if(!EarthFreeRoam())return false;
        static const auto mount=EarthGeo::Direction(45.505,-73.587)*Planet::Radius;
        return Distance2(mid-body.center-mount)<2100.*2100.;
    }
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
            // Match a refined native edge when the stock crosses the park.
            if(Distance2(b-a)<=3.*Step*Step&&SplitMountEdge((a+b)*.5)){
                const auto mid=body.Surface((a+b)*.5);
                emit(center,a,mid);emit(center,mid,b);
            }else emit(center,a,b);
        }
    }

    template<class Emit> void Polygon(WorldPoint lo,Emit& emit,double side=Step,const WorldPoint* radial=nullptr)const{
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
        // Sample the existing ~20 m DTM at half spacing on Mount Royal.
        // Every user of Polygon (mesh, tyre support and ray) gets the same
        // splits. A shared edge decides solely from its own midpoint.
        const bool local=side==Step&&EarthFreeRoam()&&lo.y>body.center.y&&
            std::abs(lo.x-body.center.x-4900.)<2300.&&std::abs(lo.z-body.center.z+550.)<2300.;
        // Shoreline detail in native, contact and ray triangles alike.
        // Shared edges make the same decision in both neighbouring cells.
        const bool lakes=side==Step&&EarthFreeRoam()&&KenogamiHasWorks()&&
            Distance2(center-body.center-KenogamiSurvey::Works().center)<320.*320.;
        const bool falls=side==Step&&EarthFreeRoam()&&Distance2(center-body.center-MacMac::Lip())<345.*345.;
        const bool sweni=side==Step&&EarthFreeRoam()&&SweniFrame().contains(center-body.center)&&
            SweniFrame().local(center-body.center).norm()<180.;
        for(unsigned j=2;j<n;++j){
            if(lakes||sweni||falls){
                const auto refine=[&](auto&& self,WorldPoint a,WorldPoint b,WorldPoint c,int depth)->void{
                    // Midpoints and terrain warping only move radially. A ray
                    // outside the parent's cone cannot intersect a child.
                    // Keep boundary rays in both branches, in native order.
                    if(radial){
                        const auto d=*radial-body.center;
                        const auto u=b-a,w=c-a,r=*radial-a;
                        const double det=dot(d,cross(u,w));
                        const double s=dot(d,cross(r,w)),t=dot(d,cross(u,r));
                        const double eps=std::abs(det)*1.e-8+4.; // m^3, includes planetary-coordinate rounding
                        if(det>0.?(s< -eps||t< -eps||s+t>det+eps):
                                  (s>eps||t>eps||s+t<det-eps))return;
                    }
                    if(depth==(sweni?5:falls?4:3)){emit(a,b,c);return;}
                    const WorldPoint v[]{a,b,c};
                    WorldPoint m[3];
                    unsigned mask=0;
                    for(int k=0;k<3;++k){
                        const auto mid=(v[k]+v[(k+1)%3])*.5;
                        bool split=false;
                        if(falls){
                            const double reach=250.-depth*25.;
                            split=Distance2(mid-body.center-MacMac::Lip())<reach*reach;
                        }else if(sweni){
                            const auto q=SweniFrame().local(mid-body.center);
                            const double guard=11.+38./double(1u<<depth);
                            split=std::abs(q.x)<52.+guard&&std::abs(q.z)<22.+guard;
                        }else{
                            const auto& site=KenogamiSurvey::Works();
                            const auto delta=mid-body.center-site.center;
                            const double s=EarthGeo::Dot(delta,site.along),n0=EarthGeo::Dot(delta,site.across);
                            split=std::abs(s-35.)<175.-depth*12.&&std::abs(n0)<100.-depth*16.;
                        }
                        if(split){
                            mask|=1u<<k;m[k]=body.Surface(mid);
                        }
                    }
                    if(!mask){emit(a,b,c);return;}
                    const auto sub=[&](WorldPoint x,WorldPoint y,WorldPoint z){self(self,x,y,z,depth+1);};
                    if(mask==7u){
                        sub(a,m[0],m[2]);sub(m[0],b,m[1]);sub(m[2],m[1],c);sub(m[0],m[1],m[2]);
                    }else for(int k=0;k<3;++k){
                        const int l=(k+1)%3,h=(k+2)%3;
                        if(mask==(1u<<k)){
                            sub(v[k],m[k],v[h]);sub(m[k],v[l],v[h]);
                        }else if(mask==(7u^(1u<<k))){
                            sub(v[k],v[l],m[l]);sub(v[k],m[l],m[h]);sub(m[h],m[l],v[h]);
                        }
                    }
                };
                refine(refine,points[0],points[j-1],points[j],0);
                continue;
            }
            if(!local){emit(points[0],points[j-1],points[j]);continue;}
            const WorldPoint v[]{points[0],points[j-1],points[j]};
            WorldPoint m[3];
            unsigned count=0,split=0,whole=0;
            for(unsigned i=0;i<3;++i){
                const auto mid=(v[i]+v[(i+1)%3])*.5;
                if(SplitMountEdge(mid)){
                    ++count;split=i;m[i]=body.Surface(mid);
                }else whole=i;
            }
            if(!count)emit(v[0],v[1],v[2]);
            else if(count==1){
                emit(v[split],m[split],v[(split+2)%3]);
                emit(m[split],v[(split+1)%3],v[(split+2)%3]);
            }else if(count==2){
                const auto a=whole,b=(a+1)%3,c=(a+2)%3;
                emit(v[a],v[b],m[b]);emit(v[a],m[b],m[c]);emit(m[c],m[b],v[c]);
            }else{
                for(unsigned i=0;i<3;++i)emit(v[i],m[i],m[(i+2)%3]);
                emit(m[0],m[1],m[2]);
            }
        }
    }
};

// Integrate the nominal eye along the local radial axis. Tracked head
// movement is added by the caller and never enters the contact state.
struct SurfaceWalk {
    double fallSpeed{};
    bool grounded{};
    using DepthField=float(*)(float);
    static double Immersion(double depth,double eyeHeight){
        // Feet follow the bed until buoyancy supports a head above water.
        return std::min(depth,std::max(0.,eyeHeight-.20));
    }
    WorldPoint Move(const PlanetSurface& surface,WorldPoint proposed,double dt,double eyeHeight,
                    PlanetSurface::CoastField coast=nullptr,DepthField depth=nullptr,
                    std::optional<WorldPoint> localFloor={}){
        const auto& body=surface.body;
        const auto u=body.Up(proposed);
        fallSpeed=std::min(12.,fallSpeed+9.81*std::clamp(dt,0.,.08));
        const double fall=fallSpeed*std::clamp(dt,0.,.08);
        float shore{};
        const auto point=localFloor?localFloor:surface.RadialContact(proposed,coast,&shore);
        if(point){
            if(depth&&!localFloor)eyeHeight-=Immersion(depth(shore),eyeHeight);
            const double gap=(proposed-body.center).Length()-(*point-body.center).Length()-eyeHeight;
            if((gap>=-.23||(EarthFreeRoam()&&grounded))&&gap<=std::max(fall,grounded?.19:.012)){
                grounded=true;fallSpeed=0;
                return *point+u*eyeHeight;
            }
        }
        grounded=false;
        return proposed-u*fall;
    }
};
}
