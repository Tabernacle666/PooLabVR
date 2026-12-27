#pragma once
#include "BisonModel.h"
#include "../forest/RigidCuts.h"
#include <bit>
#include <utility>

namespace OASIS::Lamar {
struct Part {
    unsigned first{},reference{},triangles{},count{};
    double radius{};
};
inline double Radius(Vec p){return std::sqrt(p.x*p.x+p.y*p.y+p.z*p.z);}
inline unsigned Bits(double x){return std::bit_cast<unsigned>(float(x));}

// Only indices differ between cuts. All cuts address the same source vertices.
// The GPU walks coarse to fine until the projected error fits both eyes.
template<class Table,class Bake> Part CompilePart(const Model& source,Table& table,Bake bake){
    Part part;
    part.first=unsigned(table.size());
    std::vector<Forest::Vertex> vertices;
    vertices.reserve(source.vertices.size());
    for(const auto& v:source.vertices){
        part.radius=std::max(part.radius,Radius(v.p));
        vertices.push_back({{float(v.p.x),float(v.p.y),float(v.p.z)},
            {float(v.n.x),float(v.n.y),float(v.n.z)},{(float(v.color)+.5f)/16.f,.5f}});
    }
    auto cuts=Forest::BuildRigidCuts(std::move(vertices),source.indices);
    float previous=0;
    for(const auto& cut:cuts){
        if(&cut!=&cuts.back()&&(cut.error==0||(part.count&&cut.error>=previous)))continue;
        previous=cut.error;
        part.reference=bake(cut.indices);
        part.triangles=unsigned(cut.indices.size()/3);
        ++part.count;
        table.push_back({part.reference,Bits(cut.error),Bits(part.radius),part.triangles});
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
        table.push_back({coat.first,gait.first,2u*(k/block*lanes+k%block),0u});
        out.radius=std::max({out.radius,Radius({a.x,y,a.z})+coat.radius*a.scale,
            Radius({a.x,0,a.z})+gait.radius*a.scale});
    }
    return out;
}
}
