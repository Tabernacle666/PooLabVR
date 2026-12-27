#pragma once
#include "BisonModel.h"
#include <bit>
#include <utility>
namespace OASIS::Lamar {
struct Part {
    unsigned model{};
    double radius{};
};
inline double Radius(Vec p){return std::sqrt(p.x*p.x+p.y*p.y+p.z*p.z);}
inline unsigned Bits(double x){return std::bit_cast<unsigned>(float(x));}
template<class Scene> Part RegisterMobile(Scene& scene,Model source,unsigned skin){
    Part part{unsigned(scene.mobileSources.size())};
    auto& donor=scene.mobileSources.emplace_back();
    donor.material=skin;
    donor.indices=std::move(source.indices);
    donor.vertices.reserve(source.vertices.size());
    for(const auto& v:source.vertices){
        const auto p=v.p,n=v.n;
        part.radius=std::max(part.radius,Radius(p));
        donor.vertices.push_back({{float(p.x),float(p.y),float(p.z)},
            {float(n.x),float(n.y),float(n.z)},{(float(v.color)+.5f)/16.f,.5f}});
    }
    return part;
}
struct Formation {unsigned first{};double radius{};};
// Two uint4 records per member. No vertex, triangle, meshlet or BLAS per formation.
template<class Table,size_t N> Formation FormationRecipe(Table& table,unsigned pattern,unsigned frame,
        const Part& coat,const Part (&legs)[N]){
    Formation out{unsigned(table.size())};
    for(unsigned k=0;k<block*block;++k){
        const auto a=Member(pattern,k);
        const double phase=Frac(double(frame)/N+a.phase);
        const auto& gait=legs[unsigned(phase*N+.5)%N];
        const double y=Bounce(phase)*a.scale;
        table.push_back({Bits(a.x),Bits(y),Bits(a.z),Bits(a.scale)});
        table.push_back({coat.model,gait.model,2u*(k/block*lanes+k%block),0u});
        out.radius=std::max({out.radius,Radius({a.x,y,a.z})+coat.radius*a.scale,
            Radius({a.x,0,a.z})+gait.radius*a.scale});
    }
    return out;
}
}
