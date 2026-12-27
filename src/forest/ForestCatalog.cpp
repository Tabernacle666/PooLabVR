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
#include <map>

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
void Build(Catalog& data,Source source,uint32_t species,bool interactive=false){
    Geometry geo;geo.species=species;geo.material=source.material;geo.foliage=source.foliage;
    std::memcpy(geo.baseColor,source.color,sizeof(geo.baseColor));geo.alphaMask=source.alphaMask;geo.alphaCutoff=source.alphaCutoff;
    geo.pad[0]=source.fixedUv;
    geo.firstGroup=U(data.groups.size());geo.firstNode=U(data.nodes.size());
    if(interactive){
        Check(data.grassSourceFirst==Invalid,"duplicate interactive grass source");
        data.grassSourceFirst=U(data.clusters.size());data.grassSourceFirstGroup=geo.firstGroup;
        data.grassSourceFirstVertex=U(data.vertices.size());
    }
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
            for(size_t v=0;v<unique;++v){
                data.vertices.push_back(source.vertices.at(localVertices[v]));
                if(interactive)data.grassProvenance.push_back(localVertices[v]);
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
    if(interactive)data.grassSourceGroupCount=geo.groupCount;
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
// Prebuild state alternatives from the original meshoptimizer DAG.
// Untouched clusters reference the original CLAS. Touched clusters are
// replaced by disjoint triangle fragments; exact recipes share CLAS.
void AddInteractiveGrass(Catalog& data,const SceneData& scene){
    if(scene.forestUnderstory.size()!=7)return;
    constexpr uint32_t V=35,I=150;
    const auto& source=scene.forestUnderstory[6];
    const auto mesh=Extract(scene,source.meshes[0],source.materials[0],false,true);
    Check(mesh.vertices.size()==Grass::TuftCount*V&&mesh.indices.size()==Grass::TuftCount*I,"interactive grass source layout");
    Check(data.grassSourceFirst!=Invalid&&data.grassSourceGroupCount,"interactive grass provenance missing");
    const uint32_t species=data.modelCount-1;
    Check(species==14,"interactive grass species");
    const auto base=std::find_if(data.geometry.begin(),data.geometry.end(),[&](const Geometry& g){return g.species==species;});
    Check(base!=data.geometry.end(),"interactive grass material");
    Geometry geo=*base;geo.pad[1]=1;
    geo.firstGroup=U(data.groups.size());geo.groupCount=0;
    geo.firstNode=U(data.nodes.size());geo.nodeCount=geo.rootCount=0;
    const uint32_t sourceEnd=U(data.clusters.size());
    data.grassInteractiveFirst=sourceEnd;
    const uint32_t firstV=U(data.vertices.size()),firstI=U(data.indices.size());
    data.grassTuftPoseDisplacement.resize(Grass::TuftCount);
    std::array<std::vector<Vertex>,Grass::States> poses;
    poses[0]=mesh.vertices;
    for(unsigned state=1;state<Grass::States;++state){
        auto& pose=poses[state];pose=mesh.vertices;
        const auto axis=Grass::Axes[state];const float dx=axis.x,dz=axis.z;
        for(uint32_t start=0;start<mesh.vertices.size();start+=7){
            const auto& a=mesh.vertices[start].position;const auto& d=mesh.vertices[start+1].position;
            const float rx=(a[0]+d[0])*.5f,ry=(a[1]+d[1])*.5f,rz=(a[2]+d[2])*.5f;
            // Use the authored blade's own geometry to find the maximum
            // lean above the ground, not a fixed 70-degree pitch.
            float angle=3.1415926536f;
            for(unsigned j=3;j<7;++j){
                const auto& p=mesh.vertices[start+j].position;
                const float along=(p[0]-rx)*dx+(p[2]-rz)*dz;
                angle=std::min(angle,std::max(0.f,std::atan2(p[1]-ry,along)-.035f));
            }
            const float sn=std::sin(angle),cs=std::cos(angle);
            const auto rotate=[&](float* p,float x,float y,float z){
                const float along=x*dx+z*dz,delta=along*(cs-1.f)+y*sn;
                p[0]=x+dx*delta;p[1]=y*cs-along*sn;p[2]=z+dz*delta;
            };
            for(unsigned j=0;j<7;++j){
                auto& v=pose[start+j];
                rotate(v.position,v.position[0]-rx,v.position[1]-ry,v.position[2]-rz);
                v.position[0]+=rx;v.position[1]+=ry;v.position[2]+=rz;
                rotate(v.normal,v.normal[0],v.normal[1],v.normal[2]);
                const auto& original=mesh.vertices[start+j].position;
                const float ex=v.position[0]-original[0],ey=v.position[1]-original[1],ez=v.position[2]-original[2];
                auto& envelope=data.grassTuftPoseDisplacement[(start+j)/V][state];
                envelope=std::max(envelope,std::sqrt(ex*ex+ey*ey+ez*ez));
            }
        }
    }
    // Preserve affected owners through the original refinement ancestry.
    data.grassTuftGroups.resize(Grass::TuftCount);
    std::vector<std::vector<uint16_t>> ownersByGroup(data.grassSourceGroupCount);
    for(uint32_t g=data.grassSourceFirstGroup;g<data.grassSourceFirstGroup+data.grassSourceGroupCount;++g){
        const auto& group=data.groups[g];auto& owners=ownersByGroup[g-data.grassSourceFirstGroup];
        for(uint32_t j=0;j<group.clusterCount;++j){
            const auto& c=data.clusters[group.firstCluster+j];
            for(uint32_t v=0;v<c.vertexCount;++v)
                owners.push_back(uint16_t(data.grassProvenance.at(c.firstVertex+v-data.grassSourceFirstVertex)/V));
            if(c.refinedGroup!=Invalid){
                Check(c.refinedGroup>=data.grassSourceFirstGroup&&c.refinedGroup<g,"grass ancestry order");
                const auto& child=ownersByGroup[c.refinedGroup-data.grassSourceFirstGroup];
                owners.insert(owners.end(),child.begin(),child.end());
            }
        }
        std::sort(owners.begin(),owners.end());owners.erase(std::unique(owners.begin(),owners.end()),owners.end());
        for(auto owner:owners)data.grassTuftGroups.at(owner).push_back(g-data.grassSourceFirstGroup);
    }
    constexpr unsigned GroupSize=128;
    std::map<std::vector<uint32_t>,uint32_t> cache;
    uint32_t origin=Invalid;
    const auto emit=[&](const std::vector<uint32_t>& triangles,const Grass::CutFragment& fragment,unsigned code){
        Check(origin!=Invalid,"grass fragment origin");
        std::array<unsigned,3> states{};
        for(unsigned j=0;j<fragment.count;++j){states[j]=code%Grass::States;code/=Grass::States;}
        std::vector<uint32_t> key;key.reserve(triangles.size());
        for(auto v:triangles){
            const uint16_t owner=uint16_t(v/V);
            unsigned j=0;while(j<fragment.count&&fragment.owners[j]!=owner)++j;
            Check(j<fragment.count,"interactive grass fragment owner");
            key.push_back(v*Grass::States+states[j]);
        }
        if(const auto it=cache.find(key);it!=cache.end())return it->second;
        if(data.grassAuxiliaryOrigins.empty()||data.grassAuxiliaryOrigins.back()!=origin||data.groups.back().clusterCount==GroupSize){
            Group g{};g.firstCluster=U(data.clusters.size());
            g.depth=data.groups[origin].depth;g.error=data.groups[origin].error;
            data.groups.push_back(g);data.grassAuxiliaryOrigins.push_back(origin);
        }
        Cluster c{};c.group=U(data.groups.size()-1);c.firstVertex=U(data.vertices.size());c.firstIndex=U(data.indices.size());
        c.pad[0]=origin+1; // original group for the ordinary ray-hit feedback
        std::vector<uint32_t> local;
        for(auto k:key){
            auto it=std::find(local.begin(),local.end(),k);
            if(it==local.end()){local.push_back(k);data.vertices.push_back(poses[k%Grass::States][k/Grass::States]);data.indices.push_back(U(local.size()-1));}
            else data.indices.push_back(U(size_t(it-local.begin())));
        }
        c.vertexCount=U(local.size());c.indexCount=U(key.size());
        Check(c.vertexCount&&c.vertexCount<=256&&c.indexCount/3<=256,"interactive grass CLAS dimensions");
        float lo[3]{1e30f,1e30f,1e30f},hi[3]{-1e30f,-1e30f,-1e30f};
        for(uint32_t j=0;j<c.vertexCount;++j)for(unsigned d=0;d<3;++d){
            const float x=data.vertices[c.firstVertex+j].position[d];lo[d]=std::min(lo[d],x);hi[d]=std::max(hi[d],x);
        }
        float radius2=0;for(unsigned d=0;d<3;++d){c.center[d]=(lo[d]+hi[d])*.5f;const float e=(hi[d]-lo[d])*.5f;radius2+=e*e;}
        c.radius=std::sqrt(radius2);
        const uint32_t id=U(data.clusters.size());data.clusters.push_back(c);
        auto& g=data.groups.back();++g.clusterCount;
        g.radius=std::max(g.radius,std::sqrt(c.center[0]*c.center[0]+c.center[1]*c.center[1]+c.center[2]*c.center[2])+c.radius);
        cache.emplace(std::move(key),id);return id;
    };
    data.grassRecipes.reserve(sourceEnd-data.grassSourceFirst);
    for(uint32_t id=data.grassSourceFirst;id<sourceEnd;++id){
        const auto c=data.clusters[id];
        // Share exact recipes within a DAG group, keeping an unambiguous
        // source group for residency dependency and hit feedback.
        if(origin!=c.group){cache.clear();origin=c.group;}
        Grass::CutCluster recipe;recipe.upright=id;
        using Owners=std::array<uint16_t,3>;
        std::map<Owners,std::vector<std::array<uint32_t,3>>> fragments;
        for(uint32_t j=0;j<c.indexCount;j+=3){
            std::array<uint32_t,3> tri{};Owners owners{};
            for(unsigned k=0;k<3;++k){
                const auto local=data.indices[c.firstIndex+j+k];
                Check(local<c.vertexCount,"interactive grass local index");
                const auto vertex=c.firstVertex+local;
                Check(vertex>=data.grassSourceFirstVertex,"interactive grass vertex range");
                tri[k]=data.grassProvenance.at(vertex-data.grassSourceFirstVertex);
                owners[k]=uint16_t(tri[k]/V);
            }
            std::sort(owners.begin(),owners.end());
            const auto last=std::unique(owners.begin(),owners.end());
            std::fill(last,owners.end(),UINT16_MAX);
            std::rotate(tri.begin(),std::min_element(tri.begin(),tri.end()),tri.end());
            fragments[owners].push_back(tri);
        }
        for(auto& [owners,triangles]:fragments){
            Grass::CutFragment fragment;fragment.owners=owners;
            while(fragment.count<3&&owners[fragment.count]!=UINT16_MAX)++fragment.count;
            unsigned combinations=1;for(unsigned j=0;j<fragment.count;++j)combinations*=Grass::States;
            std::sort(triangles.begin(),triangles.end());
            std::vector<uint32_t> flat;flat.reserve(triangles.size()*3);
            for(const auto& t:triangles)flat.insert(flat.end(),t.begin(),t.end());
            fragment.variants.reserve(combinations);
            for(unsigned code=0;code<combinations;++code){
                if(code==0&&fragments.size()==1)fragment.variants.push_back(id);
                else fragment.variants.push_back(emit(flat,fragment,code));
            }
            recipe.fragments.push_back(std::move(fragment));
        }
        data.grassRecipes.push_back(std::move(recipe));
    }
    Check(!data.grassRecipes.empty()&&data.groups.size()>geo.firstGroup,"grass CLOD palette empty");
    geo.groupCount=U(data.groups.size())-geo.firstGroup;
    geo.center[0]=geo.center[1]=geo.center[2]=0;geo.radius=0;
    for(uint32_t g=geo.firstGroup;g<data.groups.size();++g)geo.radius=std::max(geo.radius,data.groups[g].radius);
    data.geometry.push_back(geo);data.sourceMeshes.push_back(source.meshes[0]);
    data.grassInteractiveVertices=U(data.vertices.size())-firstV;
    data.grassInteractiveIndices=U(data.indices.size())-firstI;
    std::vector<uint32_t>().swap(data.grassProvenance);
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
    data.plantModels=U(size_t(treeModels)+scene.forestUnderstory.size());
    // Keep grass as the last source before its auxiliary groups. Mobile
    // species follow the plant IDs even though their geometry precedes grass.
    const auto firstMobileGroup=U(data.groups.size());
    for(uint32_t i=0;i<scene.mobileSources.size();++i){
        const auto& donor=scene.mobileSources[i];
        Check(!donor.vertices.empty()&&!donor.indices.empty()&&donor.indices.size()%3==0,
              "empty mobile geometry");
        Source source;source.material=donor.material;source.fixedUv=1;
        source.vertices.reserve(donor.vertices.size());
        for(const auto& v:donor.vertices)
            source.vertices.push_back({{v.position.x,v.position.y,v.position.z},
                {v.normal.x,v.normal.y,v.normal.z},{v.uv.x,v.uv.y}});
        source.indices=donor.indices;
        for(auto index:source.indices)Check(index<source.vertices.size(),"mobile vertex range");
        data.sourceMeshes.push_back(Invalid);
        Build(data,std::move(source),data.plantModels+i);
    }
    data.mobileGroups=U(data.groups.size())-firstMobileGroup;
    for(uint32_t i=0;i<scene.forestUnderstory.size();++i){
        const auto& source=scene.forestUnderstory[i];
        Check(source.meshes[0]!=Invalid,"understory source empty");
        for(unsigned part=0;part<source.meshes.size();++part){
            if(source.meshes[part]==Invalid)continue;
            data.sourceMeshes.push_back(source.meshes[part]);
            Build(data,Extract(scene,source.meshes[part],source.materials[part],false,true),treeModels+i,i==6u&&part==0u);
        }
    }
    data.modelCount=U(size_t(treeModels)+scene.forestUnderstory.size());
    AddInteractiveGrass(data,scene);
    data.modelCount+=U(scene.mobileSources.size());
    Check(!data.groups.empty()&&!data.clusters.empty()&&data.geometry.size()==data.sourceMeshes.size(),"forest catalogue incomplete");
    return data;
}
}
