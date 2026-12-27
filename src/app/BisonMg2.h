#pragma once
#include "BisonModel.h"
#include "../forest/RigidCuts.h"
#include <limits>
#include <utility>

namespace OASIS::Lamar {
struct Cut {
    unsigned mesh{},triangles{};
    double error{};
};
struct Part {
    std::vector<Cut> cuts;
    double radius{};
    const Cut& Select(double distance,double scale,double focal,double pixels)const{
        const double depth=std::max(0.,distance-radius*scale);
        for(const auto& c:cuts)
            if(!Mg2Refine(c.error*scale,depth,focal,pixels))return c;
        return cuts.back();
    }
};
inline double Radius(Vec p){return std::sqrt(p.x*p.x+p.y*p.y+p.z*p.z);}

// Retain only referenced vertices in each shared BLAS. The terminal mesh
// is temporary input for batching, never a second authored animal.
template<class Bake> Part CompilePart(const Model& source,Model& terminal,Bake bake){
    Part part;
    std::vector<Forest::Vertex> vertices;
    vertices.reserve(source.vertices.size());
    for(const auto& v:source.vertices){
        part.radius=std::max(part.radius,Radius(v.p));
        vertices.push_back({{float(v.p.x),float(v.p.y),float(v.p.z)},
            {float(v.n.x),float(v.n.y),float(v.n.z)},{(float(v.color)+.5f)/16.f,.5f}});
    }
    for(const auto& cut:Forest::BuildRigidCuts(std::move(vertices),source.indices)){
        // An equally accurate coarser cut always wins the same pixel test.
        if(!part.cuts.empty()&&cut.error>=part.cuts.back().error&&cut.error>0)continue;
        Model m;
        constexpr auto unused=std::numeric_limits<unsigned>::max();
        std::vector<unsigned> remap(source.vertices.size(),unused);
        m.indices.reserve(cut.indices.size());
        for(auto index:cut.indices){
            auto& local=remap.at(index);
            if(local==unused){
                local=unsigned(m.vertices.size());
                m.vertices.push_back(source.vertices[index]);
            }
            m.indices.push_back(local);
        }
        part.cuts.push_back({bake(m),unsigned(m.indices.size()/3),cut.error});
        if(part.cuts.size()==1)terminal=std::move(m);
    }
    return part;
}
inline void AppendPart(Model& out,const Model& part,Vec origin,double scale){
    const unsigned base=unsigned(out.vertices.size());
    for(auto v:part.vertices)out.vertices.push_back({origin+v.p*scale,v.n,v.color});
    for(auto i:part.indices)out.indices.push_back(base+i);
}
struct Formation {
    unsigned mesh{},triangles{};
    double radius{},error{};
    bool Fits(double distance,double focal,double pixels)const{
        return !Mg2Refine(error,std::max(0.,distance-radius),focal,pixels);
    }
};
}
