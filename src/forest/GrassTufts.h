#pragma once
#include "GrassProjection.h"
#include "GrassLayout.h"
#include <algorithm>
#include <array>
#include <bitset>
#include <cmath>
#include <cstdint>
#include <vector>
#include <numeric>
#include <unordered_map>
#include <span>
#include <stdexcept>
#include <limits>
#include <bit>

namespace OASIS::Forest::Grass {
struct Point {float x{},z{};};
// Inverse of ForestRotation. Discard height only after undoing radial tilt.
inline Point OnStand(float x,float y,float z,Orientation pose,float scale){
    const float cr=std::cos(pose.roll),sr=std::sin(pose.roll);
    const float u=cr*x+sr*y;
    const float v=std::cos(pose.pitch)*z-std::sin(pose.pitch)*(cr*y-sr*x);
    const float c=std::cos(pose.yaw),s=std::sin(pose.yaw);
    return {(c*u-s*v)/scale,(s*u+c*v)/scale};
}
// Distances in the stand's two grid coordinates, measured in world metres.
struct Metric {
    double xx=1,xz=0,zz=1;
    Metric()=default;
    explicit Metric(const Footprint& f):xx(Inner(f.x,f.x)),xz(Inner(f.x,f.z)),zz(Inner(f.z,f.z)){}
    double Det()const{return xx*zz-xz*xz;}
    Point Local(const Footprint& f,WorldPoint delta)const{
        const double u=Inner(delta,f.x),v=Inner(delta,f.z);
        return {float((zz*u-xz*v)/Det()),float((xx*v-xz*u)/Det())};
    }
    double Dot(double x,double z,double u,double v)const{
        return x*(xx*u+xz*v)+z*(xz*u+zz*v);
    }
    float Reach(float r)const{return float(r*std::sqrt(std::max(xx,zz)/Det()));}
};
inline uint32_t Seed(unsigned i){return 0x47524153u^(i+1u)*0x9e3779b9u;}
inline float Random(uint32_t n){
    n^=n>>16;n*=0x7feb352du;n^=n>>15;n*=0x846ca68bu;n^=n>>16;
    return float(n&0x00ffffffu)/16777215.f;
}
inline float Variation(uint32_t seed,int a){return Random(seed^uint32_t(a+1)*0x9e3779b9u^19u*0x85ebca6bu^31u*0xc2b2ae35u);}
// A cubic partition of unity. Wrapped samples switch owners with
// probability S(|u|). At a given location the neighbouring densities
// 1-S(t) and 1-S(1-t) sum to one. No duplicated strip or hard footprint.
// The same construction is invariant under the recipe's quarter turns.
inline float Blend(float t){return t*t*(3.f-2.f*t);}
inline Point Root(unsigned i,Layout layout=ActiveLayout()){
    const auto seed=Seed(i);
    const auto axis=[&](int channel){
        float u=Variation(seed,channel)-.5f;
        if(layout.meadow&&Variation(seed,channel+2)<Blend(std::abs(u)))
            u-=std::copysign(1.f,u);
        return layout.Step()*u;
    };
    return {axis(1),axis(2)};
}
inline constexpr float BladeHeight(float u){
    // Preserve the old (.80 .. 1.05) mean, with the requested +/-15%.
    return ((.80f+1.05f)*.5f)*(1.f+.15f*(2.f*u-1.f));
}
struct Contact {uint16_t tuft;uint8_t direction;};
using Crushed=std::bitset<TuftCount>;
using Directions=std::unordered_map<uint16_t,uint8_t>;
inline constexpr unsigned Aggregate=4,AggregateCount=TuftCount/Aggregate,States=9;
static_assert(TuftCount%Aggregate==0);
// Stable eight-direction states; nearest direction to the real wheel path.
// A stationary landing uses the actual wheel heading instead of a fake sweep.
inline constexpr std::array<Point,States> Axes{{
    {0,0},{1,0},{-1,0},{0,1},{0,-1},
    {.7071067812f,.7071067812f},{-.7071067812f,.7071067812f},
    {.7071067812f,-.7071067812f},{-.7071067812f,-.7071067812f}
}};
inline uint8_t Direction(Point a,Point b,Point heading={0,1}){
    float x=b.x-a.x,z=b.z-a.z;
    if(x==0&&z==0){x=heading.x;z=heading.z;}
    uint8_t best=1;float score=-std::numeric_limits<float>::infinity();
    for(uint8_t s=1;s<States;++s){
        const auto p=Axes[s];const float dot=x*p.x+z*p.z;
        if(dot>score){score=dot;best=s;}
    }
    return best;
}
inline std::array<uint16_t,TuftCount> SpatialOrder(){
    std::array<uint16_t,TuftCount> order{};std::iota(order.begin(),order.end(),uint16_t(0));
    const auto morton=[](Point p){
        const auto axis=[](float v){return uint32_t(std::clamp((v+5.f)*102.3f,0.f,1023.f));};
        const auto x=axis(p.x),z=axis(p.z);uint32_t code=0;
        for(unsigned b=0;b<10;++b)code|=((x>>b)&1u)<<(2*b),code|=((z>>b)&1u)<<(2*b+1);
        return code;
    };
    std::array<uint32_t,TuftCount> codes{};
    for(unsigned i=0;i<TuftCount;++i)codes[i]=morton(Root(i));
    std::sort(order.begin(),order.end(),[&](uint16_t a,uint16_t b){return codes[a]!=codes[b]?codes[a]<codes[b]:a<b;});
    return order;
}
// Relative cluster indices: upright groups of four, then five states per
// canonical tuft. Replace an aggregate only when one of its roots was hit.
// Every tuft appears exactly once in the resulting BLAS.
inline std::vector<uint32_t> References(const std::array<uint16_t,TuftCount>& order,const Directions& crushed){
    std::vector<uint32_t> refs;refs.reserve(AggregateCount+3*std::min<size_t>(crushed.size(),AggregateCount));
    for(unsigned g=0;g<AggregateCount;++g){
        bool changed=false;
        for(unsigned j=0;j<Aggregate;++j)changed|=crushed.contains(order[g*Aggregate+j]);
        if(!changed){refs.push_back(g);continue;}
        for(unsigned j=0;j<Aggregate;++j){
            const uint16_t tuft=order[g*Aggregate+j];const auto it=crushed.find(tuft);
            const unsigned state=it==crushed.end()?0u:it->second;
            refs.push_back(AggregateCount+uint32_t(tuft)*States+state);
        }
    }
    return refs;
}
// Per edited stand: word zero is the maximum displacement of the actual
// touched poses; following words identify their source DAG ancestor groups.
inline bool MarkAffected(std::span<uint32_t> words,std::span<const uint32_t> groups,float displacement){
    if(words.empty()||!std::isfinite(displacement)||displacement<0)throw std::runtime_error("grass pose envelope");
    const uint32_t before=words[0];
    words[0]=std::bit_cast<uint32_t>(std::max(std::bit_cast<float>(before),displacement));
    bool changed=before!=words[0];
    for(auto g:groups){
        const size_t index=1u+size_t(g/32u);
        if(index>=words.size())throw std::runtime_error("grass affected group range");
        const auto bit=1u<<(g%32u);
        changed|=(words[index]&bit)==0;
        words[index]|=bit;
    }
    return changed;
}
// Preserve CLOD triangles and botanical owner identities across every cut.
// A triangle can have up to three owners after simplification.
struct CutFragment {
    std::array<uint16_t,3> owners{};
    uint8_t count{};
    std::vector<uint32_t> variants;
    unsigned Code(const Directions& state)const{
        unsigned code=0,multiplier=1;
        for(unsigned j=0;j<count;++j){
            const auto it=state.find(owners[j]);
            if(it!=state.end())code+=multiplier*it->second;
            multiplier*=States;
        }
        return code;
    }
};
struct CutCluster {uint32_t upright{};std::vector<CutFragment> fragments;};
// Computed once for a shared cut. A root absent from this cut cannot
// change any of its fragment codes, but still belongs to the world state.
inline Crushed CutOwners(std::span<const uint32_t> cut,std::span<const CutCluster> recipes,uint32_t first){
    Crushed owners;
    for(auto id:cut){
        if(id<first||id-first>=recipes.size())throw std::runtime_error("grass CLOD cluster provenance");
        for(const auto& f:recipes[id-first].fragments)
            for(unsigned n=0;n<f.count;++n)owners.set(f.owners[n]);
    }
    return owners;
}
inline std::vector<uint32_t> CutReferences(std::span<const uint32_t> cut,
    std::span<const CutCluster> recipes,uint32_t first,const Directions& state,const Crushed* excluded=nullptr){
    std::vector<uint32_t> result;result.reserve(cut.size());
    for(auto id:cut){
        if(id<first||id-first>=recipes.size())throw std::runtime_error("grass CLOD cluster provenance");
        const auto& recipe=recipes[id-first];
        // Until the first modified fragment, one upright reference suffices.
        // Earlier fragments have known code zero. Never walk their owners twice.
        bool changed=false;
        for(const auto& fragment:recipe.fragments){
            // A simplified triangle can span several owners. Never bridge
            // an excluded root, even at a coarser cut or after a tyre stroke.
            bool skip=false;
            if(excluded)for(unsigned j=0;j<fragment.count;++j)
                skip|=excluded->test(fragment.owners[j]);
            const auto code=skip?0u:fragment.Code(state);
            if(!changed){
                if(!code&&!skip)continue;
                for(const auto& prior:recipe.fragments){
                    if(&prior==&fragment)break;
                    result.push_back(prior.variants.at(0));
                }
                changed=true;
            }
            if(!skip)result.push_back(fragment.variants.at(code));
        }
        if(!changed)result.push_back(recipe.upright);
    }
    return result;
}
// Broad phase only. Buckets do NOT determine deformation granularity.
class Roots {
    static constexpr int Side=20;
    std::array<Point,TuftCount> roots_{};
    std::array<std::vector<uint16_t>,Side*Side> bins_{};
    Layout layout_;
    int Axis(float p)const{
        const float extent=layout_.HalfExtent();
        return std::clamp(int(std::floor((p+extent)*(Side/(2.f*extent)))),0,Side-1);
    }
public:
    explicit Roots(Layout layout=ActiveLayout()):layout_(layout){for(unsigned i=0;i<layout_.Tufts();++i){const auto p=Root(i,layout_);roots_[i]=p;bins_[Axis(p.z)*Side+Axis(p.x)].push_back(uint16_t(i));}}
    // All tyres touching this stand share one broad phase. The mask
    // keeps the true contact order when their swept paths intersect.
    struct Segment {
        Point a,b;
        float dx,dz,radius;
        Metric metric;
        double d2,radius2;
        uint64_t order;
        uint8_t direction;
        Segment(Point start,Point end,float r,uint64_t rank,Point heading={0,1},Metric m={}):a(start),b(end),
            dx(b.x-a.x),dz(b.z-a.z),radius(m.Reach(r)),metric(m),
            d2(m.Dot(dx,dz,dx,dz)),radius2(double(r)*r),order(rank),direction(Direction(a,b,heading)){}
        bool Contains(Point p)const{
            if(p.x<std::min(a.x,b.x)-radius||p.x>std::max(a.x,b.x)+radius||
               p.z<std::min(a.z,b.z)-radius||p.z>std::max(a.z,b.z)+radius)return false;
            const double t=d2>0.?std::clamp(metric.Dot(p.x-a.x,p.z-a.z,dx,dz)/d2,0.,1.):0.;
            const double ex=p.x-(a.x+t*dx),ez=p.z-(a.z+t*dz);
            return metric.Dot(ex,ez,ex,ez)<=radius2;
        }
    };
    template<class Hit> void Sweep(std::span<Segment> path,Crushed& state,Hit&& hit)const{
        if(path.empty())return;
        // With a common direction the winner cannot change the pose. Collapse
        // straight runs after projection, where a curved planet can still
        // produce a straight tyre track. Never cut across bends or reversals.
        if(std::all_of(path.begin(),path.end(),[&](const Segment& s){return s.direction==path.front().direction;})){
            size_t count=1;
            for(size_t j=1;j<path.size();++j){
                auto& a=path[count-1];const auto& b=path[j];
                if(a.radius==b.radius&&a.b.x==b.a.x&&a.b.z==b.a.z&&
                   double(a.dx)*b.dz==double(a.dz)*b.dx&&double(a.dx)*b.dx+double(a.dz)*b.dz>0.){
                    a.b=b.b;a.dx=a.b.x-a.a.x;a.dz=a.b.z-a.a.z;a.d2=a.metric.Dot(a.dx,a.dz,a.dx,a.dz);
                }else path[count++]=b;
            }
            path=path.first(count);
        }else std::sort(path.begin(),path.end(),[](const auto& a,const auto& b){return a.order<b.order;});
        // Long strokes use successive masks. No limit on distance or contacts.
        while(!path.empty()){
            std::array<uint64_t,Side*Side> masks{};
            std::array<uint16_t,Side*Side> active;
            const size_t n=std::min<size_t>(64,path.size());
            size_t count=0;
            for(size_t j=0;j<n;++j){
                const auto& s=path[j];const auto r=s.radius;
                if(!(r>=0.f)||!std::isfinite(r)||!std::isfinite(s.a.x)||!std::isfinite(s.a.z)||
                   !std::isfinite(s.b.x)||!std::isfinite(s.b.z))continue;
                const float x0=std::min(s.a.x,s.b.x)-r,x1=std::max(s.a.x,s.b.x)+r;
                const float z0=std::min(s.a.z,s.b.z)-r,z1=std::max(s.a.z,s.b.z)+r;
                const float extent=layout_.HalfExtent();
                if(x1< -extent||x0>extent||z1< -extent||z0>extent)continue;
                for(int z=Axis(z0);z<=Axis(z1);++z)for(int x=Axis(x0);x<=Axis(x1);++x){
                    const auto bin=uint16_t(z*Side+x);
                    if(!masks[bin])active[count++]=bin;
                    masks[bin]|=uint64_t(1)<<j;
                }
            }
            for(size_t j=0;j<count;++j){
                const auto bin=active[j];
                for(auto i:bins_[bin]){
                    if(state.test(i))continue;
                    for(auto mask=masks[bin];mask;mask&=mask-1){
                        const auto& s=path[std::countr_zero(mask)];
                        if(!s.Contains(roots_[i]))continue;
                        state.set(i);hit(i,s.direction);break;
                    }
                }
            }
            path=path.subspan(n);
        }
    }
    template<class Hit> void Sweep(Point a,Point b,float radius,Crushed& state,Hit&& hit)const{
        Segment s(a,b,radius,0);
        Sweep(std::span(&s,1),state,[&](unsigned i,uint8_t){hit(i);});
    }
};
}
