#pragma once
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
#include <map>
#include <optional>

namespace OASIS::Forest::Grass {
inline constexpr unsigned TuftCount=9600u,BladesPerTuft=5u;
inline constexpr float CellSize=10.f;
struct Point {float x{},z{};};
inline uint32_t Seed(unsigned i){return 0x47524153u^(i+1u)*0x9e3779b9u;}
inline float Random(uint32_t n){
    n^=n>>16;n*=0x7feb352du;n^=n>>15;n*=0x846ca68bu;n^=n>>16;
    return float(n&0x00ffffffu)/16777215.f;
}
inline float Variation(uint32_t seed,int a){return Random(seed^uint32_t(a+1)*0x9e3779b9u^19u*0x85ebca6bu^31u*0xc2b2ae35u);}
inline Point Root(unsigned i){const auto seed=Seed(i);return {CellSize*(Variation(seed,1)-.5f),CellSize*(Variation(seed,2)-.5f)};}
using Crushed=std::bitset<TuftCount>;
using Directions=std::unordered_map<uint16_t,uint8_t>;
enum class TrailMode : unsigned {On=0,Off=1,Auto=2};
inline constexpr size_t AutoTrailTiles=12;
// Canonical session policy, independent of renderer residency and GPU row IDs.
class TrailWindow {
    TrailMode mode_=TrailMode::Auto;
    uint64_t clock_{};
    std::map<uint64_t,uint32_t> order_;
    std::unordered_map<uint32_t,uint64_t> stamps_;
    uint32_t PopOldest(){
        const auto it=order_.begin();const uint32_t id=it->second;
        stamps_.erase(id);order_.erase(it);return id;
    }
public:
    TrailMode Mode()const{return mode_;}
    size_t Size()const{return stamps_.size();}
    std::vector<uint32_t> SetMode(TrailMode mode){
        mode_=mode;std::vector<uint32_t> evicted;
        const size_t limit=mode==TrailMode::Off?0u:mode==TrailMode::Auto?AutoTrailTiles:std::numeric_limits<size_t>::max();
        while(order_.size()>limit)evicted.push_back(PopOldest());
        return evicted;
    }
    std::optional<uint32_t> Touch(uint32_t id){
        if(mode_==TrailMode::Off)return {};
        if(!order_.empty()&&order_.rbegin()->second==id)return {};
        if(const auto it=stamps_.find(id);it!=stamps_.end())order_.erase(it->second);
        stamps_[id]=++clock_;order_.emplace(clock_,id);
        if(mode_==TrailMode::Auto&&order_.size()>AutoTrailTiles)return PopOldest();
        return {};
    }
};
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
inline void MarkAffected(std::span<uint32_t> words,std::span<const uint32_t> groups,float displacement){
    if(words.empty()||!std::isfinite(displacement)||displacement<0)throw std::runtime_error("grass pose envelope");
    words[0]=std::bit_cast<uint32_t>(std::max(std::bit_cast<float>(words[0]),displacement));
    for(auto g:groups){
        const size_t index=1u+size_t(g/32u);
        if(index>=words.size())throw std::runtime_error("grass affected group range");
        words[index]|=1u<<(g%32u);
    }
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
inline std::vector<uint32_t> CutReferences(std::span<const uint32_t> cut,
    std::span<const CutCluster> recipes,uint32_t first,const Directions& state){
    std::vector<uint32_t> result;result.reserve(cut.size());
    for(auto id:cut){
        if(id<first||id-first>=recipes.size())throw std::runtime_error("grass CLOD cluster provenance");
        const auto& recipe=recipes[id-first];
        bool changed=false;
        for(const auto& fragment:recipe.fragments)if(fragment.Code(state)!=0){changed=true;break;}
        if(!changed){result.push_back(recipe.upright);continue;}
        for(const auto& fragment:recipe.fragments)result.push_back(fragment.variants.at(fragment.Code(state)));
    }
    return result;
}
// Broad phase only. Buckets do NOT determine deformation granularity.
class Roots {
    static constexpr int Side=20;
    std::array<Point,TuftCount> roots_{};
    std::array<std::vector<uint16_t>,Side*Side> bins_{};
    static int Axis(float p){return std::clamp(int(std::floor((p+CellSize*.5f)*(Side/CellSize))),0,Side-1);}
public:
    Roots(){for(unsigned i=0;i<TuftCount;++i){const auto p=Root(i);roots_[i]=p;bins_[Axis(p.z)*Side+Axis(p.x)].push_back(uint16_t(i));}}
    // Local cell coordinates: wheel sweep is a capsule, not a rectangle.
    // A bit is set before notification, so overlapping wheels never emit it twice.
    template<class Hit> void Sweep(Point a,Point b,float radius,Crushed& state,Hit&& hit,bool* touched=nullptr)const{
        if(!(radius>=0.f)||!std::isfinite(radius)||!std::isfinite(a.x)||!std::isfinite(a.z)||!std::isfinite(b.x)||!std::isfinite(b.z))return;
        const float x0=std::min(a.x,b.x)-radius,x1=std::max(a.x,b.x)+radius;
        const float z0=std::min(a.z,b.z)-radius,z1=std::max(a.z,b.z)+radius;
        if(x1<-5.f||x0>5.f||z1<-5.f||z0>5.f)return;
        const float dx=b.x-a.x,dz=b.z-a.z,d2=dx*dx+dz*dz,r2=radius*radius;
        for(int z=Axis(z0);z<=Axis(z1);++z)for(int x=Axis(x0);x<=Axis(x1);++x)
            for(uint16_t i:bins_[z*Side+x]){
                if(!touched&&state.test(i))continue;
                const auto p=roots_[i];
                const float t=d2>0.f?std::clamp(((p.x-a.x)*dx+(p.z-a.z)*dz)/d2,0.f,1.f):0.f;
                const float ex=p.x-(a.x+t*dx),ez=p.z-(a.z+t*dz);
                if(ex*ex+ez*ez<=r2){if(touched)*touched=true;if(!state.test(i)){state.set(i);hit(i);}}
            }
    }
};
}
