#pragma once
// Connectivity metadata over the exact GPU soup. No clipping, meshing, or
// geometry repair. A new contact component must split an original source
// part; pre-existing loose hardware stays attached to its nearest assembly.
#include "LampFragmentPartition.h"
#include <map>
namespace oasis::lamp {
inline Point sub(Point a,Point b){return {a.x-b.x,a.y-b.y,a.z-b.z};}
inline Point add(Point a,Point b){return {a.x+b.x,a.y+b.y,a.z+b.z};}
inline Point cross(Point a,Point b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
inline double sq(Point a){return dot(a,a);}
struct ContactBox {
    Point lo{1e100,1e100,1e100},hi{-1e100,-1e100,-1e100};
    void extend(Point p){lo={std::min(lo.x,p.x),std::min(lo.y,p.y),std::min(lo.z,p.z)};hi={std::max(hi.x,p.x),std::max(hi.y,p.y),std::max(hi.z,p.z)};}
    void merge(const ContactBox& b){extend(b.lo);extend(b.hi);}
    Point center()const{return scale(add(lo,hi),.5);}
    double gap2(const ContactBox& b)const{
        auto g=[](double a,double z,double c,double d){return std::max({0.,a-d,c-z});};
        return sq({g(lo.x,hi.x,b.lo.x,b.hi.x),g(lo.y,hi.y,b.lo.y,b.hi.y),g(lo.z,hi.z,b.lo.z,b.hi.z)});
    }
};
inline double pointEdge2(Point p,Point a,Point b){const auto d=sub(b,a);const double l=sq(d);return sq(sub(p,add(a,scale(d,l>1e-28?std::clamp(dot(sub(p,a),d)/l,0.,1.):0.))));}
inline double pointFace2(Point p,const Face& f){
    const auto a=f.p[0],b=f.p[1],c=f.p[2];const auto u=sub(b,a),v=sub(c,a),n=cross(u,v),w=sub(p,a);
    const double nn=sq(n),h=dot(w,n);
    if(nn>1e-28){const auto q=sub(w,scale(n,h/nn));const double s=dot(cross(q,v),n)/nn,t=dot(cross(u,q),n)/nn;
        if(s>=0.&&t>=0.&&s+t<=1.)return h*h/nn;}
    return std::min({pointEdge2(p,a,b),pointEdge2(p,b,c),pointEdge2(p,c,a)});
}
inline double edgeEdge2(Point a,Point b,Point c,Point d){
    const auto u=sub(b,a),v=sub(d,c),r=sub(a,c);const double uu=sq(u),vv=sq(v),uv=dot(u,v),ur=dot(u,r),vr=dot(v,r);
    double s=0.,t=0.;
    if(uu<=1e-28)return pointEdge2(a,c,d);
    if(vv<=1e-28)return pointEdge2(c,a,b);
    const double det=uu*vv-uv*uv;
    if(det>uu*vv*1e-14)s=std::clamp((uv*vr-ur*vv)/det,0.,1.);
    t=(uv*s+vr)/vv;
    if(t<0.){t=0.;s=std::clamp(-ur/uu,0.,1.);}
    else if(t>1.){t=1.;s=std::clamp((uv-ur)/uu,0.,1.);}
    return sq(sub(add(r,scale(u,s)),scale(v,t)));
}
inline bool edgeCrossFace(Point a,Point b,const Face& f){
    const auto u=sub(f.p[1],f.p[0]),v=sub(f.p[2],f.p[0]),n=cross(u,v),d=sub(b,a);const double nn=sq(n),dd=sq(d),den=dot(d,n);
    if(nn<=1e-28||dd<=1e-28||den*den<=nn*dd*1e-20)return false;
    const double t=dot(sub(f.p[0],a),n)/den;if(t<0.||t>1.)return false;
    const auto p=add(a,scale(d,t)),q=sub(p,f.p[0]);
    const double s=dot(cross(q,v),n)/nn,w=dot(cross(u,q),n)/nn;
    return s>=-1e-10&&w>=-1e-10&&s+w<=1.+1e-10;
}
inline bool facesTouch(const Face& a,const Face& b,double eps2){
    for(unsigned i=0;i<3;++i){
        if(pointFace2(a.p[i],b)<=eps2||pointFace2(b.p[i],a)<=eps2)return true;
        if(edgeCrossFace(a.p[i],a.p[(i+1)%3],b)||edgeCrossFace(b.p[i],b.p[(i+1)%3],a))return true;
        for(unsigned j=0;j<3;++j)if(edgeEdge2(a.p[i],a.p[(i+1)%3],b.p[j],b.p[(j+1)%3])<=eps2)return true;
    }return false;
}
struct ContactComponents {std::vector<uint32_t> root;std::vector<ContactBox> boxes;};
inline ContactComponents contactComponents(const std::vector<Face>& faces,double eps){
    ContactComponents out;const auto size=uint32_t(faces.size());out.root.resize(size);out.boxes.resize(size);
    std::iota(out.root.begin(),out.root.end(),0u);if(!size)return out;
    std::vector<uint32_t> order(size);std::iota(order.begin(),order.end(),0u);
    for(uint32_t i=0;i<size;++i)for(auto p:faces[i].p)out.boxes[i].extend(p);
    struct Node {ContactBox box;uint32_t begin{},end{},left{UINT32_MAX},right{UINT32_MAX};};
    std::vector<Node> nodes;nodes.reserve(size_t(size)*2);
    auto build=[&](auto&& self,uint32_t first,uint32_t end)->uint32_t{
        const uint32_t id=uint32_t(nodes.size());nodes.emplace_back();nodes[id].begin=first;nodes[id].end=end;
        for(auto i=first;i<end;++i)nodes[id].box.merge(out.boxes[order[i]]);
        if(end-first<=8)return id;
        const auto extent=sub(nodes[id].box.hi,nodes[id].box.lo);const unsigned axis=extent.x>=extent.y&&extent.x>=extent.z?0u:extent.y>=extent.z?1u:2u;
        const auto coord=[&](uint32_t i){auto p=out.boxes[i].center();return axis==0?p.x:axis==1?p.y:p.z;};
        const uint32_t mid=first+(end-first)/2;
        std::nth_element(order.begin()+first,order.begin()+mid,order.begin()+end,[&](uint32_t a,uint32_t b){const auto x=coord(a),y=coord(b);return x==y?a<b:x<y;});
        const auto l=self(self,first,mid),r=self(self,mid,end);nodes[id].left=l;nodes[id].right=r;return id;
    };build(build,0,size);
    const auto root=[&](uint32_t i){while(out.root[i]!=i){out.root[i]=out.root[out.root[i]];i=out.root[i];}return i;};
    const double eps2=eps*eps;
    auto visit=[&](auto&& self,uint32_t node,uint32_t i)->void{
        const auto& n=nodes[node];if(out.boxes[i].gap2(n.box)>eps2)return;
        if(n.left!=UINT32_MAX){self(self,n.left,i);self(self,n.right,i);return;}
        for(auto k=n.begin;k<n.end;++k){const auto j=order[k];if(j<=i||root(i)==root(j)||out.boxes[i].gap2(out.boxes[j])>eps2)continue;
            if(facesTouch(faces[i],faces[j],eps2)){auto a=root(i),b=root(j);out.root[std::max(a,b)]=std::min(a,b);}}
    };
    for(uint32_t i=0;i<size;++i)visit(visit,0,i);
    for(uint32_t i=0;i<size;++i)out.root[i]=root(i);
    return out;
}
inline std::map<uint32_t,std::set<uint32_t>> sourceContacts(const std::vector<Face>& f,const ContactComponents& c){
    std::map<uint32_t,std::set<uint32_t>> result;
    for(uint32_t i=0;i<f.size();++i)if(!f[i].cap&&f[i].sourceId!=UINT32_MAX)result[f[i].sourceId].insert(c.root[i]);
    return result;
}
inline std::vector<Group> partitionConnected(const std::vector<Face>& current,const std::vector<Face>& original){
    auto planar=partition(current);if(planar.size()!=1||original.empty())return planar;
    double m=1.;for(const auto& f:original)for(auto p:f.p)m=std::max({m,std::abs(p.x),std::abs(p.y),std::abs(p.z)});
    const double eps=std::max(.00015,8.*std::numeric_limits<float>::epsilon()*m);
    const auto before=sourceContacts(original,contactComponents(original,eps));
    const auto contacts=contactComponents(current,eps);const auto after=sourceContacts(current,contacts);
    std::set<uint32_t> seeds;
    for(const auto& [id,roots]:after){const auto it=before.find(id);if(it!=before.end()&&roots.size()>it->second.size())seeds.insert(roots.begin(),roots.end());}
    if(seeds.size()<2)return planar;
    std::map<uint32_t,ContactBox> boxes;for(uint32_t i=0;i<current.size();++i)boxes[contacts.root[i]].merge(contacts.boxes[i]);
    // Only newly split components are seeds. Original loose pieces stay with
    // the closest seed; existing authored clearances do not become cuts.
    std::map<uint32_t,uint32_t> assignments;
    for(const auto& [r,box]:boxes){
        if(seeds.count(r)){assignments[r]=r;continue;}
        double bestGap=1e100,bestCenter=1e100;uint32_t nearest=*seeds.begin();
        for(auto s:seeds){const auto& target=boxes.at(s);const double gap=box.gap2(target),center=sq(sub(box.center(),target.center()));
            if(gap<bestGap||(gap==bestGap&&center<bestCenter)){nearest=s;bestGap=gap;bestCenter=center;}}
        assignments[r]=nearest;
    }
    std::map<uint32_t,Group> groups;for(uint32_t i=0;i<current.size();++i)groups[assignments.at(contacts.root[i])].push_back(i);
    std::vector<Group> result;for(auto& [r,g]:groups)result.push_back(std::move(g));return result;
}
}
