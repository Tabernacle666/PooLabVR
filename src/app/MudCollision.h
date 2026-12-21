#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <numeric>
#include <vector>

namespace OASIS::Matter {
struct MudVec {
    double x{},y{},z{};
    MudVec operator+(MudVec b)const{return {x+b.x,y+b.y,z+b.z};}
    MudVec operator-(MudVec b)const{return {x-b.x,y-b.y,z-b.z};}
    MudVec operator*(double s)const{return {x*s,y*s,z*s};}
    double operator[](unsigned i)const{return i==0?x:i==1?y:z;}
};
inline double MudDot(MudVec a,MudVec b){return a.x*b.x+a.y*b.y+a.z*b.z;}
inline MudVec MudCross(MudVec a,MudVec b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
inline double MudLength(MudVec a){return std::sqrt(MudDot(a,a));}
inline MudVec MudUnit(MudVec a){const double l=MudLength(a);return l>0.?a*(1./l):MudVec{};}
struct MudTriangle {MudVec a,b,c;};
struct MudHit {double fraction{1.};MudVec normal{};double penetration{};};
// Earliest entering contact of a sphere moving on a line with a triangle.
// The Minkowski sum comprises two offset faces, edge cylinders and vertices.
inline bool SweepMudTriangle(MudVec p,MudVec q,double r,const MudTriangle& t,MudHit& hit){
    const MudVec v=q-p,ab=t.b-t.a,ac=t.c-t.a;
    const auto n=MudUnit(MudCross(ab,ac));
    if(MudDot(n,n)==0.)return false;
    bool found=false;
    const auto accept=[&](double time,MudVec normal,double penetration=0.){
        if(time<0.||time>hit.fraction||time>1.||MudDot(v,normal)>=-1.e-12)return;
        hit={time,normal,penetration};found=true;
    };
    for(double side:{-1.,1.}){
        const MudVec normal=n*side;const double vn=MudDot(v,normal);
        if(vn>=-1.e-12)continue;
        const double dist=MudDot(p-t.a,normal);
        // Starting with a slight intersection must not allow tunnelling.
        // Do not use the opposite side of a face for an exiting sphere.
        if(dist<0.)continue;
        const double time=std::max(0.,(r-dist)/vn);
        if(time>hit.fraction)continue;
        const MudVec c=p+v*time-normal*r,ap=c-t.a;
        const double d00=MudDot(ab,ab),d01=MudDot(ab,ac),d11=MudDot(ac,ac);
        const double d20=MudDot(ap,ab),d21=MudDot(ap,ac),den=d00*d11-d01*d01;
        if(den<=0.)continue;
        const double u=(d11*d20-d01*d21)/den,w=(d00*d21-d01*d20)/den;
        if(u>=-1.e-10&&w>=-1.e-10&&u+w<=1.+1.e-10)accept(time,normal,time==0.?std::max(0.,r-dist):0.);
    }
    // Earliest intersection with a cylinder (edge) or sphere (vertex).
    const auto radialTime=[&](MudVec m,MudVec d){
        const double a=MudDot(d,d),b=MudDot(m,d),c=MudDot(m,m)-r*r;
        if(a<=0.||b>=0.)return std::numeric_limits<double>::infinity();
        if(c<=0.)return 0.;
        const double disc=b*b-a*c;
        return disc>=0.?c/(-b+std::sqrt(disc)):std::numeric_limits<double>::infinity();
    };
    const std::array<MudVec,3> verts{t.a,t.b,t.c};
    for(unsigned i=0;i<3;++i){
        const auto a=verts[i],e=verts[(i+1)%3]-a,m=p-a;
        const double ee=MudDot(e,e);
        if(ee>0.){
            const double md=MudDot(m,e)/ee,vd=MudDot(v,e)/ee;
            const auto mr=m-e*md,vr=v-e*vd;
            const double time=radialTime(mr,vr);
            if(time<=hit.fraction&&md+vd*time>=0.&&md+vd*time<=1.)
                accept(time,MudUnit(mr+vr*time),time==0.?std::max(0.,r-MudLength(mr)):0.);
        }
        const double time=radialTime(m,v);
        if(time<=hit.fraction)accept(time,MudUnit(m+v*time),time==0.?std::max(0.,r-MudLength(m)):0.);
    }
    return found;
}
struct MudBounds {
    MudVec lo{INFINITY,INFINITY,INFINITY},hi{-INFINITY,-INFINITY,-INFINITY};
    void Add(MudVec p){lo={std::min(lo.x,p.x),std::min(lo.y,p.y),std::min(lo.z,p.z)};hi={std::max(hi.x,p.x),std::max(hi.y,p.y),std::max(hi.z,p.z)};}
    void AddBounds(const MudBounds& b){Add(b.lo);Add(b.hi);}
    bool Intersects(MudVec p,MudVec q,double r,double latest)const{
        double first=0.;const auto v=q-p;
        for(unsigned i=0;i<3;++i){
            const double a=lo[i]-r,b=hi[i]+r;
            if(std::abs(v[i])<1.e-15){if(p[i]<a||p[i]>b)return false;continue;}
            double x=(a-p[i])/v[i],y=(b-p[i])/v[i];if(x>y)std::swap(x,y);
            first=std::max(first,x);latest=std::min(latest,y);
            if(first>latest)return false;
        }
        return true;
    }
};
// Immutable mesh-local BVH. Built from the authored vehicle triangles once;
// no rebuilding of a high-poly asset for every physics or display step.
class MudMesh {
    struct Node{MudBounds bounds;std::uint32_t first{},count{},left{},right{};};
    std::vector<MudTriangle> triangles_;
    std::vector<Node> nodes_;
    static MudBounds Bounds(const MudTriangle& t){MudBounds b;b.Add(t.a);b.Add(t.b);b.Add(t.c);return b;}
    static MudVec Centroid(const MudTriangle& t){return (t.a+t.b+t.c)*(1./3.);}
    std::uint32_t Build(std::uint32_t first,std::uint32_t count){
        const auto id=std::uint32_t(nodes_.size());nodes_.emplace_back();
        MudBounds b,c;for(auto i=first;i<first+count;++i){b.AddBounds(Bounds(triangles_[i]));c.Add(Centroid(triangles_[i]));}
        nodes_[id].bounds=b;
        // Leaf size is only a BVH layout choice, never a geometry limit.
        if(count<=8){nodes_[id].first=first;nodes_[id].count=count;return id;}
        const auto e=c.hi-c.lo;unsigned axis=e.y>e.x?1:0;if(e.z>e[axis])axis=2;
        const auto mid=first+count/2;
        std::nth_element(triangles_.begin()+first,triangles_.begin()+mid,triangles_.begin()+first+count,
            [&](const auto& a,const auto& z){return Centroid(a)[axis]<Centroid(z)[axis];});
        const auto left=Build(first,mid-first),right=Build(mid,first+count-mid);
        nodes_[id].left=left;nodes_[id].right=right;return id;
    }
    bool Trace(std::uint32_t id,MudVec p,MudVec q,double r,MudHit& hit)const{
        const auto& n=nodes_[id];if(!n.bounds.Intersects(p,q,r,hit.fraction))return false;
        bool found=false;
        if(n.count){for(auto i=n.first;i<n.first+n.count;++i)found=SweepMudTriangle(p,q,r,triangles_[i],hit)||found;}
        else{found=Trace(n.left,p,q,r,hit);found=Trace(n.right,p,q,r,hit)||found;}
        return found;
    }
public:
    void Build(std::vector<MudTriangle> triangles){triangles_=std::move(triangles);nodes_.clear();if(!triangles_.empty())Build(0,std::uint32_t(triangles_.size()));}
    bool Empty()const{return nodes_.empty();}
    std::size_t TriangleCount()const{return triangles_.size();}
    bool Sweep(MudVec p,MudVec q,double r,MudHit& hit)const{return !Empty()&&Trace(0,p,q,r,hit);}
};
// World-relative impact result. Collider velocity is measured at the actual
// point struck, so the impulse is relative to the moving vehicle surface.
struct MudImpact {double fraction{1.};MudVec normal{},surfaceVelocity{};double penetration{};};
using MudImpactQuery=bool(*)(const void*,MudVec,MudVec,double,double,double,double,MudImpact&);
} // namespace OASIS::Matter
