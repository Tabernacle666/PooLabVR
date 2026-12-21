#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>
#include <cstddef>

namespace OASIS::Smoke {
struct Vec {
    float x{},y{},z{};
    Vec operator+(Vec b)const{return {x+b.x,y+b.y,z+b.z};}
    Vec operator-(Vec b)const{return {x-b.x,y-b.y,z-b.z};}
    Vec operator*(float a)const{return {x*a,y*a,z*a};}
    float dot(Vec b)const{return x*b.x+y*b.y+z*b.z;}
    float squared()const{return dot(*this);}
    Vec unit()const{return *this*(1.f/std::sqrt(1.e-12f+squared()));}
};
// Dimensionless metric of a compact density kernel elongated by local flow.
// x' squared = dot(x,x)-dot(x,axis)^2. The same metric is used for both eyes
// and solar rays. There is no rendered surface at the edge of the support.
struct Kernel {
    Vec p;
    float inverseR2;
    Vec axis;
    float alpha;
    float extent()const{return 1.f/std::sqrt(inverseR2*(1.f-axis.squared()));}
};

struct Snapshot {std::vector<Kernel> kernels;};
// Project compact supports into an index of candidates. Only particle IDs
// and offsets are stored. No density, depth or colour is baked into tiles.
struct Rect {
    float x=1,y=1,u=0,v=0;
    bool empty()const{return x>=u||y>=v;}
    void include(Rect b){
        if(b.empty())return;
        x=std::min(x,b.x);y=std::min(y,b.y);u=std::max(u,b.u);v=std::max(v,b.v);
    }
};
struct Projection {
    Vec horizontal,vertical,depth,origin;
    float bias=0;
    Rect bounds(const Kernel& k)const{
        const auto p=k.p-origin;
        const float w=depth.dot(p)+bias,r2=1.f/k.inverseR2;
        const float elongation=r2/(1.f-k.axis.squared());
        const auto reach=[&](Vec n){
            const float d=n.dot(k.axis);
            return std::sqrt(r2*n.squared()+elongation*d*d);
        };
        const float nearW=w-reach(depth);
        if(2*w<=nearW)return {};
        if(nearW<w*.5f||nearW<=0){
            // Crossing the eye plane matters only inside the four side planes.
            for(auto n:{depth*.5f+horizontal,depth*.5f-horizontal,
                        depth*.5f+vertical,depth*.5f-vertical})
                if(n.dot(p)+bias*.5f+reach(n)<0.f)return {};
            if(nearW<=0.f)return {0,0,1,1};
        }
        const float a=horizontal.dot(p)/w,b=vertical.dot(p)/w;
        const float du=reach(horizontal-depth*a)/nearW+.00002f;
        const float dv=reach(vertical-depth*b)/nearW+.00002f;
        return {std::max(0.f,.5f+a-du),std::max(0.f,.5f+b-dv),
                std::min(1.f,.5f+a+du),std::min(1.f,.5f+b+dv)};
    }
};
inline Vec cross(Vec a,Vec b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
inline Projection solar(Vec light,const Snapshot& s){
    const auto n=light.unit();
    const auto h=cross(n,std::abs(n.z)<.9f?Vec{0,0,1}:Vec{0,1,0}).unit(),v=cross(n,h);
    float x=.1f,y=.1f;
    for(const auto& k:s.kernels){
        const float r=k.extent();
        x=std::max(x,std::abs(k.p.dot(h))+r);
        y=std::max(y,std::abs(k.p.dot(v))+r);
    }
    return {h*(.498f/x),v*(.498f/y),light*(-1.f/light.squared()),{},1.f};
}
struct RayIndex {
    static constexpr unsigned Side=128,Wide=16,Count=Side*Side+Wide*Wide;
    struct Span {int x,y,u,v;unsigned id,stride,base;};
    std::vector<Span> spans;
    std::vector<unsigned> cursor,words;
    Rect append(const Snapshot& s,const Projection& view,unsigned base){
        cursor.assign(Count,0);
        spans.clear();
        Rect visible;
        for(unsigned i=0;i<s.kernels.size();++i){
            const Rect r=view.bounds(s.kernels[i]);
            if(r.empty())continue;
            visible.include(r);
            Span b{int(r.x*Side),int(r.y*Side),std::min(int(Side)-1,int(r.u*Side)),
                         std::min(int(Side)-1,int(r.v*Side)),i,Side,0};
            // Store a wide footprint once per 8x8 tile block. It is still
            // intersected with exactly the same kernel and chord.
            if((b.u-b.x+1)*(b.v-b.y+1)>144)
                b={b.x/8,b.y/8,b.u/8,b.v/8,i,Wide,Side*Side};
            spans.push_back(b);
            for(int y=b.y;y<=b.v;++y)for(int x=b.x;x<=b.u;++x)++cursor[b.base+y*b.stride+x];
        }
        unsigned stop=unsigned(words.size());
        for(unsigned i=0;i<Count;++i){
            words[base+i]=stop;
            const unsigned n=cursor[i];cursor[i]=stop;stop+=n;
        }
        words[base+Count]=stop;
        words.resize(stop);
        for(auto b:spans)
            for(int y=b.y;y<=b.v;++y)for(int x=b.x;x<=b.u;++x)words[cursor[b.base+y*b.stride+x]++]=b.id;
        return visible;
    }
    void begin(unsigned views){words.resize((views+1)*(Count+1));}
};
}
