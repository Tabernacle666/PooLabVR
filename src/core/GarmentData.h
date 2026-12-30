#pragma once
#include "HairScene.h"
#include <numbers>
#include <map>

namespace OASIS::Hair02 {
struct Patch {float mass,k,damping;uint32_t part;};
inline std::vector<Patch> makePatches(const Layout& avatar){
    // Lump the unaccessorized body mass over rest surface area. An effective
    // circular punch has stiffness 2 E* r. Boyer et al. 2007, PMID 18003026:
    // midpoint effective modulus and ratio of midpoint damping to stiffness.
    constexpr double modulus=(13.2e3+33.4e3)/2,relaxation=(.08+.121)/(47.3+128.3);
    const auto& n=avatar.sizes;
    const unsigned base[]={0,n[0],n[0]+n[1]};
    std::vector<double> areas(n[0]+n[1]+n[2]);
    double total=0;
    for(auto& item:avatar.items){
        auto [a,b,c,part]=item.triangle;
        unsigned first=base[part];
        for(unsigned j:{a,b,c})areas[first+j]+=item.area/3;
        total+=item.area;
    }
    std::vector<Patch> patches;
    for(unsigned i=0;i<areas.size();i++){
        double k=2*modulus*std::sqrt(areas[i]/std::numbers::pi);
        patches.push_back({float(avatar.mass*areas[i]/total),float(k),float(k*relaxation),
                           unsigned(i>=base[1])+unsigned(i>=base[2])});
    }
    return patches;
}
inline std::vector<std::array<unsigned,4>> populations(const Scalp& scalp){
    std::vector<std::array<unsigned,4>> counts(scalp.guides.size());
    for(auto& r:scalp.roots)for(unsigned i=0;i<3;i++)
        counts[r.guide&0x1fffffff][i]+=(r.guide>>(29+i))&1;
    unsigned start=0;
    for(auto& c:counts){c[3]=start;start+=c[2];}
    return counts;
}
inline std::vector<Triangle> sortedFaces(std::vector<Item> items){
    partition(items,0,items.size());
    std::vector<Triangle> ids;
    for(auto& i:items)ids.push_back(i.triangle);
    return ids;
}
struct FabricData {
    // BVH order, material row order and draw order differ.
    struct Face {uint32_t id[3],draw;float rest[3];uint32_t row;};
    static_assert(sizeof(Face)==32);
    std::vector<Face> indices;
    std::vector<unsigned> adjacent;
    explicit FabricData(Outfit& o){
        using Key=std::array<uint32_t,3>;
        using Edge=std::array<uint32_t,2>;
        auto key=[](unsigned a,unsigned b,unsigned c){Key t{a,b,c};std::sort(t.begin(),t.end());return t;};
        auto edge=[](unsigned a,unsigned b){return Edge{std::min(a,b),std::max(a,b)};};
        std::map<Key,unsigned> lookup;
        std::map<Edge,float> rest;
        std::vector<unsigned> rowId(o.indices.size()/3);
        std::vector<Item> items;
        std::vector<std::vector<unsigned>> fan(o.vertices.size());
        auto start=[&](uint32_t i){auto p=o.vertices[i].start;return V{p[0],p[1],p[2]};};
        for(size_t i=0;i<o.indices.size();i+=3){
            auto p=o.indices.data()+i;
            lookup.emplace(key(p[0],p[1],p[2]),unsigned(i/3));
            items.push_back({{p[0],p[1],p[2],unsigned(i/3)},(start(p[0])+start(p[1])+start(p[2]))*(1./3)});
            for(unsigned k=0;k<3;k++){
                fan[p[k]].push_back(p[(k+1)%3]);
                fan[p[k]].push_back(p[(k+2)%3]);
                fan[p[k]].push_back(unsigned(i/3));
            }
        }
        for(unsigned part=0;part<2;part++){
            auto offset=part?o.split:0u;
            auto begin=o.batches[2*part],middle=o.batches[2*part+1];
            auto end=part?o.batches.back():o.batches[2]-1;
            for(unsigned i=o.batches[begin];i<o.batches[end];i++){
                auto& r=o.rows[i];
                unsigned a=offset+r.id[0],b=offset+r.id[1],c=offset+r.id[2];
                auto face=lookup.at(key(a,b,c));
                if(i>=o.batches[middle]){
                    // Spare hinge fields record both incident face IDs.
                    r.v[0]=float(face);
                    r.v[1]=float(lookup.at(key(a,b,offset+r.id[3])));
                    continue;
                }
                r.v[3]=float(face);rowId[face]=i;
                // Invert the two rest gradients. Across a seam, either
                // taut panel requests the same midpoint on both sides.
                float det=std::abs(r.u[1]*r.v[2]-r.u[2]*r.v[1]);
                if(!(det>0))throw std::runtime_error("Degenerate textile rest frame");
                for(unsigned j=0;j<3;j++){
                    float d=std::hypot(r.u[j],r.v[j])/det;
                    auto e=edge(offset+r.id[(j+1)%3],offset+r.id[(j+2)%3]);
                    auto [it,inserted]=rest.emplace(e,d);
                    if(!inserted)it->second=std::min(it->second,d);
                }
            }
        }
        for(auto t:sortedFaces(std::move(items))){
            indices.push_back({{t.a,t.b,t.c},t.part,
                {rest.at(edge(t.a,t.b)),rest.at(edge(t.b,t.c)),rest.at(edge(t.c,t.a))},rowId[t.part]});
        }
        adjacent.resize(fan.size()+1);
        for(size_t i=0;i<fan.size();i++){
            adjacent[i]=unsigned(adjacent.size());
            adjacent.insert(adjacent.end(),fan[i].begin(),fan[i].end());
        }
        adjacent[fan.size()]=unsigned(adjacent.size());
    }
};
}
