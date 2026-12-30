#pragma once
#include "LaraPhysics.h"
#include <cstdint>
#include <limits>

namespace OASIS::Social::Review::Cotton {
using Index=uint16_t;
using Face=std::array<Index,3>;
struct Binding {
    Vec p,n;
    unsigned joint[4];
    float weight[4];
    Vec world(Vec root,const Tr* delta)const{
        Vec v=root+p,q(0,0,0);
        for(unsigned k=0;k<4;k++)if(weight[k]>0)q+=(delta[joint[k]]*v)*weight[k];
        return q;
    }
};
using Sample=std::vector<Binding>;
struct Mesh {
    std::vector<Sample> samples;
    std::vector<Face> faces;
    void indices(const std::vector<Index>& ids){
        for(size_t i=0;i<ids.size();i+=3)faces.push_back({ids[i],ids[i+1],ids[i+2]});
    }
    const Sample& sample(unsigned pose)const{return samples[samples.size()==1?0:pose];}
};
inline Vec unit(const Vec& v,const Vec& fallback){
    float s=v.length2();
    return s>0?v/btSqrt(s):fallback;
}
struct Contact {
    Vec p{0,0,0},n{0,0,0};
    unsigned face=0;
    float d2=std::numeric_limits<float>::max();
    void project(Vec& x,float gap)const{
        float depth=gap-n.dot(x-p);
        if(depth>0)x+=depth*n;
    }
};
// Rest BVH seeds a local nearest-feature walk. All poses share topology.
// Evaluate each visited skin point once per frame, including breath and
// secondary motion. No distance cutoff or ragdoll collision surface.
struct Skin : Mesh {
    struct Box {
        Vec lo,hi;
        void include(const Vec& p){lo.setMin(p);hi.setMax(p);}
        float distance2(Vec x)const{
            Vec p=x;p.setMax(lo);p.setMin(hi);return (p-x).length2();
        }
    };
    struct Branch {Box box; unsigned begin,end,right;};
    std::vector<Branch> tree;
    std::vector<Vec> position;
    std::vector<std::vector<unsigned>> incident;
    std::vector<unsigned> epoch;
    unsigned frame=0;
    const Sample* active=nullptr;
    const Tr* transforms=nullptr;
    Vec origin{0,0,0};
    Vec vertex(unsigned k){
        if(epoch[k]!=frame){
            position[k]=(*active)[k].world(origin,transforms);epoch[k]=frame;
        }
        return position[k];
    }
    unsigned build(unsigned first,unsigned end){
        unsigned id=unsigned(tree.size());
        tree.push_back({{Vec(0,0,0),Vec(0,0,0)},first,end,0});
        // Use leaf storage when two child bounds cost more than their faces.
        if((end-first)*sizeof(Face)>2*sizeof(Box)){
            const auto& bind=samples.front();
            auto center=[&](Face t){return bind[t[0]].p+bind[t[1]].p+bind[t[2]].p;};
            Vec p=center(faces[first]);Box b{p,p};
            for(unsigned i=first+1;i<end;i++)b.include(center(faces[i]));
            int axis=(b.hi-b.lo).maxAxis();
            unsigned mid=first+(end-first)/2;
            std::nth_element(faces.begin()+first,faces.begin()+mid,faces.begin()+end,
                [&](Face a,Face c){return center(a)[axis]<center(c)[axis];});
            build(first,mid);
            unsigned right=build(mid,end);tree[id].right=right;
        }
        return id;
    }
    void prepare(){
        position.resize(samples.front().size());
        build(0,unsigned(faces.size()));
        incident.resize(position.size());epoch.resize(position.size());
        for(unsigned i=0;i<faces.size();i++)for(auto v:faces[i])incident[v].push_back(i);
        for(unsigned i=0;i<position.size();i++)position[i]=samples.front()[i].p;
        refit();
    }
    void animate(unsigned pose,Vec root,const Tr* delta){
        active=&sample(pose);origin=root;transforms=delta;++frame;
    }
    void refit(){
        for(size_t i=tree.size();i-->0;){
            auto& b=tree[i];
            if(b.right){
                b.box=tree[i+1].box;
                const auto& other=tree[b.right].box;
                b.box.lo.setMin(other.lo);b.box.hi.setMax(other.hi);
            }else{
                b.box.lo=b.box.hi=position[faces[b.begin][0]];
                for(unsigned j=b.begin;j<b.end;j++)for(auto k:faces[j])b.box.include(position[k]);
            }
        }
    }
    // Closest feature of a triangle (Ericson, Real-Time Collision Detection).
    static Vec closest(Vec p,Vec a,Vec b,Vec c,bool& inside){
        inside=false;
        Vec u=b-a,v=c-a;
        float d1=u.dot(p-a),d2=v.dot(p-a);
        if(d1<=0&&d2<=0)return a;
        float d3=u.dot(p-b),d4=v.dot(p-b);
        if(d3>=0&&d4<=d3)return b;
        float z=d1*d4-d3*d2;
        if(z<=0&&d1>=0&&d3<=0)return a+u*(d1/(d1-d3));
        float d5=u.dot(p-c),d6=v.dot(p-c);
        if(d6>=0&&d5<=d6)return c;
        float y=d5*d2-d1*d6;
        if(y<=0&&d2>=0&&d6<=0)return a+v*(d2/(d2-d6));
        float x=d3*d6-d5*d4;
        if(x<=0&&d4>=d3&&d5>=d6)return b+(c-b)*((d4-d3)/((d4-d3)+(d5-d6)));
        inside=true;
        return a+(u*y+v*z)/(x+y+z);
    }
    Contact track(Vec p,unsigned seed,unsigned rest){
        Contact out;out.face=seed;
        for(;;){
            unsigned first=out.face;
            auto f=faces[first];
            bool interior=false;
            auto consider=[&](unsigned j){
                auto t=faces[j];
                Vec a=vertex(t[0]),b=vertex(t[1]),c=vertex(t[2]);
                Vec n=(b-a).cross(c-a);
                if(n.length2()==0)return;
                bool inside;Vec q=closest(p,a,b,c,inside);
                float d2=(q-p).length2();
                if(d2<out.d2){out={q,n.normalized(),j,d2};interior=inside;}
            };
            if(out.d2==std::numeric_limits<float>::max()){
                consider(first);
                if(rest!=first)consider(rest);
                if(interior)return out;
                if(first!=out.face)continue;
            }
            for(auto v:f)for(auto j:incident[v])if(j!=first)consider(j);
            if(interior)return out;
            if(first==out.face)return out;
        }
    }
    void nearest(Vec p,Contact& out,unsigned i=0)const{
        const auto& node=tree[i];
        if(node.right){
            unsigned a=i+1,b=node.right;
            float da=tree[a].box.distance2(p),db=tree[b].box.distance2(p);
            if(db<da){std::swap(a,b);std::swap(da,db);}
            if(da<=out.d2)nearest(p,out,a);
            if(db<=out.d2)nearest(p,out,b);
        }else for(unsigned j=node.begin;j<node.end;j++){
            const auto& f=faces[j];
            Vec a=position[f[0]],b=position[f[1]],c=position[f[2]];
            Vec n=(b-a).cross(c-a);
            if(n.length2()==0)continue;
            bool inside;Vec q=closest(p,a,b,c,inside);
            float d2=(q-p).length2();
            if(d2<out.d2)out={q,n.normalized(),j,d2};
        }
    }
};
}
