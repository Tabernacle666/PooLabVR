#include "Mg2Catalog.h"
#include <meshoptimizer.h>
#include <cassert>
#define CLUSTERLOD_IMPLEMENTATION
#include "meshopt_clusterlod.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <functional>
#include <limits>
#include <stdexcept>
#include <utility>
#include <span>
#include <map>

namespace OASIS::MG2 {
namespace {
uint32_t U(size_t n){if(n>=Invalid)throw std::runtime_error("mg2 index overflow");return uint32_t(n);}
void Check(bool b,const char* why){if(!b)throw std::runtime_error(why);}
template<class T> void Bounds(T& out,const clodBounds& b){
    std::memcpy(out.center,b.center,sizeof(out.center));out.radius=b.radius;
}
void Build(Catalog& data,Mesh source,uint32_t species){
    Geometry geo;geo.species=species;
    std::copy_n(source.color.data(),4,geo.baseColor);
    geo.firstGroup=U(data.groups.size());geo.firstNode=U(data.nodes.size());
    std::vector<clodGroup> originalGroups;

    struct Terminal {int group,refined;std::vector<uint32_t> indices;};
    std::vector<Terminal> terminals;
    size_t levels=0;
    clodConfig config=clodDefaultConfigRT(128);
    config.partition_size=16;config.partition_sort=true;
    config.simplify_dilate_borders=false;
    config.simplify_preserve_folds=true;
    clodMesh mesh{};mesh.indices=source.indices.data();mesh.index_count=source.indices.size();
    if(!source.boundary.empty()){
        Check(source.boundary.size()==source.vertices.size(),"mg2 boundary size");
        mesh.vertex_lock=source.boundary.data();
    }
    mesh.vertex_count=source.vertices.size();mesh.vertex_positions=source.vertices.front().position;mesh.vertex_positions_stride=sizeof(Vertex);
    mesh.vertex_attributes=source.vertices.front().normal;mesh.vertex_attributes_stride=sizeof(Vertex);

    const float weights[]={.5f,.5f,.5f,1.f,1.f};
    mesh.attribute_weights=weights;mesh.attribute_count=5;mesh.attribute_protect_mask=(1u<<3)|(1u<<4);

    std::vector<std::array<float,5>> attributes(source.vertices.size());
    for(size_t i=0;i<source.vertices.size();++i){
        const auto& v=source.vertices[i];attributes[i]={v.normal[0],v.normal[1],v.normal[2],v.uv[0],v.uv[1]};
    }
    mesh.vertex_attributes=attributes.front().data();mesh.vertex_attributes_stride=sizeof(attributes.front());
    clodBuild(config,mesh,[&](clodGroup group,const clodCluster* clusters,size_t count)->int{
        Check(count!=0,"empty cluster group");
        if(group.simplified.error==std::numeric_limits<float>::max()&&count==1){
            const auto& c=clusters[0];
            for(const auto& t:terminals)if(t.refined==c.refined&&t.indices.size()==c.index_count&&
                std::equal(t.indices.begin(),t.indices.end(),c.indices))return t.group;
        }
        const int id=int(originalGroups.size());originalGroups.push_back(group);
        levels=std::max(levels,size_t(group.depth+1));
        Group g;Bounds(g,group.simplified);g.error=group.simplified.error;g.depth=uint32_t(group.depth);
        g.firstCluster=U(data.clusters.size());g.clusterCount=U(count);
        for(size_t i=0;i<count;++i){
            const auto& src=clusters[i];Cluster c;Bounds(c,src.bounds);
            c.group=geo.firstGroup+uint32_t(id);
            if(src.refined>=0){Check(src.refined<id,"cluster refinement order");c.refinedGroup=geo.firstGroup+uint32_t(src.refined);}
            c.firstVertex=U(data.vertices.size());c.firstIndex=U(data.indices.size());c.indexCount=U(src.index_count);
            std::vector<uint32_t> localVertices(src.index_count);
            std::vector<unsigned char> triangles(src.index_count);
            const auto unique=clodLocalIndices(localVertices.data(),triangles.data(),src.indices,src.index_count);
            Check(unique==src.vertex_count&&unique<=256,"cluster vertex limit");c.vertexCount=U(unique);
            for(size_t v=0;v<unique;++v){
                data.vertices.push_back(source.vertices.at(localVertices[v]));
            }
            for(auto v:triangles){Check(v<unique,"cluster local index");data.indices.push_back(v);}
            data.clusters.push_back(c);
            if(group.simplified.error==std::numeric_limits<float>::max())
                terminals.push_back({id,src.refined,std::vector<uint32_t>(src.indices,src.indices+src.index_count)});
        }
        data.groups.push_back(g);return id;
    });
    Check(!originalGroups.empty()&&levels,"cluster DAG empty");
    geo.groupCount=U(originalGroups.size());

    std::vector<clodNode> nodes(clodBuildHierarchyBound(originalGroups.size(),8,levels));
    const auto nodeCount=clodBuildHierarchy(nodes.data(),originalGroups.data(),originalGroups.size(),8,levels);
    geo.rootCount=U(levels);
    std::function<void(uint32_t)> emit=[&](uint32_t index){
        Check(index<nodeCount,"hierarchy index");
        const auto& n=nodes[index];Node out;Bounds(out,n.bounds);out.error=n.bounds.error;
        if(n.group>=0)out.group=geo.firstGroup+uint32_t(n.group);
        const auto id=U(data.nodes.size());data.nodes.push_back(out);
        if(n.group<0){data.nodes[id].firstChild=id+1;for(uint32_t i=0;i<n.child_count;++i)emit(n.child_offset+i);}
        data.nodes[id].escape=U(data.nodes.size());
    };
    for(uint32_t root=0;root<levels;++root)emit(root);
    geo.nodeCount=U(data.nodes.size())-geo.firstNode;

    float lo[3]{1e30f,1e30f,1e30f},hi[3]{-1e30f,-1e30f,-1e30f};
    for(uint32_t i=geo.firstGroup;i<geo.firstGroup+geo.groupCount;++i){
        const auto& g=data.groups[i];for(int d=0;d<3;++d){lo[d]=std::min(lo[d],g.center[d]-g.radius);hi[d]=std::max(hi[d],g.center[d]+g.radius);}
    }
    float extent2=0;for(int d=0;d<3;++d){geo.center[d]=(lo[d]+hi[d])*.5f;const float e=(hi[d]-lo[d])*.5f;extent2+=e*e;}
    geo.radius=std::sqrt(extent2);data.geometry.push_back(geo);
}

}
Catalog BuildCatalog(const SceneData& scene){
    Check(!scene.empty()&&scene.size()<=32,"MG2 model count");
    Catalog data;
    data.modelCount=U(scene.size());
    for(uint32_t i=0;i<scene.size();++i){
        Check(!scene[i].empty(),"Empty model");
        for(auto& part:scene[i]){
            Check(!part.vertices.empty()&&!part.indices.empty()&&part.indices.size()%3==0,"Invalid mesh");
            for(auto index:part.indices)Check(index<part.vertices.size(),"Invalid vertex index");
            Build(data,part,i);
        }
    }
    return data;
}
}
