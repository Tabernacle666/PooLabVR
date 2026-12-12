// CLOD bake ported from Vulkan ForestBake.cpp at 7e27b9e300274116b3b1177e3d771f1d61212a89.
// The donor fork and the old architectural meshoptimizer example coexist.
// Isolate the donor's C symbols and C++ types to avoid conflicting definitions.
#include "ForestCatalog.h"
#include "GrassTufts.h"
#include <meshoptimizer.h>
#include <cassert>
#define clod oasisForest_clod
#define clodConfig oasisForest_clodConfig
#define clodMesh oasisForest_clodMesh
#define clodBounds oasisForest_clodBounds
#define clodCluster oasisForest_clodCluster
#define clodGroup oasisForest_clodGroup
#define clodNode oasisForest_clodNode
#define clodOutput oasisForest_clodOutput
#define clodDefaultConfig oasisForest_clodDefaultConfig
#define clodDefaultConfigRT oasisForest_clodDefaultConfigRT
#define clodBuild oasisForest_clodBuild
#define clodLocalIndices oasisForest_clodLocalIndices
#define clodBuildHierarchyBound oasisForest_clodBuildHierarchyBound
#define clodBuildHierarchy oasisForest_clodBuildHierarchy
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

namespace OASIS::Forest {
namespace {
uint32_t U(size_t n){if(n>=Invalid)throw std::runtime_error("forest index overflow");return uint32_t(n);}
void Check(bool b,const char* why){if(!b)throw std::runtime_error(why);}
struct Source {
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    float color[4]{1,1,1,1};float alphaCutoff=.5f;
    uint32_t material{},foliage{},alphaMask{},fixedUv{};
};
template<class T> void Bounds(T& out,const clodBounds& b){
    std::memcpy(out.center,b.center,sizeof(out.center));out.radius=b.radius;
}
void Build(Catalog& data,Source source,uint32_t species){
    Geometry geo;geo.species=species;geo.material=source.material;geo.foliage=source.foliage;
    std::memcpy(geo.baseColor,source.color,sizeof(geo.baseColor));geo.alphaMask=source.alphaMask;geo.alphaCutoff=source.alphaCutoff;
    geo.pad[0]=source.fixedUv;
    geo.firstGroup=U(data.groups.size());geo.firstNode=U(data.nodes.size());
    std::vector<clodGroup> originalGroups;
    // Keep terminal multi-cluster groups. The sample fork can append a duplicate
    // synthetic one-cluster root for its far-only shortcut; it must not be drawn
    // in addition to the real terminal group in a general DAG cut.
    struct Terminal {int group,refined;std::vector<uint32_t> indices;};
    std::vector<Terminal> terminals;
    size_t levels=0;
    clodConfig config=clodDefaultConfigRT(128);
    config.partition_size=16;config.partition_sort=true;
    config.simplify_dilate_borders=source.foliage!=0;
    config.simplify_preserve_folds=true;
    clodMesh mesh{};mesh.indices=source.indices.data();mesh.index_count=source.indices.size();
    mesh.vertex_count=source.vertices.size();mesh.vertex_positions=source.vertices.front().position;mesh.vertex_positions_stride=sizeof(Vertex);
    mesh.vertex_attributes=source.vertices.front().normal;mesh.vertex_attributes_stride=sizeof(Vertex);
    // Attributes are normal (3) and UV (2), adjacent in Vertex.
    const float weights[]={.5f,.5f,.5f,1.f,1.f};
    mesh.attribute_weights=weights;mesh.attribute_count=5;mesh.attribute_protect_mask=(1u<<3)|(1u<<4);
    // Use a separate tightly packed attribute array: meshoptimizer checks the
    // complete stride for protected seams, and position dilation mutates only position.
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
            for(size_t v=0;v<unique;++v)data.vertices.push_back(source.vertices.at(localVertices[v]));
            for(auto v:triangles){Check(v<unique,"cluster local index");data.indices.push_back(v);}
            data.clusters.push_back(c);
            if(group.simplified.error==std::numeric_limits<float>::max())
                terminals.push_back({id,src.refined,std::vector<uint32_t>(src.indices,src.indices+src.index_count)});
        }
        data.groups.push_back(g);return id;
    });
    Check(!originalGroups.empty()&&levels,"cluster DAG empty");
    geo.groupCount=U(originalGroups.size());
    // Roots are per DAG depth, as in meshoptimizer's hierarchy builder.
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
    // Overall conservative bounds across all original positions and dilated groups.
    float lo[3]{1e30f,1e30f,1e30f},hi[3]{-1e30f,-1e30f,-1e30f};
    for(uint32_t i=geo.firstGroup;i<geo.firstGroup+geo.groupCount;++i){
        const auto& g=data.groups[i];for(int d=0;d<3;++d){lo[d]=std::min(lo[d],g.center[d]-g.radius);hi[d]=std::max(hi[d],g.center[d]+g.radius);}
    }
    float extent2=0;for(int d=0;d<3;++d){geo.center[d]=(lo[d]+hi[d])*.5f;const float e=(hi[d]-lo[d])*.5f;extent2+=e*e;}
    geo.radius=std::sqrt(extent2);data.geometry.push_back(geo);
}

Source Extract(const SceneData& scene,uint32_t meshId,uint32_t materialId,bool foliage,bool fixedUv=false){
    const auto& range=scene.meshes.ranges.at(meshId);
    const auto& material=scene.materials.at(materialId);
    Check(range.vertexCount&&range.indexCount&&range.indexCount%3u==0u,"forest source empty or incomplete");
    Check(uint64_t(range.firstVertex)+range.vertexCount<=scene.meshes.vertices.size()&&
          uint64_t(range.firstIndex)+range.indexCount<=scene.meshes.indices.size(),"forest source range");
    Source source;
    source.material=materialId;source.foliage=uint32_t(foliage);source.fixedUv=uint32_t(fixedUv);
    source.alphaMask=uint32_t(material.alphaMode==1u);source.alphaCutoff=material.cutoff;
    source.color[0]=material.colorRoughness.x;source.color[1]=material.colorRoughness.y;
    source.color[2]=material.colorRoughness.z;source.color[3]=material.alpha;
    Check(material.alphaMode!=2u,"forest source unexpectedly blended");
    source.vertices.reserve(range.vertexCount);source.indices.reserve(range.indexCount);
    for(uint32_t j=0;j<range.vertexCount;++j){
        const auto& p=scene.meshes.vertices[range.firstVertex+j];
        // Canonical botanical meshes use UV0 only, confirmed in the producer.
        // Reject an incompatible source rather than silently lose an attribute.
        Check(p.uv1.x==0.f&&p.uv1.y==0.f,"forest source requires second UV channel");
        source.vertices.push_back({{p.position.x,p.position.y,p.position.z},
            {p.normal.x,p.normal.y,p.normal.z},{p.uv.x,p.uv.y}});
    }
    for(uint32_t j=0;j<range.indexCount;++j){
        const auto index=scene.meshes.indices[range.firstIndex+j];
        Check(index>=range.firstVertex&&index-range.firstVertex<range.vertexCount,"forest source index range");
        source.indices.push_back(index-range.firstVertex);
    }
    return source;
}
// Add an independent, resident CLAS palette for the real authored grass.
// It is not part of any ordinary shared CLOD cut. The same material/shading
// tables are used for these cluster IDs as for the original geometry.
void AddInteractiveGrass(Catalog& data,const SceneData& scene){
    if(scene.forestUnderstory.size()!=7)return;
    constexpr uint32_t V=35,I=150;
    const auto& source=scene.forestUnderstory[6];
    const auto mesh=Extract(scene,source.meshes[0],source.materials[0],false,true);
    Check(mesh.vertices.size()==Grass::TuftCount*V&&mesh.indices.size()==Grass::TuftCount*I,"interactive grass source layout");
    const uint32_t species=data.modelCount-1;
    Check(species==14,"interactive grass species");
    const auto base=std::find_if(data.geometry.begin(),data.geometry.end(),[&](const Geometry& g){return g.species==species;});
    Check(base!=data.geometry.end(),"interactive grass material");
    Geometry geo=*base;geo.pad[1]=1; // excluded from shared cuts, included in material and bounds
    geo.firstGroup=U(data.groups.size());geo.groupCount=0;
    geo.firstNode=U(data.nodes.size());geo.nodeCount=geo.rootCount=0;
    data.grassInteractiveFirst=U(data.clusters.size());
    const uint32_t firstV=U(data.vertices.size()),firstI=U(data.indices.size());
    const auto order=Grass::SpatialOrder();
    // A group is only a residency/build batch. Independent CLAS are never
    // fused by the group. All five states remain address-stable.
    constexpr unsigned GroupSize=128;
    auto cluster=[&](std::span<const uint16_t> tufts,unsigned state){
        if(data.groups.size()==geo.firstGroup||data.groups.back().clusterCount==GroupSize){
            Group g{};g.firstCluster=U(data.clusters.size());g.error=std::numeric_limits<float>::max();
            data.groups.push_back(g);
        }
        Cluster c{};c.group=U(data.groups.size()-1);c.firstVertex=U(data.vertices.size());c.firstIndex=U(data.indices.size());
        for(auto tuft:tufts){
            const uint32_t start=uint32_t(tuft)*V,offset=c.vertexCount;
            for(unsigned b=0;b<5;++b){
                // Rotate about each blade's own root, not the cell or tuft centroid.
                const auto& a=mesh.vertices[start+b*7].position;
                const auto& d=mesh.vertices[start+b*7+1].position;
                const float rootX=(a[0]+d[0])*.5f,rootY=(a[1]+d[1])*.5f,rootZ=(a[2]+d[2])*.5f;
                const float dx=state==1?1.f:state==2?-1.f:0.f;
                const float dz=state==3?1.f:state==4?-1.f:0.f;
                float angle=state?1.2217304764f:0.f; // 70 degrees, constrained by actual blade shape
                if(state)for(unsigned j=3;j<7;++j){
                    const auto& p=mesh.vertices[start+b*7+j].position;
                    const float along=(p[0]-rootX)*dx+(p[2]-rootZ)*dz;
                    if(along>0.f)angle=std::min(angle,std::max(0.f,std::atan2(p[1]-rootY,along)-.035f));
                }
                const float sn=std::sin(angle),cs=std::cos(angle);
                for(unsigned j=0;j<7;++j){
                    Vertex v=mesh.vertices[start+b*7+j];
                    if(state){
                        auto rotate=[&](float* p,float x,float y,float z){
                            const float along=x*dx+z*dz;
                            const float delta=along*(cs-1.f)+y*sn;
                            p[0]=x+dx*delta;p[1]=y*cs-along*sn;p[2]=z+dz*delta;
                        };
                        rotate(v.position,v.position[0]-rootX,v.position[1]-rootY,v.position[2]-rootZ);
                        v.position[0]+=rootX;v.position[1]+=rootY;v.position[2]+=rootZ;
                        rotate(v.normal,v.normal[0],v.normal[1],v.normal[2]);
                    }
                    data.vertices.push_back(v);
                }
            }
            for(unsigned j=0;j<I;++j){
                const uint32_t index=mesh.indices[uint32_t(tuft)*I+j];
                Check(index>=start&&index-start<V,"interactive grass triangle crosses tuft");
                data.indices.push_back(offset+index-start);
            }
            c.vertexCount+=V;c.indexCount+=I;
        }
        // Conservative cluster sphere, also used by the common hit shader.
        float lo[3]{1e30f,1e30f,1e30f},hi[3]{-1e30f,-1e30f,-1e30f};
        for(uint32_t j=0;j<c.vertexCount;++j)for(unsigned d=0;d<3;++d){
            const float x=data.vertices[c.firstVertex+j].position[d];lo[d]=std::min(lo[d],x);hi[d]=std::max(hi[d],x);
        }
        float radius2=0;for(unsigned d=0;d<3;++d){c.center[d]=(lo[d]+hi[d])*.5f;const float e=(hi[d]-lo[d])*.5f;radius2+=e*e;}
        c.radius=std::sqrt(radius2);
        data.clusters.push_back(c);auto& g=data.groups.back();++g.clusterCount;
        // The group is a build batch; conservative sphere over the entire stand.
        g.center[0]=0;g.center[1]=0;g.center[2]=0;g.radius=10.f;
    };
    for(unsigned i=0;i<Grass::AggregateCount;++i)cluster(std::span<const uint16_t>(order).subspan(i*Grass::Aggregate,Grass::Aggregate),0);
    for(uint16_t i=0;i<Grass::TuftCount;++i)for(unsigned s=0;s<Grass::States;++s)cluster(std::span<const uint16_t>(&i,1),s);
    geo.groupCount=U(data.groups.size())-geo.firstGroup;
    geo.center[0]=geo.center[1]=geo.center[2]=0;geo.radius=10.f;
    data.geometry.push_back(geo);data.sourceMeshes.push_back(source.meshes[0]);
    data.grassInteractiveVertices=U(data.vertices.size())-firstV;
    data.grassInteractiveIndices=U(data.indices.size())-firstI;
}
}
Catalog BuildCatalog(const SceneData& scene){
    Catalog data;
    data.modelCount=U(scene.canopy.assemblies.size());
    Check(data.modelCount!=0,"forest source has no canopy assemblies");
    for(uint32_t model=0;model<data.modelCount;++model){
        const auto& assembly=scene.canopy.assemblies[model];
        for(uint32_t part=0;part<2u;++part){
            data.sourceMeshes.push_back(assembly.meshes[part]);
            Build(data,Extract(scene,assembly.meshes[part],assembly.materials[part],part==1u),model);
        }
    }
    const uint32_t treeModels=data.modelCount;
    for(uint32_t i=0;i<scene.forestUnderstory.size();++i){
        const auto& source=scene.forestUnderstory[i];
        Check(source.meshes[0]!=Invalid,"understory source empty");
        for(unsigned part=0;part<source.meshes.size();++part){
            if(source.meshes[part]==Invalid)continue;
            data.sourceMeshes.push_back(source.meshes[part]);
            Build(data,Extract(scene,source.meshes[part],source.materials[part],false,true),treeModels+i);
        }
    }
    data.modelCount=U(size_t(treeModels)+scene.forestUnderstory.size());
    AddInteractiveGrass(data,scene);
    Check(!data.groups.empty()&&!data.clusters.empty()&&data.geometry.size()==data.sourceMeshes.size(),"forest catalogue incomplete");
    return data;
}
}
