#include "NativeTrees.h"
#include "../core/OasisMetric.h"
#include "../app/OrganicTreeVariants.h"
#include <cmath>
#include <algorithm>
#ifdef _WIN32
#include "../core/Assets.h"
#else
// Header with PODs and vector arithmetic only, for the portable geometry test.
#include "TestCanopyTypes.h"
#endif
namespace OASIS {
namespace {
#include "../app/OrganicForestGeometry.inl"
}
}
namespace Relief {
TreeModel nativeBroadleaf(unsigned model){
    using namespace OASIS;
    constexpr uint32_t variants[]={0u,BushyBroadleafVariant,YoungTreeVariant,VeteranBroadleafVariant};
    CanopyLibrary library;
    auto assembly=MakeVariant(library,2,variants[model]);
    auto source=CookAssembly(DetailedWoodSource(library),assembly);
    TreeModel result;
    auto add=[&](const Triangles& geometry,bool leaves){
        uint32_t start=uint32_t(result.positions.size());
        for(auto& v:geometry.vertices){
            auto p=v.position;
            result.positions.push_back({p.x,p.y,p.z});
            result.height=std::max(result.height,p.y);
            result.radius=std::max(result.radius,std::hypot(p.x,p.z));
        }
        for(auto i:geometry.indices)result.indices.push_back(start+i);
        auto pack=[](float x){return uint32_t(std::lround((std::clamp(x,-1.f,1.f)+1.f)*511.5f));};
        for(size_t i=0;i<geometry.indices.size();i+=3){
            auto v=[&](int k){return geometry.vertices[geometry.indices[i+k]].normal;};
            auto n=Unit(Add(v(0),Add(v(1),v(2))));
            result.normals.push_back(pack(n.x)|(pack(n.y)<<10)|(pack(n.z)<<20)|(uint32_t(leaves)<<30));
        }
    };
    add(source.bark,false);
    result.woodTriangles=uint32_t(result.normals.size());
    add(source.foliage,true);
    return result;
}
}
