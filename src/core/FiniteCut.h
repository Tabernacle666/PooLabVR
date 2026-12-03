#pragma once
// Finite closed-solid subtraction in body-local metres. No renderer or asset
// dependency. Based on the independently tested DECOUPE-02 BSP prototype.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <memory>
#include <numeric>
#include <stdexcept>
#include <utility>
#include <vector>
namespace oasis::cut {
inline constexpr double eps=1e-7;
struct Vec {double x{},y{},z{};};
inline Vec operator+(Vec a,Vec b){return {a.x+b.x,a.y+b.y,a.z+b.z};}
inline Vec operator-(Vec a,Vec b){return {a.x-b.x,a.y-b.y,a.z-b.z};}
inline Vec operator*(Vec a,double s){return {a.x*s,a.y*s,a.z*s};}
inline double dot(Vec a,Vec b){return a.x*b.x+a.y*b.y+a.z*b.z;}
inline Vec cross(Vec a,Vec b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
inline double norm(Vec v){return std::sqrt(dot(v,v));}
inline Vec unit(Vec v){const auto n=norm(v);return n>eps?v*(1/n):Vec{};}
struct Vertex {Vec p,n;double u{},v{},u1{},v1{};};
inline Vertex mix(Vertex a,Vertex b,double t){return {a.p+(b.p-a.p)*t,unit(a.n+(b.n-a.n)*t),a.u+(b.u-a.u)*t,a.v+(b.v-a.v)*t,a.u1+(b.u1-a.u1)*t,a.v1+(b.v1-a.v1)*t};}
struct Plane {Vec n;double w{};};
struct Polygon {
    std::vector<Vertex> vertices;uint32_t material{},flags{};Plane plane;
    Polygon(std::vector<Vertex> v,uint32_t m,uint32_t f=0):vertices(std::move(v)),material(m),flags(f){
        if(vertices.size()<3)throw std::invalid_argument("polygon too small");
        for(size_t i=1;i+1<vertices.size();++i){auto n=cross(vertices[i].p-vertices[0].p,vertices[i+1].p-vertices[0].p);if(norm(n)>eps*eps){plane.n=n*(1/norm(n));plane.w=dot(plane.n,vertices[0].p);return;}}
        throw std::invalid_argument("degenerate polygon");
    }
    void flip(){std::reverse(vertices.begin(),vertices.end());for(auto& v:vertices)v.n=v.n*(-1);plane.n=plane.n*(-1);plane.w=-plane.w;}
};
using Mesh=std::vector<Polygon>;
struct Bounds {
    Vec lo{1e100,1e100,1e100},hi{-1e100,-1e100,-1e100};
    void add(Vec p){lo={std::min(lo.x,p.x),std::min(lo.y,p.y),std::min(lo.z,p.z)};hi={std::max(hi.x,p.x),std::max(hi.y,p.y),std::max(hi.z,p.z)};}
    Vec center()const{return (lo+hi)*.5;}
    Vec size()const{return hi-lo;}
    bool overlaps(const Bounds& b,double e=eps)const{return lo.x<=b.hi.x+e&&hi.x+e>=b.lo.x&&lo.y<=b.hi.y+e&&hi.y+e>=b.lo.y&&lo.z<=b.hi.z+e&&hi.z+e>=b.lo.z;}
};
inline Bounds bounds(const Mesh& m){Bounds b;for(const auto& p:m)for(const auto& v:p.vertices)b.add(v.p);return b;}
inline void emit(Mesh& out,std::vector<Vertex> v,const Polygon& p){
    std::vector<Vertex> clean;for(auto a:v)if(clean.empty()||norm(a.p-clean.back().p)>eps)clean.push_back(a);
    if(clean.size()>1&&norm(clean.front().p-clean.back().p)<=eps)clean.pop_back();
    if(clean.size()<3)return;
    Vec area{};for(size_t i=1;i+1<clean.size();++i)area=area+cross(clean[i].p-clean[0].p,clean[i+1].p-clean[0].p);
    if(norm(area)<=eps*eps)return;
    out.emplace_back(std::move(clean),p.material,p.flags);
}
inline void split(Plane plane,const Polygon& p,Mesh& cf,Mesh& cb,Mesh& front,Mesh& back){
    enum {Coplanar=0,Front=1,Back=2,Spanning=3};int type=0;std::vector<int> types;types.reserve(p.vertices.size());
    for(auto v:p.vertices){double t=dot(plane.n,v.p)-plane.w;int k=t>eps?Front:t< -eps?Back:Coplanar;type|=k;types.push_back(k);}
    if(type==Coplanar){(dot(plane.n,p.plane.n)>0?cf:cb).push_back(p);return;}
    if(type==Front){front.push_back(p);return;}if(type==Back){back.push_back(p);return;}
    std::vector<Vertex> f,b;
    for(size_t i=0;i<p.vertices.size();++i){size_t j=(i+1)%p.vertices.size();auto a=p.vertices[i],z=p.vertices[j];int ti=types[i],tj=types[j];
        if(ti!=Back)f.push_back(a);if(ti!=Front)b.push_back(a);
        if((ti|tj)==Spanning){double t=(plane.w-dot(plane.n,a.p))/dot(plane.n,z.p-a.p);auto v=mix(a,z,std::clamp(t,0.,1.));f.push_back(v);b.push_back(v);}
    }
    emit(front,std::move(f),p);emit(back,std::move(b),p);
}
class Node {
    bool has{};Plane plane{};Mesh polygons;std::unique_ptr<Node> front,back;
public:
    Node()=default;explicit Node(const Mesh& p){build(p);}
    void invert(){for(auto& p:polygons)p.flip();if(has){plane.n=plane.n*(-1);plane.w=-plane.w;}if(front)front->invert();if(back)back->invert();std::swap(front,back);}
    Mesh clip(const Mesh& p)const{
        if(!has)return p;Mesh f,b;for(const auto& x:p)split(plane,x,f,b,f,b);
        if(front)f=front->clip(f);if(back)b=back->clip(b);else b.clear();
        if(f.size()+b.size()>200000u)throw std::runtime_error("cut complexity");
        f.insert(f.end(),b.begin(),b.end());return f;
    }
    void clipTo(const Node& other){polygons=other.clip(polygons);if(front)front->clipTo(other);if(back)back->clipTo(other);}
    Mesh all()const{Mesh result=polygons;for(auto* n:{front.get(),back.get()})if(n){auto a=n->all();if(result.size()+a.size()>200000u)throw std::runtime_error("cut complexity");result.insert(result.end(),a.begin(),a.end());}return result;}
    void build(const Mesh& p,unsigned depth=0){
        if(p.empty())return;if(depth>1024u||p.size()>200000u)throw std::runtime_error("cut complexity");
        if(!has){plane=p.front().plane;has=true;}Mesh f,b;
        for(const auto& x:p)split(plane,x,polygons,polygons,f,b);
        if(!f.empty()){if(!front)front=std::make_unique<Node>();front->build(f,depth+1);}
        if(!b.empty()){if(!back)back=std::make_unique<Node>();back->build(b,depth+1);}
    }
};
inline Mesh subtract(const Mesh& solid,const Mesh& tool,uint32_t matrixMaterial){
    if(solid.empty()||tool.empty())return solid;
    Mesh cutter=tool;for(auto& p:cutter){p.material=matrixMaterial;p.flags=0;}
    Node a(solid),b(cutter);a.invert();a.clipTo(b);b.clipTo(a);b.invert();b.clipTo(a);b.invert();a.build(b.all());a.invert();return a.all();
}
inline double volume(const Mesh& p){double v=0;for(const auto& f:p)for(size_t i=1;i+1<f.vertices.size();++i)v+=dot(f.vertices[0].p,cross(f.vertices[i].p,f.vertices[i+1].p))/6.;return v;}
// A BSP can subdivide the same edge differently on either side. Connect
// positive-length collinear overlaps, including T junctions, not point contact.
inline bool edgeOverlap(Vec a,Vec b,Vec c,Vec d){auto e=b-a;double l=norm(e);if(l<=eps)return false;auto u=e*(1/l);if(norm(cross(c-a,u))>eps*8||norm(cross(d-a,u))>eps*8)return false;double p=dot(c-a,u),q=dot(d-a,u);if(p>q)std::swap(p,q);return std::min(l,q)-std::max(0.,p)>eps;}
inline bool joined(const Polygon& a,const Polygon& b){for(size_t i=0;i<a.vertices.size();++i)for(size_t j=0;j<b.vertices.size();++j)if(edgeOverlap(a.vertices[i].p,a.vertices[(i+1)%a.vertices.size()].p,b.vertices[j].p,b.vertices[(j+1)%b.vertices.size()].p))return true;return false;}
inline std::vector<Mesh> components(const Mesh& p){
    if(p.empty())return {};
    std::vector<Bounds> boxes(p.size());Bounds total;
    for(size_t i=0;i<p.size();++i)for(const auto& v:p[i].vertices){boxes[i].add(v.p);total.add(v.p);}
    const auto span=total.size();const unsigned axis=span.y>=span.x&&span.y>=span.z?1u:span.z>=span.x?2u:0u;
    const auto coord=[&](Vec v){return axis==0?v.x:axis==1?v.y:v.z;};
    std::vector<size_t> order(p.size()),parent(p.size()),group(p.size(),size_t(-1));
    std::iota(order.begin(),order.end(),0);std::iota(parent.begin(),parent.end(),0);
    std::sort(order.begin(),order.end(),[&](size_t a,size_t b){return coord(boxes[a].lo)<coord(boxes[b].lo);});
    const auto root=[&](size_t i){while(parent[i]!=i){parent[i]=parent[parent[i]];i=parent[i];}return i;};
    for(size_t k=0;k<order.size();++k){const auto a=order[k];for(size_t j=k+1;j<order.size();++j){
        const auto b=order[j];if(coord(boxes[b].lo)>coord(boxes[a].hi)+eps*8)break;
        if(root(a)!=root(b)&&boxes[a].overlaps(boxes[b],eps*8)&&joined(p[a],p[b]))parent[root(b)]=root(a);
    }}
    std::vector<Mesh> out;
    for(size_t i=0;i<p.size();++i){const auto r=root(i);if(group[r]==size_t(-1)){group[r]=out.size();out.emplace_back();}out[group[r]].push_back(p[i]);}
    return out;
}
inline Mesh box(Vec center,Vec half,Vec x={1,0,0},Vec y={0,1,0},Vec z={0,0,1},uint32_t material=1){
    Vec p[8];for(unsigned i=0;i<8;++i)p[i]=center+x*(i&1?half.x:-half.x)+y*(i&2?half.y:-half.y)+z*(i&4?half.z:-half.z);
    const unsigned faces[6][4]={{0,4,6,2},{1,3,7,5},{0,1,5,4},{2,6,7,3},{0,2,3,1},{4,5,7,6}};
    Mesh m;for(auto& face:faces){
        Vec n=unit(cross(p[face[1]]-p[face[0]],p[face[2]]-p[face[0]]));
        const Vec u=unit(p[face[1]]-p[face[0]]),v=cross(n,u);
        std::vector<Vertex> verts;for(auto i:face)verts.push_back({p[i],n,dot(p[i],u),dot(p[i],v)});
        m.emplace_back(std::move(verts),material);
    }return m;
}
}
