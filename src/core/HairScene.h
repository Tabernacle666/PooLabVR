#pragma once
#include "HairScalp.h"
#include "Wardrobe.h"
#include <atomic>
#include <bit>
#include <memory>
#include <map>
#include <optional>
namespace OASIS::Hair02 {
struct Triangle { uint32_t a,b,c,part; };
struct Item { Triangle triangle; V center; double area{}; };
struct Region { uint32_t mesh=0,variants=0,samples=0; };
struct Layout {
    float mass{};
    std::vector<Item> items;
    // Skinning channel 23 supplies the moving tissue, in bind coordinates.
    struct Site {unsigned vertex;float x,weight;};
    std::array<std::vector<Site>,3> chest;
    float chestOmega{};
    Region body[3]{};
    std::array<unsigned,3> sizes{};
    Wardrobe wardrobe;
    std::vector<uint8_t> distalArm;
    float bustScale=1,strapScale=1;
    // The surface and control mesh have distinct sewing grids.
    struct Placement {std::vector<PatternVertex> surface,grid;};
    std::array<Placement,topCount> mould18,legOpening;
    // Bind positions on the two cut borders are exact copies after decoding.
    // Keep the original local IDs for skinning, mass integration and dressing.
    using SkinIndex=std::map<std::array<double,3>,unsigned>;
    std::array<std::vector<unsigned>,3> physical;
    std::vector<Item> collisionItems()const{
        auto result=items;
        for(auto& item:result){
            auto& t=item.triangle;
            const auto& ids=physical[t.part];
            // The BVH uses a single skin in the existing flat body buffer.
            // bases[0] is zero. Shared corners now agree across both cuts.
            // Channel 1 of the compact BVH marks an exterior forearm or
            // hand. Both skin channels index the same welded vertex array.
            bool arm=!t.part&&(distalArm[t.a]||distalArm[t.b]||distalArm[t.c]);
            t={ids[t.a],ids[t.b],ids[t.c],uint32_t(arm)};
        }
        return result;
    }
    void add(SkinIndex& skin,uint32_t part,const std::vector<V>& points,const std::vector<uint16_t>& indices){
        sizes[part]=unsigned(points.size());
        auto& ids=physical[part];
        ids.reserve(points.size());
        unsigned base=0;
        for(unsigned i=0;i<part;++i)base+=sizes[i];
        for(const auto& p:points){
            const std::array<double,3> key{p.x,p.y,p.z};
            ids.push_back(skin.try_emplace(key,base+unsigned(ids.size())).first->second);
        }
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
// Body animation and GPU preparation each consume a frame at most once.
// The first sample establishes the pose. Missing frames incur no time debt.
struct FrameClock {
    std::optional<uint64_t> previous;
    double advance(uint64_t frameId,double stepSeconds){
        const bool advancePose=previous&&*previous!=frameId;
        previous=frameId;
        return advancePose?stepSeconds:0.;
    }
};
inline std::atomic_bool reset{false};
inline std::atomic_uint telemetryEdges{0};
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
