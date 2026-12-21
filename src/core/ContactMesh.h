#pragma once
#include "Manipulation.h"

namespace OASIS::Interaction {
struct Hit {
    double range{};
    V normal{};
    unsigned surface{};
    Resistance material{};
    int pane{-1},line{-1};
};
// Build once from rigid asset triangles. Keep a local coordinate system even
// when the renderer uses a different floating origin for each eye.
class ContactMesh {
    struct Face {V a,b,c;unsigned surface;Resistance material;int pane;};
    struct Node {V lo,hi;int start,end,left{-1},right{-1};};
    std::vector<Face> faces_;
    std::vector<Node> nodes_;
    static double axis(V v,int k){return k==0?v.x:k==1?v.y:v.z;}
    int Split(int start,int end){
        V lo{1.e10,1.e10,1.e10},hi=lo*(-1.);
        for(int i=start;i<end;++i)for(auto p:{faces_[i].a,faces_[i].b,faces_[i].c}){
            lo={std::min(lo.x,p.x),std::min(lo.y,p.y),std::min(lo.z,p.z)};
            hi={std::max(hi.x,p.x),std::max(hi.y,p.y),std::max(hi.z,p.z)};
        }
        const int index=int(nodes_.size());
        nodes_.push_back({lo,hi,start,end});
        if(end-start>12){
            const int mid=(start+end)/2;
            const auto d=hi-lo;const int k=d.x>d.y?(d.x>d.z?0:2):(d.y>d.z?1:2);
            std::nth_element(faces_.begin()+start,faces_.begin()+mid,faces_.begin()+end,[&](auto& a,auto& b){
                return axis(a.a+a.b+a.c,k)<axis(b.a+b.b+b.c,k);
            });
            nodes_[index].left=Split(start,mid);
            nodes_[index].right=Split(mid,end);
        }
        return index;
    }
    void Visit(int i,V o,V d,const bool* broken,Hit& hit)const{
        const auto& n=nodes_[i];
        double lo=0.,hi=hit.range;
        for(int k=0;k<3;++k){
            double a=axis(n.lo-o,k),b=axis(n.hi-o,k),v=axis(d,k);
            if(std::abs(v)<1.e-10){if(a>0||b<0)return;continue;}
            a/=v;b/=v;if(a>b)std::swap(a,b);
            lo=std::max(lo,a);hi=std::min(hi,b);if(lo>hi)return;
        }
        if(n.left>=0){Visit(n.left,o,d,broken,hit);Visit(n.right,o,d,broken,hit);return;}
        for(int j=n.start;j<n.end;++j){
            auto& f=faces_[j];if(f.pane>=0&&broken[f.pane])continue;
            const auto e=f.b-f.a,h=f.c-f.a,p=cross(d,h);
            const double det=dot(e,p);if(std::abs(det)<1.e-11)continue;
            const auto q=o-f.a,r=cross(q,e);
            const double u=dot(q,p)/det,v=dot(d,r)/det,t=dot(h,r)/det;
            if(u<0||v<0||u+v>1||t<0||t>hit.range)continue;
            hit={t,unit(cross(e,h))*(det<0?-1.:1.),f.surface,f.material,f.pane};
        }
    }
public:
    void Add(V a,V b,V c,unsigned surface,Resistance m,int pane=-1){faces_.push_back({a,b,c,surface,m,pane});}
    void Build(){nodes_.clear();if(!faces_.empty())Split(0,int(faces_.size()));}
    void Cast(V o,V d,const bool* broken,Hit& hit)const{if(!nodes_.empty())Visit(0,o,d,broken,hit);}
    static void Cable(Link l,int i,V o,V d,Hit& hit){
        if(!l.joined)return;
        const auto axis=unit(l.b-l.a),rel=l.a-o;
        const auto trans=d-axis*dot(d,axis);
        const double t=std::clamp(dot(rel,trans)/std::max(1.e-10,dot(trans,trans)),0.,hit.range);
        const auto p=o+d*t;
        const auto q=l.a+axis*std::clamp(dot(p-l.a,axis),0.,(l.b-l.a).Length());
        if((p-q).Length()<=.021)hit={t,unit(p-q),unsigned(i+1),{0,3.,0,0},-1,i};
    }
};
}
