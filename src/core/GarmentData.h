#pragma once
#include "HairScene.h"
#include <numbers>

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
inline std::vector<std::array<unsigned,3>> populations(const Scalp& scalp){
    std::vector<std::array<unsigned,3>> counts(scalp.guides.size());
    for(auto& r:scalp.roots)for(unsigned i=0;i<3;i++)
        counts[r.guide&0x1fffffff][i]+=(r.guide>>(29+i))&1;
    return counts;
}
inline std::vector<Triangle> sortedFaces(std::vector<Item> items){
    partition(items,0,items.size());
    std::vector<Triangle> ids;
    for(auto& i:items)ids.push_back(i.triangle);
    return ids;
}
struct FabricData {
    std::vector<Triangle> indices;
    std::vector<unsigned> adjacent;
    explicit FabricData(const Outfit& o){
        std::vector<Item> items;
        std::vector<std::vector<unsigned>> fan(o.vertices.size());
        auto start=[&](uint32_t i){auto p=o.vertices[i].start;return V{p[0],p[1],p[2]};};
        for(size_t i=0;i<o.indices.size();i+=3){
            auto p=o.indices.data()+i;
            items.push_back({{p[0],p[1],p[2],5},(start(p[0])+start(p[1])+start(p[2]))*(1./3)});
            for(unsigned k=0;k<3;k++){
                fan[p[k]].push_back(p[(k+1)%3]);
                fan[p[k]].push_back(p[(k+2)%3]);
            }
        }
        indices=sortedFaces(std::move(items));
        adjacent.resize(fan.size()+1);
        for(size_t i=0;i<fan.size();i++){
            adjacent[i]=unsigned(adjacent.size());
            adjacent.insert(adjacent.end(),fan[i].begin(),fan[i].end());
        }
        adjacent[fan.size()]=unsigned(adjacent.size());
    }
};
}
