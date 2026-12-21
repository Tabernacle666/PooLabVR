#pragma once
#include "Mg2ViewMetric.h"
#include <array>
#include <bit>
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

struct Snapshot {std::vector<Kernel> kernels;std::vector<unsigned> keys;};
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
    struct Support {
        float r2,elongation;
        explicit Support(const Kernel& k):r2(1.f/k.inverseR2),elongation(r2/(1.f-k.axis.squared())){}
    };
    Rect bounds(const Kernel& k)const{return bounds(k,Support(k));}
    Rect bounds(const Kernel& k,const Support& support)const{
        const auto p=k.p-origin;
        const float w=depth.dot(p)+bias;
        const auto reach=[&](Vec n){
            const float d=n.dot(k.axis);
            return std::sqrt(support.r2*n.squared()+support.elongation*d*d);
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
// One ordered ID stream per eye pair, one for the light. The GPU builds
// separable coverage masks for 32 IDs at a time. Only exclusions are shared.
struct RayIndex {
    static constexpr unsigned Side=128,Wide=16,Count=Side*Side+Wide*Wide;
    static constexpr unsigned MaxEyes=4,Block=32,MaxBins=16;
    struct Span {
        unsigned x=1,y=1,u=0,v=0,side=Side;
        bool empty()const{return x>u;}
        template<class F> void each(F emit)const{
            for(unsigned j=y;j<=v;++j){
                unsigned start=(side==Side?0:Side*Side)+j*side;
                for(unsigned i=x;i<=u;++i)emit(start+i);
            }
        }
    };
    struct Entry {Span span;unsigned id;};
    struct Plane {Rect visible;};
    struct Sample {
        double time=-1;
        Rect box;
        float alpha{};
        unsigned lo{},hi{};
    };
    struct Family {
        std::vector<Entry> entries;
        std::vector<unsigned> cursor;
        void insert(Span s,unsigned id){
            if(s.empty())return;
            entries.push_back({s,id});
            s.each([&](unsigned i){++cursor[i];});
        }
        // The right-only part of a rectangle consists of at most four strips.
        // Every shared ID occurs just once, even with asymmetric projections.
        unsigned unite(Span a,Span b,unsigned id){
            insert(a,id);
            if(b.empty())return 0;
            const unsigned x=std::max(a.x,b.x),u=std::min(a.u,b.u);
            const unsigned y=std::max(a.y,b.y),v=std::min(a.v,b.v);
            if(a.side!=b.side||x>u||y>v){insert(b,id);return 0;}
            if(b.y<y)insert({b.x,b.y,b.u,y-1,b.side},id);
            if(b.v>v)insert({b.x,v+1,b.u,b.v,b.side},id);
            if(b.x<x)insert({b.x,y,x-1,v,b.side},id);
            if(b.u>u)insert({u+1,y,b.u,v,b.side},id);
            return (u-x+1)*(v-y+1);
        }
    };
    std::array<Plane,MaxEyes+1> planes;
    std::array<Family,MaxEyes/2+1> families;
    std::array<std::vector<Sample>,MaxEyes+1> history;
    std::vector<unsigned> words;
    unsigned bins{},shift{},views{},shared{},built{},reused{},maskWords{},rectStart{},particles{},jobStart{},jobs{};
    double now{};
    float pixels{},error{};
    void begin(unsigned eyes,const Mg2ViewMetric& metric,double clock){
        views=eyes;now=clock;shared=built=reused=maskWords=jobs=0;
        pixels=metric.pixelSpan();
        error=std::max(.01f,metric.errorPixels);
        // The MG2 error controls the granularity of shared visibility work.
        // Even below that error all optical contributions survive.
        const auto resolution=std::bit_ceil(std::clamp(unsigned(std::ceil(pixels/(Side*error))),4u,MaxBins));
        if(bins!=resolution){bins=resolution;shift=std::countr_zero(bins);for(auto& h:history)h.clear();}
        for(auto& p:planes)p.visible={};
        for(unsigned j=0;j<=(views+1)/2;++j){
            auto& f=families[j];f.entries.clear();f.cursor.assign(Count,0);
        }
        rectStart=3*Count*((views+1)/2+1);
    }
    Span project(unsigned observer,unsigned id,unsigned key,Rect r,float alpha){
        auto* dst=words.data()+rectStart+2*(observer*particles+id);
        if(r.empty()){dst[0]=UINT32_MAX;dst[1]=0;return {};}
        planes[observer].visible.include(r);
        auto& h=history[observer][key];
        // MT2 local demand. The last quantized support is a certificate, not
        // an estimate. Even a slot reused after compaction must pass containment.
        const double age=now-h.time;
        if(age>=0.&&age+1.e-9<1./24.&&h.time>=0.&&!(h.lo>>31)){
            const auto b=h.box;
            const float drift=std::max({std::abs(r.x-b.x),std::abs(r.y-b.y),
                std::abs(r.u-b.u),std::abs(r.v-b.v),std::abs(alpha-h.alpha)*std::max(r.u-r.x,r.v-r.y)});
            const float scale=float(Side*bins);
            if(drift*pixels<=error&&r.x*scale>=float(h.lo&65535u)&&r.y*scale>=float((h.lo>>16)&32767u)
                &&r.u*scale<float((h.hi&65535u)+1)&&r.v*scale<float((h.hi>>16)+1)){
                // Containment inside a fine span preserves accumulation order.
                dst[0]=h.lo;dst[1]=h.hi;++reused;
                return {(h.lo&65535u)>>shift,h.lo>>(16+shift),
                        (h.hi&65535u)>>shift,h.hi>>(16+shift),Side};
            }
        }
        ++built;
        auto quantize=[&](unsigned side){
            const unsigned n=side*bins;
            const unsigned x=unsigned(r.x*n),y=unsigned(r.y*n);
            const unsigned u=std::min(n-1,unsigned(r.u*n)),v=std::min(n-1,unsigned(r.v*n));
            dst[0]=x|(y<<16)|(side==Wide?0x80000000u:0u);dst[1]=u|(v<<16);
            return Span{x>>shift,y>>shift,u>>shift,v>>shift,side};
        };
        auto b=quantize(Side);
        if((b.u-b.x+1)*(b.v-b.y+1)>144)b=quantize(Wide);
        h={now,r,alpha,dst[0],dst[1]};
        return b;
    }
    void select(const Snapshot& s,const Projection* lenses,const Projection* light){
        particles=unsigned(s.kernels.size());
        words.resize(rectStart+2*(views+1)*particles);
        const unsigned slots=std::bit_ceil(std::max(1u,particles));
        for(unsigned j=0;j<=views;++j)history[j].resize(slots);
        const unsigned pairs=(views+1)/2;
        for(unsigned i=0;i<particles;++i){
            const auto& k=s.kernels[i];
            const Projection::Support support(k);
            const auto key=(s.keys.empty()?i:s.keys[i])&(slots-1);
            for(unsigned j=0;j<views;j+=2){
                auto a=project(j,i,key,lenses[j].bounds(k,support),k.alpha);
                auto b=j+1<views?project(j+1,i,key,lenses[j+1].bounds(k,support),k.alpha):Span{};
                shared+=families[j/2].unite(a,b,i);
            }
            if(light)families[pairs].insert(project(views,i,key,light->bounds(k,support),k.alpha),i);
        }
        unsigned end=unsigned(words.size());
        for(unsigned j=0;j<=pairs;++j){
            auto& family=families[j];
            const unsigned eyes=2*j+1<views?2:1;
            for(unsigned t=0;t<Count;++t){
                const auto page=3*(j*Count+t),count=family.cursor[t];
                words[page]=end;words[page+1]=count;words[page+2]=maskWords;
                const unsigned blocks=(count+Block-1)/Block;
                jobs+=blocks;
                maskWords+=blocks*2*bins*eyes;
                family.cursor[t]=end;end+=count;
            }
        }
        // Independent jobs even for a very dense page. Don't launch any
        // waves for empty tiles, or serialize a whole column on one wave.
        jobStart=end;
        words.resize(std::size_t(end)+2ull*jobs);
        for(unsigned tile=0;tile<(pairs+1)*Count;++tile){
            for(unsigned i=0;i<words[3*tile+1];i+=Block){
                words[end++]=tile;words[end++]=i;
            }
        }
        for(unsigned j=0;j<=pairs;++j){
            auto& f=families[j];
            for(const auto& entry:f.entries)
                entry.span.each([&](unsigned t){words[f.cursor[t]++]=entry.id;});
        }
    }
#ifdef OASIS_SMOKE_TEST
    // CPU mirror of the wave ballots and the pixel lookup.
    std::vector<unsigned> masks;
    void makeMasks(){
        masks.assign(maskWords,0);
        for(unsigned job=0;job<jobs;++job){
            const auto key=words[jobStart+job*2],begin=words[jobStart+job*2+1];
            const auto family=key/Count,t=key%Count,page=3*key;
            const auto eyes=family*2+1<views?2u:1u,first=std::min(family*2,views);
            const bool wide=t>=Side*Side;
            const unsigned side=wide?Wide:Side,tile=wide?t-Side*Side:t;
            for(unsigned eye=first;eye<first+eyes;++eye){
                for(unsigned i=begin;i<std::min(begin+Block,words[page+1]);++i){
                    const auto id=words[words[page]+i],p=rectStart+2*(eye*particles+id);
                    const unsigned lo=words[p],hi=words[p+1];
                    if(lo==UINT32_MAX||bool(lo>>31)!=wide)continue;
                    const unsigned m=words[page+2]+(i/Block*eyes+eye%eyes)*2*bins;
                    for(unsigned b=0;b<bins;++b){
                        const auto x=tile%side*bins+b,y=tile/side*bins+b;
                        if(x>=(lo&65535)&&x<=(hi&65535))masks[m+b]|=1u<<(i%Block);
                        if(y>=((lo>>16)&32767)&&y<=(hi>>16))masks[m+bins+b]|=1u<<(i%Block);
                    }
                }
            }
        }
    }
    template<class Test> void visit(unsigned eye,float u,float v,Test test)const{
        const auto family=eye==views?(views+1)/2:eye/2;
        const auto eyes=family*2+1<views?2u:1u;
        for(unsigned side:{Side,Wide}){
            const auto x=std::min(side*bins-1,unsigned(std::clamp(u,0.f,1.f)*float(side*bins)));
            const auto y=std::min(side*bins-1,unsigned(std::clamp(v,0.f,1.f)*float(side*bins)));
            const auto page=3*(family*Count+(side==Wide?Side*Side:0)+y/bins*side+x/bins);
            for(unsigned i=0;i<words[page+1];i+=Block){
                const auto m=words[page+2]+(i/Block*eyes+eye%eyes)*2*bins;
                unsigned bits=masks[m+x%bins]&masks[m+bins+y%bins];
                for(;bits;bits&=bits-1)
                    if(!test(words[words[page]+i+std::countr_zero(bits)]))return;
            }
        }
    }
#endif
};
}
