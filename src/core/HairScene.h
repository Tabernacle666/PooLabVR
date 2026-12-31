#pragma once
#include "HairGroom.h"
#include "HairClips.h"
#include "Wardrobe.h"
#include <atomic>
#include <bit>
#include <cmath>
#include <memory>
#include <optional>
namespace OASIS::Hair02 {
struct Triangle { uint32_t a,b,c,part; };
struct Item { Triangle triangle; V center; double area{}; };
struct Region { uint32_t mesh=0,variants=0; };
struct Layout {
    Scalp hair;
    HairClips clips;
    HairGroom groom;
    float mass{};
    std::vector<Item> items;
    // Skinning channel 23 supplies the moving tissue, in bind coordinates.
    struct Site {unsigned vertex;float x,weight;};
    std::array<std::vector<Site>,3> chest;
    float chestOmega{};
    Region body[3]{};
    std::array<unsigned,3> sizes{};
    void add(uint32_t part,const std::vector<V>& points,const std::vector<uint16_t>& indices){
        sizes[part]=unsigned(points.size());
        for(size_t i=0;i<indices.size();i+=3){
            unsigned a=indices[i],b=indices[i+1],c=indices[i+2];
            items.push_back({{a,b,c,part},(points[a]+points[b]+points[c])*(1./3),
                norm(cross(points[b]-points[a],points[c]-points[a]))/2});
        }
    }
};
inline std::shared_ptr<Layout> model;
// The render and hair passes use the same two walkable surfaces in the preview.
struct Slab {float x,y,z,width,height,depth;};
inline constexpr Slab street{0,.04f,0,80,.08f,80},pad{0,.12f,5.4f,10,.08f,5};
// Count display periods between consecutive active poses, not render calls.
// A missed refresh changes the duration of this one update. There is no
// accumulator, catch-up loop or physics tick during a pause. Quantizing
// to the headset period keeps ordinary prediction jitter out of XPBD.
struct FrameClock {
    std::optional<uint64_t> previous;
    std::optional<double> display;
    double advance(uint64_t frameId,double now,double period){
        if(previous&&*previous==frameId)return 0.;
        const bool first=!previous;
        const bool consecutive=previous&&frameId==*previous+1;
        previous=frameId;
        if(first||!(period>0)){
            // Initial GPU upload, lost focus and pause are not motion.
            display.reset();
            return 0.;
        }
        double step=period;
        if(consecutive&&display&&now>*display){
            double periods=std::round((now-*display)/period);
            if(periods>1)step=periods*period;
        }
        display=now;
        return step;
    }
};
inline std::atomic_bool reset{false};
inline std::atomic_uint telemetryEdges{0};
inline std::atomic_uint hairstyle{HairStyle::Classic};
inline std::atomic_uint density{2},resolution{0},gauge{Scalp::normalGauge};
inline std::atomic_int lengthMode{0};
inline std::atomic<float> browTravel[2]{},lidClosure{0};
inline std::atomic_bool wind{false},rain{false};
struct Glove {std::vector<V> vertices;std::vector<Triangle> triangles;};
inline Glove gloves[2];
template<class Vertices,class Indices,class Range>
void captureGlove(unsigned hand,const Vertices& vertices,const Indices& indices,const Range& part){
    auto& out=gloves[hand];out={};
    for(unsigned i=part.firstIndex;i<part.firstIndex+part.indexCount;i+=3){
        unsigned k=unsigned(out.vertices.size());
        for(unsigned j=0;j<3;j++){
            auto p=vertices[indices[i+j]].position;
            out.vertices.push_back({p.x,p.y,p.z});
        }
        out.triangles.push_back({k,k+1,k+2,3+hand});
    }
}
inline void partition(std::vector<Item>& items,size_t lo,size_t hi){
    if(hi-lo<=1)return;
    V mn=items[lo].center,mx=mn;
    for(size_t i=lo+1;i<hi;i++){
        V v=items[i].center;
        mn={std::min(mn.x,v.x),std::min(mn.y,v.y),std::min(mn.z,v.z)};
        mx={std::max(mx.x,v.x),std::max(mx.y,v.y),std::max(mx.z,v.z)};
    }
    V d=mx-mn;
    auto axis=d.x>=d.y&&d.x>=d.z?&V::x:d.y>=d.z?&V::y:&V::z;
    size_t mid=lo+std::bit_floor(hi-lo-1);
    std::nth_element(items.begin()+lo,items.begin()+mid,items.begin()+hi,
        [axis](const Item& a,const Item& b){return a.center.*axis<b.center.*axis;});
    partition(items,lo,mid);partition(items,mid,hi);
}
}
