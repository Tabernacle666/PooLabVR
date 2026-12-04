#include "Mg2Pages.h"
#include "Mg2Canopy.h"
#include <meshoptimizer.h>
#include <unordered_map>
#include <unordered_set>
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstddef>
#include <cstring>
#include <limits>
#include <map>
#include <stdexcept>
#define CLUSTERLOD_IMPLEMENTATION
#include <clusterlod.h>

namespace OASIS {
void DiagnosticLine(const char*) noexcept;
Mg2Pages::Mg2Pages(const SceneData& asset){
    std::vector<Mg2ForestPart> parts;
    for(const auto& object:asset.objects)
        if(!(object.flags&(DynamicObject|DeformedObject)))parts.push_back({object.mesh,object.material});
    Bake(asset,parts);
}

Mg2Pages::Mg2Pages(const SceneData& asset,std::span<const Mg2ForestPart> parts){Bake(asset,parts);}

void Mg2Pages::Bake(const SceneData& asset,std::span<const Mg2ForestPart> parts){
    // NVIDIA RTXMG Cluster LOD defaults to 128 triangles / 128 vertices.
    // The earlier 64/64 pilot doubled the number of small groups, increasing
    // traversal, rebuild and upload overhead without improving scene content.
    // RTXMG Cluster LOD bake defaults: 128/128, 32 clusters per group,
    // normal and texcoord weights 0.5. Use the RT spatial partitioner.
    constexpr uint32_t MaxTriangles=128,MaxVertices=128,GroupSize=32;
    auto baseConfig=clodDefaultConfigRT(MaxTriangles);
    baseConfig.max_vertices=MaxVertices;
    baseConfig.partition_size=GroupSize;
    // Keep the library's conservative error propagation and permissive
    // simplification with protected UV seams. Do not change source positions:
    // border dilation mutates the input and is not a generic surface policy.
    baseConfig.simplify_error_clamped=true;
    baseConfig.simplify_permissive=true;
    baseConfig.simplify_dilate_borders=false;
    struct BakeStats {
        uint64_t meshes{},sourceTriangles{},groups{},clusters{},hierarchyTriangles{},
            finestTriangles{},rootGroups{},rootTriangles{},foldMeshes{};
        unsigned maxDepth{};
    };
    std::array<BakeStats,2> stats{}; // opaque, alpha-tested; authored cuts excluded
    static_assert(offsetof(Vertex,normal)==12&&offsetof(Vertex,uv)==24&&offsetof(Vertex,uv1)==32);
    const auto& mesh=asset.meshes;
    uint32_t nextCluster=0;
    std::unordered_set<uint32_t> botanicalMeshes;
    // A10: base-level alpha-tested area of the canonical botanical atlas.
    // Cache by material; no texture read or additional work per XR frame.
    std::unordered_map<uint32_t,float> botanicalAlphaCoverage;
    const auto alphaCoverage=[&](uint32_t material){
        if(auto it=botanicalAlphaCoverage.find(material);it!=botanicalAlphaCoverage.end())
            return it->second;
        const auto& s=asset.materials.at(material);
        float coverage=1.f; // conservative support if atlas format is not recognized
        if(s.albedo<asset.textures.size()){
            const auto& t=asset.textures[s.albedo];
            const uint64_t texels=uint64_t(t.width)*t.height;
            if((t.format==DXGI_FORMAT_R8G8B8A8_UNORM_SRGB||t.format==DXGI_FORMAT_R8G8B8A8_UNORM)&&
               texels&&!t.offsets.empty()&&t.offsets[0]<=t.bytes.size()&&
               texels<=(t.bytes.size()-t.offsets[0])/4u){
                uint64_t passed=0;
                const size_t offset=size_t(t.offsets[0]);
                for(size_t i=0;i<size_t(texels);++i){
                    const float alpha=float(std::to_integer<unsigned char>(t.bytes[offset+4u*i+3u]))/255.f;
                    passed+=uint64_t(alpha*s.alpha>=s.cutoff);
                }
                coverage=float(double(passed)/double(texels));
            }
        }
        botanicalAlphaCoverage.emplace(material,coverage);
        return coverage;
    };
    for(const auto& object:parts){
        const auto& range=mesh.ranges.at(object.mesh);
        const auto& surface=asset.materials.at(object.material);
        if(!range.indexCount||surface.alphaMode==2u)continue;
        const bool masked=surface.alphaMode!=0u;
        auto config=baseConfig;
        // Sloppy fallback drops attribute-aware scoring. Keep it for opaque
        // geometry with the upstream error penalty, not for cutout coverage.
        config.simplify_fallback_sloppy=!masked;
        // Preserve folds on two-sided sheets; opaque closed solids retain the
        // RT defaults. Keep the existing stricter UV weight for alpha tests.
        config.simplify_preserve_folds=surface.doubleSided!=0u;
        constexpr float NormalWeight=.5f;
        const float uvWeight=masked?.7f:.5f;
        const float weights[]{NormalWeight,NormalWeight,NormalWeight,
            uvWeight,uvWeight,uvWeight,uvWeight};
        auto& report=stats[masked?1u:0u];
        ++report.meshes;
        report.sourceTriangles+=range.indexCount/3u;
        report.foldMeshes+=uint64_t(config.simplify_preserve_folds);
        // Pack the indexed range into its own vertex domain. Passing the
        // global scene vertex count made every new tree scan the entire campus
        // repeatedly during CPU LOD construction.
        if(uint64_t(range.firstVertex)+range.vertexCount>mesh.vertices.size()||
           uint64_t(range.firstIndex)+range.indexCount>mesh.indices.size())
            Fail("MG2: invalid source mesh range");
        std::vector<uint32_t> localIndices(range.indexCount);
        for(uint32_t i=0;i<range.indexCount;++i){
            const uint32_t global=mesh.indices[range.firstIndex+i];
            if(global<range.firstVertex||global-range.firstVertex>=range.vertexCount)
                Fail("MG2: source mesh crosses vertex range");
            localIndices[i]=global-range.firstVertex;
        }
        // A08 replaces the generic decimator only for canonical tree foliage.
        // Same cluster/page ABI, same selection, same A06/A07 residency path.
        const bool canopy02=object.material<asset.materialNames.size()&&
            (asset.materialNames[object.material]=="OrganicForest CANOPY-02 single leaf"||
             asset.materialNames[object.material]=="Forest floor CANOPY fern OMM");
        const bool botanical=masked&&(canopy02||std::any_of(asset.canopy.assemblies.begin(),
            asset.canopy.assemblies.end(),[&](const auto& a){
                return a.meshes[1]==object.mesh&&a.materials[1]==object.material;
            }));
        if(botanical){
            Mg2Canopy::Hierarchy tree;
            const float atlasCoverage=alphaCoverage(object.material);
            if(Mg2Canopy::Build(mesh,range,tree,atlasCoverage)){
                const size_t base=pages_.size();
                if(base+tree.groups.size()>size_t(std::numeric_limits<int>::max()))
                    Fail("MG2 A08 page address");
                for(auto& group:tree.groups){
                    Page page{group.center,group.radius,group.error,object.material,object.mesh,false,{}};
                    page.clusters.reserve(group.clusters.size());
                    for(auto& source:group.clusters){
                        const int refined=source.child<0?-1:int(base+size_t(source.child));
                        Cluster packed{nextCluster++,uint32_t(source.cards.size()*4u),refined,{},{}};
                        packed.vertices.reserve(packed.vertexCount);
                        packed.indices.reserve(source.cards.size()*6u);
                        for(const auto& card:source.cards){
                            const auto at=static_cast<unsigned char>(packed.vertices.size());
                            packed.vertices.insert(packed.vertices.end(),card.vertices.begin(),card.vertices.end());
                            packed.indices.insert(packed.indices.end(),{at,
                                static_cast<unsigned char>(at+1u),static_cast<unsigned char>(at+2u),at,
                                static_cast<unsigned char>(at+2u),static_cast<unsigned char>(at+3u)});
                        }
                        if(!packed.vertexCount||packed.vertexCount>MaxVertices||
                            packed.indices.size()/3u>MaxTriangles)Fail("MG2 A08 cluster capacity");
                        sourceBytes_+=uint64_t(packed.vertices.capacity())*sizeof(Vertex)+packed.indices.capacity();
                        page.clusters.push_back(std::move(packed));
                    }
                    pages_.push_back(std::move(page));
                }
                botanicalMeshes.insert(object.mesh);
                // A05 counts only the generic decimator. Report A08 separately.
                --report.meshes;report.sourceTriangles-=range.indexCount/3u;
                report.foldMeshes-=uint64_t(config.simplify_preserve_folds);
                char line[512];
                std::snprintf(line,sizeof(line),
                    "mg2_a08_canopy validated=1 mesh=%u source_cards=%zu finest_cards=%zu root_cards=%zu "
                    "proxy_cards=%zu groups=%zu depth=%u root_area_ratio=%.6f max_merge_area_error=%.8f\r\n",
                    object.mesh,tree.sourceCards,tree.finestCards,tree.rootCards,tree.proxyCards,
                    tree.groups.size(),tree.maxDepth,tree.rootArea/tree.sourceArea,tree.maxRelativeAreaError);
                DiagnosticLine(line);
                std::snprintf(line,sizeof(line),
                    "mg2_a08_bounds mesh=%u support_error_max=%.9g geometric_error_max=%.9g "
                    "fixed_center_radius_max=%.9g tight_radius_max=%.9g\r\n",
                    object.mesh,double(tree.maxMergeSupportError),double(tree.maxMergeGeometricError),
                    double(tree.maxOriginalSphereRadius),double(tree.maxTightSphereRadius));
                DiagnosticLine(line);
                std::snprintf(line,sizeof(line),
                    "mg2_a10_optical mesh=%u atlas_coverage=%.6f merges=%zu optical_dominant=%zu "
                    "coverage_error_max=%.9g normal_error_max=%.9g uv_frame_error_max=%.9g "
                    "optical_error_max=%.9g geometric_error_max=%.9g\r\n",
                    object.mesh,double(atlasCoverage),tree.opticalMerges,tree.opticalDominantMerges,
                    double(tree.maxProjectedCoverageError),double(tree.maxShadingNormalError),
                    double(tree.maxUvFrameError),double(tree.maxOpticalError),double(tree.maxMergeGeometricError));
                DiagnosticLine(line);
                continue;
            }
            char line[160];
            std::snprintf(line,sizeof(line),"mg2_a08_canopy validated=0 mesh=%u fallback=source_contract\r\n",object.mesh);
            DiagnosticLine(line);
        }
        clodMesh input{};
        input.indices=localIndices.data();
        input.index_count=range.indexCount;
        input.vertex_count=range.vertexCount;
        input.vertex_positions=&mesh.vertices[range.firstVertex].position.x;
        input.vertex_positions_stride=sizeof(Vertex);
        input.vertex_attributes=&mesh.vertices[range.firstVertex].normal.x;
        input.vertex_attributes_stride=sizeof(Vertex);
        input.attribute_weights=weights;
        input.attribute_count=std::size(weights);
        // Both UV channels can feed material/optical shaders. Preserve their
        // discontinuities; material boundaries are already isolated by parts.
        input.attribute_protect_mask=0x78u;
        clodBuild(config,input,[&](const clodGroup& group,const clodCluster* clusters,size_t count){
            ++report.groups;
            report.clusters+=count;
            report.maxDepth=std::max(report.maxDepth,unsigned(group.depth));
            const auto& bounds=group.simplified;
            Page page{{bounds.center[0],bounds.center[1],bounds.center[2]},bounds.radius,bounds.error,
                object.material,object.mesh,surface.alphaMode==0u,{}};
            page.clusters.reserve(count);
            for(size_t i=0;i<count;++i){
                const auto& source=clusters[i];
                const auto triangles=source.index_count/3u;
                report.hierarchyTriangles+=triangles;
                if(source.refined<0)report.finestTriangles+=triangles;
                std::array<unsigned,MaxVertices> remap{};
                Cluster packed{nextCluster++,uint32_t(source.vertex_count),source.refined,{},{}};
                packed.indices.resize(source.index_count);
                const size_t vertices=clodLocalIndices(remap.data(),packed.indices.data(),source.indices,source.index_count);
                if(vertices!=packed.vertexCount||vertices>MaxVertices)
                    Fail("MG2: invalid cluster source vertex count");
                packed.vertices.resize(vertices);
                for(size_t v=0;v<vertices;++v)
                    packed.vertices[v]=mesh.vertices[range.firstVertex+remap[v]];
                sourceBytes_+=uint64_t(packed.vertices.capacity())*sizeof(Vertex)+packed.indices.capacity();
                page.clusters.push_back(std::move(packed));
            }
            pages_.push_back(std::move(page));
            return int(pages_.size()-1);
        });
    }
    // Structural cuts share the original mesh/material routing and the
    // same 128/128 cluster ABI. Keep them separate from refinement edges.
    for(const auto& node:asset.canopy.lods){
        if(botanicalMeshes.contains(node.mesh))continue; // no competing whole-tree foliage cuts
        const auto source=std::find_if(parts.begin(),parts.end(),[&](const auto& part){return part.mesh==node.mesh;});
        if(source==parts.end()||node.indices.empty()||node.vertices.empty())continue;
        const auto& bounds=mesh.ranges.at(node.mesh).bounds;
        const auto& surface=asset.materials.at(source->material);
        if(surface.alphaMode==2u)continue;
        Page page{{bounds.x,bounds.y,bounds.z},bounds.w+node.error,node.error,
            source->material,node.mesh,surface.alphaMode==0u,{},true,node.indices.size()/3u};
        const auto capacity=meshopt_buildMeshletsBound(node.indices.size(),MaxVertices,MaxTriangles);
        std::vector<meshopt_Meshlet> meshlets(capacity);
        std::vector<uint32_t> vertices(capacity*MaxVertices);
        std::vector<unsigned char> triangles(capacity*MaxTriangles*3u);
        const size_t count=meshopt_buildMeshlets(meshlets.data(),vertices.data(),triangles.data(),
            node.indices.data(),node.indices.size(),&node.vertices.front().position.x,node.vertices.size(),
            sizeof(Vertex),MaxVertices,MaxTriangles,0.f);
        if(!count||count>capacity)Fail("MG2: invalid structural cut");
        page.clusters.reserve(count);
        for(size_t i=0;i<count;++i){
            const auto& m=meshlets[i];
            if(!m.vertex_count||m.vertex_count>MaxVertices||!m.triangle_count||m.triangle_count>MaxTriangles)
                Fail("MG2: invalid structural cluster");
            Cluster cluster{nextCluster++,uint32_t(m.vertex_count),-1,{},{}};
            cluster.vertices.reserve(m.vertex_count);
            for(size_t v=0;v<m.vertex_count;++v)
                cluster.vertices.push_back(node.vertices.at(vertices[m.vertex_offset+v]));
            const auto begin=triangles.begin()+m.triangle_offset;
            cluster.indices.assign(begin,begin+m.triangle_count*3u);
            sourceBytes_+=uint64_t(cluster.vertices.capacity())*sizeof(Vertex)+cluster.indices.capacity();
            page.clusters.push_back(std::move(cluster));
        }
        structuralPages_[node.mesh].push_back(pages_.size());
        pages_.push_back(std::move(page));
    }
    // Immutable indexes are prepared once, not rebuilt on each worker request.
    hasParent_.assign(pages_.size(),0u);
    for(size_t p=0;p<pages_.size();++p)for(size_t c=0;c<pages_[p].clusters.size();++c){
        auto& cluster=pages_[p].clusters[c];
        sourceClusters_.emplace_back(p,c);
        if(cluster.vertices.size()>UINT32_MAX-vertexCount_||cluster.indices.size()>UINT32_MAX-indexCount_)
            Fail("MG2 immutable source ABI");
        cluster.sourceFirstVertex=vertexCount_;cluster.sourceFirstIndex=indexCount_;
        vertexCount_+=uint32_t(cluster.vertices.size());
        indexCount_+=uint32_t(cluster.indices.size());
    }
    for(size_t i=0;i<pages_.size();++i){
        const auto& page=pages_[i];
        if(page.structural)continue;
        pagesByMesh_[page.mesh].push_back(i);
        for(const auto& cluster:page.clusters){
            if(cluster.refined<0)continue;
            const size_t child=size_t(cluster.refined);
            if(child>=i||pages_[child].mesh!=page.mesh)Fail("MG2: invalid refinement edge");
            hasParent_[child]=1u;
        }
    }
    // A root is a terminal group with no coarser parent. Count the complete
    // coarse cut, separately from the original triangles and authored canopy
    // alternatives, so a deeper hierarchy cannot masquerade as source loss.
    for(size_t i=0;i<pages_.size();++i){
        const auto& page=pages_[i];
        if(page.structural||hasParent_[i])continue;
        auto& report=stats[page.opaque?0u:1u];
        ++report.rootGroups;
        for(const auto& cluster:page.clusters)
            report.rootTriangles+=cluster.indices.size()/3u;
    }
    // A09: asset-local inventory, independent of territorial instance count.
    // Measure the actual DAG, including A08 foliage, not just generic bake
    // totals. Structural alternatives are counted separately from DAG cuts.
    std::vector<unsigned> hierarchyDepth(pages_.size());
    for(const auto& assembly:asset.canopy.assemblies){
        for(unsigned part=0;part<2u;++part){
            const uint32_t id=assembly.meshes[part];
            const auto found=pagesByMesh_.find(id);
            if(found==pagesByMesh_.end())continue;
            uint64_t finest=0,root=0,total=0,clusters=0,roots=0,bytes=0,alternatives=0;
            unsigned maxDepth=0;
            for(const auto index:found->second){
                const auto& page=pages_[index];
                unsigned depth=0;
                if(!hasParent_[index])++roots;
                for(const auto& cluster:page.clusters){
                    const uint64_t triangles=cluster.indices.size()/3u;
                    ++clusters;total+=triangles;
                    bytes+=uint64_t(cluster.vertices.size())*sizeof(Vertex)+
                        uint64_t(cluster.indices.size())*sizeof(uint32_t);
                    if(cluster.refined<0)finest+=triangles;
                    else depth=std::max(depth,1u+hierarchyDepth[size_t(cluster.refined)]);
                    if(!hasParent_[index])root+=triangles;
                }
                hierarchyDepth[index]=depth;
                maxDepth=std::max(maxDepth,depth);
            }
            if(const auto cuts=structuralPages_.find(id);cuts!=structuralPages_.end())
                alternatives=cuts->second.size();
            const uint64_t source=mesh.ranges.at(id).indexCount/3u;
            char line[640];
            std::snprintf(line,sizeof(line),
                "mg2_a09_hierarchy mesh=%u part=%s source_triangles=%llu finest_triangles=%llu "
                "root_triangles=%llu hierarchy_triangles=%llu groups=%zu root_groups=%llu "
                "clusters=%llu refinement_depth=%u authored_cuts=%llu dag_payload_bytes=%llu validated=%u\r\n",
                id,part?"foliage":"bark",static_cast<unsigned long long>(source),
                static_cast<unsigned long long>(finest),static_cast<unsigned long long>(root),
                static_cast<unsigned long long>(total),found->second.size(),
                static_cast<unsigned long long>(roots),static_cast<unsigned long long>(clusters),maxDepth,
                static_cast<unsigned long long>(alternatives),static_cast<unsigned long long>(bytes),
                unsigned(source==finest&&roots>0&&root>0&&root<=finest));
            DiagnosticLine(line);
        }
    }
    BuildGpuCatalog();
    for(size_t i=0;i<stats.size();++i){
        const auto& report=stats[i];
        char line[640];
        std::snprintf(line,sizeof(line),
            "mg2_a05_bake profile=%s cluster_triangles=%u cluster_vertices=%u group_target=%u "
            "normal_weight=0.5 uv_weight=%s uv_protect=0x78 sloppy=%u error_clamped=1 "
            "fold_meshes=%llu meshes=%llu source_triangles=%llu finest_triangles=%llu "
            "groups=%llu clusters=%llu hierarchy_triangles=%llu root_groups=%llu "
            "root_triangles=%llu max_depth=%u\r\n",
            i?"masked":"opaque",MaxTriangles,MaxVertices,GroupSize,i?"0.7":"0.5",unsigned(i==0),
            static_cast<unsigned long long>(report.foldMeshes),
            static_cast<unsigned long long>(report.meshes),
            static_cast<unsigned long long>(report.sourceTriangles),
            static_cast<unsigned long long>(report.finestTriangles),
            static_cast<unsigned long long>(report.groups),
            static_cast<unsigned long long>(report.clusters),
            static_cast<unsigned long long>(report.hierarchyTriangles),
            static_cast<unsigned long long>(report.rootGroups),
            static_cast<unsigned long long>(report.rootTriangles),report.maxDepth);
        DiagnosticLine(line);
    }
}

void Mg2Pages::BuildGpuCatalog(){
    if(pages_.size()>=UINT32_MAX)Fail("MG2 GPU page ABI");
    gpuPages_.reserve(pages_.size());
    for(size_t i=0;i<pages_.size();++i){
        const auto& page=pages_[i];
        if(page.clusters.size()>UINT32_MAX||page.structuralTriangles>UINT32_MAX)
            Fail("MG2 GPU page range");
        gpuPages_.push_back({page.center,page.radius,page.error,uint32_t(!hasParent_[i]),
            uint32_t(page.clusters.size()),uint32_t(page.structuralTriangles),uint32_t(page.opaque),
            page.clusters.empty()?UINT32_MAX:page.clusters.front().id});
    }
    for(const auto& [mesh,groups]:pagesByMesh_){
        GpuMesh range{uint32_t(gpuClusters_.size()),0u,uint32_t(gpuStructural_.size()),0u,0u,0u};
        for(size_t index:groups){
            const auto& page=pages_[index];
            gpuPages_[index].firstCluster=uint32_t(gpuClusters_.size());
            for(size_t local=0;local<page.clusters.size();++local){
                const auto& c=page.clusters[local];
                if(gpuClusters_.size()>=UINT32_MAX)Fail("MG2 GPU cluster ABI");
                gpuClusters_.push_back({uint32_t(index),c.refined<0?UINT32_MAX:uint32_t(c.refined),
                    uint32_t(c.indices.size()/3u),uint32_t(local)});
            }
        }
        range.count=uint32_t(gpuClusters_.size())-range.first;
        if(const auto structural=structuralPages_.find(mesh);structural!=structuralPages_.end()){
            for(size_t page:structural->second){
                if(gpuStructural_.size()>=UINT32_MAX)Fail("MG2 GPU structural ABI");
                gpuStructural_.push_back(uint32_t(page));
            }
        }
        range.structuralCount=uint32_t(gpuStructural_.size())-range.structuralFirst;
        // NVIDIA's group traversal uses a spatial tree above the LOD DAG.
        // A node sphere encloses every group sphere and its error bounds every
        // descendant error. Unlike a single DAG parent, this is conservative
        // even when a refined group is referenced by multiple parents.
        std::vector<size_t> spatial=groups;
        const auto build=[&](auto&& self,size_t begin,size_t end)->uint32_t{
            if(gpuNodes_.size()>=UINT32_MAX)Fail("MG2 GPU node ABI");
            const uint32_t index=uint32_t(gpuNodes_.size());
            gpuNodes_.emplace_back();
            Mg2GpuNode node{};node.page=UINT32_MAX;
            if(end-begin==1){
                const auto id=spatial[begin];const auto& p=gpuPages_[id];
                node.center=p.center;node.radius=p.radius;node.error=p.error;
                node.force=p.isRoot;node.page=uint32_t(id);
            }else{
                std::array<double,3> lo{INFINITY,INFINITY,INFINITY},hi{-INFINITY,-INFINITY,-INFINITY};
                for(size_t j=begin;j<end;++j){
                    const auto& p=gpuPages_[spatial[j]];
                    const double v[]{p.center.x,p.center.y,p.center.z};
                    for(size_t axis=0;axis<3;++axis){
                        lo[axis]=std::min(lo[axis],v[axis]-double(p.radius));
                        hi[axis]=std::max(hi[axis],v[axis]+double(p.radius));
                    }
                    node.force|=p.isRoot||!std::isfinite(p.error)||!std::isfinite(p.radius);
                    node.error=std::max(node.error,p.error);
                }
                size_t axis=0;
                for(size_t k=1;k<3;++k)if(hi[k]-lo[k]>hi[axis]-lo[axis])axis=k;
                const auto coord=[&](size_t id){
                    const auto& v=gpuPages_[id].center;
                    return axis==0?v.x:axis==1?v.y:v.z;
                };
                const size_t mid=begin+(end-begin)/2;
                std::nth_element(spatial.begin()+begin,spatial.begin()+mid,spatial.begin()+end,
                    [&](size_t x,size_t y){return coord(x)==coord(y)?x<y:coord(x)<coord(y);});
                node.center={float((lo[0]+hi[0])*.5),float((lo[1]+hi[1])*.5),float((lo[2]+hi[2])*.5)};
                double radius=0.;
                for(size_t j=begin;j<end;++j){
                    const auto& p=gpuPages_[spatial[j]];
                    const double x=double(p.center.x)-node.center.x,y=double(p.center.y)-node.center.y,
                        z=double(p.center.z)-node.center.z;
                    radius=std::max(radius,std::sqrt(x*x+y*y+z*z)+double(p.radius));
                }
                node.radius=std::nextafter(float(radius),std::numeric_limits<float>::infinity());
                if(!std::isfinite(node.radius)||!std::isfinite(node.center.x)||
                   !std::isfinite(node.center.y)||!std::isfinite(node.center.z))node.force=1u;
                self(self,begin,mid);self(self,mid,end);
            }
            node.escape=uint32_t(gpuNodes_.size());gpuNodes_[index]=node;
            return index;
        };
        if(spatial.empty())Fail("MG2 GPU empty group tree");
        range.nodeRoot=build(build,0,spatial.size());
        range.nodeEnd=uint32_t(gpuNodes_.size());
        gpuMeshes_.emplace(mesh,range);
    }
}

void Mg2Pages::PackSourceTile(uint64_t byteOffset,std::span<std::byte> destination)const{
    if(destination.size()!=SourceTileBytes||byteOffset%SourceTileBytes||
       byteOffset>=SourceVirtualBytes())Fail("MG2 source tile range");
    std::fill(destination.begin(),destination.end(),std::byte{});
    const bool indices=byteOffset>=SourceIndexOffset();
    const uint64_t first=indices?byteOffset-SourceIndexOffset():byteOffset;
    const uint64_t last=first+destination.size();
    const auto get=[&](const auto& ref)->const Cluster&{
        return pages_[ref.first].clusters[ref.second];
    };
    const auto start=[&](const Cluster& c)->uint64_t{
        return indices?uint64_t(c.sourceFirstIndex)*sizeof(uint32_t):
            uint64_t(c.sourceFirstVertex)*sizeof(Vertex);
    };
    const auto bytes=[&](const Cluster& c)->uint64_t{
        return indices?uint64_t(c.indices.size())*sizeof(uint32_t):
            uint64_t(c.vertices.size())*sizeof(Vertex);
    };
    // Each physical page is initialized completely, including neighbours
    // not yet demanded. A later cut never needs to modify a resident tile.
    auto it=std::partition_point(sourceClusters_.begin(),sourceClusters_.end(),
        [&](const auto& ref){const auto& c=get(ref);return start(c)+bytes(c)<=first;});
    for(;it!=sourceClusters_.end();++it){
        const auto& c=get(*it);const auto base=start(c);
        if(base>=last)break;
        const auto lo=std::max(base,first),hi=std::min(base+bytes(c),last);
        if(lo>=hi)continue;
        auto* dst=destination.data()+size_t(lo-first);
        if(indices){
            for(uint64_t offset=lo;offset<hi;offset+=sizeof(uint32_t)){
                const uint32_t value=c.indices[size_t((offset-base)/sizeof(uint32_t))];
                std::memcpy(dst+size_t(offset-lo),&value,sizeof(value));
            }
        }else{
            const auto* src=reinterpret_cast<const std::byte*>(c.vertices.data());
            std::memcpy(dst,src+size_t(lo-base),size_t(hi-lo));
        }
    }
}
void Mg2Pages::AppendOpacityTriangles(uint32_t mesh,std::vector<std::array<XMFLOAT2,3>>& out)const{
    for(const auto& page:pages_)if(page.mesh==mesh&&!page.opaque)
        for(const auto& cluster:page.clusters)
            for(size_t i=0;i<cluster.indices.size();i+=3)
                out.push_back({cluster.vertices[cluster.indices[i]].uv,
                    cluster.vertices[cluster.indices[i+1]].uv,cluster.vertices[cluster.indices[i+2]].uv});
}

bool Mg2Pages::RegistryMesh(uint32_t mesh,Mg2GpuRegistryEntry& entry)const{
    const auto found=gpuMeshes_.find(mesh);
    if(found==gpuMeshes_.end())return false;
    const auto& source=found->second;
    if(!source.count)Fail("MG2 GPU empty mesh");
    entry.first=source.first;entry.count=source.count;
    entry.structuralFirst=source.structuralFirst;entry.structuralCount=source.structuralCount;
    entry.nodeRoot=source.nodeRoot;entry.nodeEnd=source.nodeEnd;
    return true;
}
Mg2TerritoryGpuCatalog Mg2Pages::TerritoryCatalog(const Mg2Territory& territory,
        std::span<const XMFLOAT4> meshBounds)const{
    constexpr uint32_t allLevels=(1u<<Mg2TerritoryLevels)-1u;
    if(territory.nodes.size()!=territory.families.size()||territory.roots.empty()||
       territory.nodes.size()>=Mg2TerritorySourceBit||territory.trees.size()>=UINT32_MAX/2u||
       territory.roots.size()>=(Mg2TerritorySourceBit-Mg2TerritoryTreeSources)/Mg2TerritoryBlockLevels||
       (territory.admissibleLevels&~allLevels)||!territory.Admits(territory.terminalLevel)||
       territory.terminalLevel<Mg2TerritoryBlockLevels||
       (territory.admissibleLevels>>(territory.terminalLevel+1u))||
       !territory.Admits(Mg2TerritoryInitialLevel))Fail("MG2 territory catalogue shape");
    Mg2TerritoryGpuCatalog result;
    result.territory=&territory;
    result.sources.resize(Mg2TerritoryTreeSources+territory.roots.size()*Mg2TerritoryBlockLevels);
    result.trees.reserve(territory.trees.size());
    struct Demand {uint64_t routes{},words{};};
    const auto source=[&](Mg2TerritoryRouteRef route){
        const auto& object=territory.Source(route);
        if(object.mesh>=meshBounds.size()||object.mesh>Mg2MeshKeyMask||
           !object.enabled||object.woodLodHidden||(object.flags&(DeformedObject|AlphaBlendObject)))
            Fail("MG2 invalid territory source");
        auto& entry=result.sources[route.source];
        if(!RegistryMesh(object.mesh,entry))Fail("MG2 territory source missing from DAG");
        const auto& bounds=meshBounds[object.mesh];
        const auto& scale=object.scale;
        const bool collective=route.tree==Invalid;
        const auto extent=collective?std::max({std::abs(scale.x),std::abs(scale.y),std::abs(scale.z)}):1.f;
        if(collective&&std::min({std::abs(scale.x),std::abs(scale.y),std::abs(scale.z)})<1.e-6f)
            Fail("MG2 collective source scale");
        const auto identity=collective?territory.Identity(route):0u;
        entry.key={uint32_t(identity),uint32_t(identity>>32u),object.mesh|Mg2TerritoryKeyBit,
                   collective?0u:territory.Part(route)};
        const auto& p=object.current.p;
        entry.rootRadius={p.x,p.y,p.z,(Length({bounds.x,bounds.y,bounds.z})+bounds.w)*extent};
        entry.rotation=object.current.q;
        entry.scale={scale.x,scale.y,scale.z,0.f};
        return Mg2SelectionScratchWords(entry);
    };
    const auto include=[](Demand& maximum,const Demand& candidate){
        maximum.routes=std::max(maximum.routes,candidate.routes);
        maximum.words=std::max(maximum.words,candidate.words);
    };
    Demand perTree;
    for(uint32_t level=Mg2TerritoryBlockLevels;level<Mg2TerritoryLevels;++level){
        if(!territory.Admits(level))continue;
        Demand demand;
        for(uint32_t part=0;part<Mg2TerritoryPartsPerTree;++part){
            if(territory.treeLevels.parts[level][part].mesh==Invalid)continue;
            if(territory.trees.empty())Fail("MG2 territory missing trees");
            demand.words+=source({level*Mg2TerritoryPartsPerTree+part,0u});
            ++demand.routes;
        }
        if(!demand.routes)Fail("MG2 empty admissible territory level");
        include(perTree,demand);
    }
    uint32_t nextNode=0,nextTree=0;
    for(uint32_t rootIndex=0;rootIndex<territory.roots.size();++rootIndex){
        const uint32_t index=territory.roots[rootIndex];
        const auto& node=territory.nodes.at(index);
        if(index!=nextNode||node.parent!=Invalid||node.first!=index+1u||
           !node.count||node.count>territory.nodes.size()-node.first||
           node.source!=Mg2TerritoryTreeSources+rootIndex*Mg2TerritoryBlockLevels)
            Fail("MG2 territory parent span");
        Demand collective,children;
        for(uint32_t level=0;level<Mg2TerritoryBlockLevels;++level)
            if(territory.Admits(level))include(collective,{1u,source({node.source+level,Invalid})});
        for(uint32_t child=node.first;child<node.first+node.count;++child){
            const auto& span=territory.nodes[child];
            if(span.parent!=index||span.first!=nextTree||!span.count||
               span.count>territory.trees.size()-nextTree||span.error[territory.terminalLevel]!=0.f)
                Fail("MG2 territory child span");
            children.routes+=uint64_t(span.count)*perTree.routes;
            children.words+=uint64_t(span.count)*perTree.words;
            for(uint32_t i=nextTree;i<nextTree+span.count;++i){
                const auto& tree=territory.trees[i];
                if(tree.family!=child||!tree.identity||!std::isfinite(tree.scale)||tree.scale<1.e-6f)
                    Fail("MG2 invalid territory tree");
                const auto& p=tree.pose.p;
                result.trees.push_back({{p.x,p.y,p.z,tree.scale},tree.pose.q,
                    uint32_t(tree.identity),uint32_t(tree.identity>>32u)});
            }
            nextTree+=span.count;
        }
        nextNode=node.first+node.count;
        include(collective,children);
        result.maxRoutes+=collective.routes;
        result.maxScratchWords+=collective.words;
    }
    if(nextNode!=territory.nodes.size()||nextTree!=territory.trees.size())Fail("MG2 incomplete territory catalogue");
    return result;
}

Mg2SelectionCapacity Mg2Pages::SelectionCapacity(uint64_t ordinaryRoutes,uint64_t ordinaryScratch,
        const Mg2TerritoryGpuCatalog* catalog){
    const uint64_t routes=ordinaryRoutes+(catalog?catalog->maxRoutes:0u);
    const uint64_t scratch=ordinaryScratch+(catalog?catalog->maxScratchWords:0u);
    const uint64_t families=catalog?catalog->territory->nodes.size():0u;
    // The compact header has one family entry and four words per active
    // route. Payload fits the scratch budget, including representative headers.
    const uint64_t output=Mg2SelectionCapacity::HeaderWords+families+Mg2SelectionCapacity::RouteWords*routes+scratch;
    if(ordinaryRoutes>=Mg2TerritorySourceBit||output>UINT32_MAX||scratch>=UINT32_MAX)
        throw std::length_error("MG2 GPU selection address range");
    return {uint32_t(routes),uint32_t(scratch),uint32_t(output)};
}

Mg2LodCut Mg2Pages::Select(std::span<const Mg2GpuRegistryEntry> requests,const Mg2TerritoryGpuCatalog* catalog,
    Mg2SelectionCapacity capacity,float errorPixels,bool territoryExcluded,Mg2SelectionScratch& scratch,
    const Mg2GpuDispatch& dispatch,
    std::span<const uint32_t> previous,std::span<const Mg2InstanceRoute> previousRoutes,
    std::span<const uint32_t> previousLevels,bool previousExcluded)const{
    Mg2LodCut result;
    result.territoryExcluded=territoryExcluded;
    if(territoryExcluded&&catalog)Fail("MG2 excluded territory catalogue");
    constexpr auto header=Mg2SelectionCapacity::HeaderWords;
    constexpr auto routeWords=Mg2SelectionCapacity::RouteWords;
    const auto* territory=catalog?catalog->territory:nullptr;
    if(capacity.outputWords>scratch.wordCapacity){
        scratch.words=std::make_unique_for_overwrite<uint32_t[]>(capacity.outputWords);
        scratch.wordCapacity=capacity.outputWords;
    }
    const std::span<uint32_t> words(scratch.words.get(),capacity.outputWords);
    dispatch(words,errorPixels);
    if(words[Mg2SelectionCapacity::TerritoryExcludedWord]!=uint32_t(territoryExcluded))
        Fail("MG2 territory exclusion result");
    const size_t used=words[0];
    const uint32_t count=words[Mg2SelectionCapacity::RouteCountWord];
    const size_t routesFirst=header+(territory?territory->nodes.size():0u);
    const size_t headerWords=routesFirst+uint64_t(routeWords)*count;
    if(words[Mg2SelectionCapacity::FailureWord]||count>capacity.routes||count<requests.size()||
       used<headerWords||used>words.size()||words[1]>count||(!catalog&&count!=requests.size()))Fail("MG2 GPU compact header");
    result.candidates=result.eligible=count;
    result.territory.levels.assign(words.begin()+header,words.begin()+routesFirst);
    result.territory.routes.reserve(count-requests.size());

    auto& coverage=scratch.coverage;
    coverage.assign(result.territory.levels.size(),0u);
    for(uint32_t i=0;i<coverage.size();++i){
        const auto& node=territory->nodes[i];
        const uint32_t level=result.territory.levels[i];
        const bool root=node.parent==Invalid;
        if(!root&&((level==Invalid)!=(result.territory.levels[node.parent]!=Invalid)))
            Fail("MG2 territory incomplete child cut");
        if(level==Invalid)continue;
        if(!territory->Admits(level)||(level<Mg2TerritoryBlockLevels)!=root)
            Fail("MG2 territory level outside catalogue");
        ++result.territory.blocks[level];
        if(root)coverage[i]=1u;
        else{
            const auto part=level*Mg2TerritoryPartsPerTree;
            for(uint32_t j=0;j<Mg2TerritoryPartsPerTree;++j)
                if(catalog->sources[part+j].count)coverage[i]+=node.count;
        }
    }

    auto& resolved=scratch.resolved;
    resolved.clear();
    resolved.reserve(count);
    for(uint32_t i=0;i<count;++i){
        const size_t offset=routesFirst+routeWords*size_t(i);
        const uint32_t source=words[offset],tree=words[offset+1u];
        if(i<requests.size()){
            if(source!=i||tree!=Invalid)Fail("MG2 GPU ordinary route reference");
            resolved.push_back({&requests[i],requests[i].key});
            continue;
        }
        const Mg2TerritoryRouteRef route{source&~Mg2TerritorySourceBit,tree};
        if(!catalog||(source&Mg2TerritorySourceBit)==0u||route.source>=catalog->sources.size()||
           (tree==Invalid)!=(route.source>=Mg2TerritoryTreeSources)||
           (tree!=Invalid&&tree>=territory->trees.size()))Fail("MG2 GPU territory route reference");
        const auto family=territory->Family(route);
        const auto& entry=catalog->sources[route.source];
        if(!entry.count||!coverage.at(family)||territory->Level(route)!=result.territory.levels[family])
            Fail("MG2 GPU territory route coverage");
        --coverage[family];
        const auto identity=territory->Identity(route);
        result.territory.routes.push_back(route);
        resolved.push_back({&entry,{uint32_t(identity),uint32_t(identity>>32u),entry.key[2],0u}});
    }
    if(std::ranges::any_of(coverage,[](uint32_t missing){return missing!=0u;}))
        Fail("MG2 incomplete territory routes");

    struct Selected {const Page* page;const Cluster* cluster;};
    struct Variant {std::vector<Selected> clusters;uint32_t part{},representative{};};
    std::map<std::vector<uint32_t>,Variant> variants;
    auto& representatives=scratch.representatives;
    representatives.assign(count,Invalid);
    uint32_t unique=0;
    for(size_t i=0;i<count;++i){
        const size_t rep=words[routesFirst+routeWords*i+2u];
        if(rep>=count||words[routesFirst+routeWords*rep+2u]!=rep||
           resolved[rep].entry->first!=resolved[i].entry->first||
           resolved[rep].entry->count!=resolved[i].entry->count)
            Fail("MG2 GPU representative route");
        if(representatives[rep]==Invalid){
            const auto& request=*resolved[rep].entry;
            const size_t offset=words[routesFirst+routeWords*rep+3u];
            if(offset<headerWords||offset>=used||used-offset<2u)Fail("MG2 GPU compact offset");
            const uint32_t structural=words[offset],encoding=words[offset+1u];
            std::vector<uint32_t> ids;
            std::vector<Selected> selected;
            const auto append=[&](const Page& page,const Cluster& cluster){
                ids.push_back(cluster.id);selected.push_back({&page,&cluster});
            };
            const auto appendLocal=[&](uint32_t local){
                if(local>=request.count)Fail("MG2 GPU selection cluster range");
                const auto& c=gpuClusters_.at(size_t(request.first)+local);
                const auto& page=pages_[c.page];append(page,page.clusters[c.local]);
            };
            if(structural){
                const size_t index=size_t(structural-1u);
                if(encoding||index>=pages_.size()||!pages_[index].structural||
                   pages_[index].mesh!=pages_[gpuClusters_[request.first].page].mesh)
                    Fail("MG2 GPU structural selection");
                for(const auto& cluster:pages_[index].clusters)append(pages_[index],cluster);
            }else{
                const size_t count=encoding&0x7fffffffu;
                if(count>used-offset-2u)Fail("MG2 GPU compact payload");
                if(encoding&0x80000000u){
                    const size_t expected=request.count/32u+uint32_t(request.count%32u!=0u);
                    if(count!=expected)Fail("MG2 GPU membership range");
                    for(size_t word=0;word<count;++word){
                        uint32_t bits=words[offset+2u+word];
                        while(bits){
                            appendLocal(uint32_t(word)*32u+uint32_t(std::countr_zero(bits)));
                            bits&=bits-1u;
                        }
                    }
                }else{
                    uint32_t last=0;
                    for(size_t j=0;j<count;++j){
                        const uint32_t local=words[offset+2u+j];
                        if(j&&local<=last)Fail("MG2 GPU compact order");
                        appendLocal(local);last=local;
                    }
                }
            }
            if(ids.empty())Fail("MG2 GPU empty hierarchy cut");
            auto [it,inserted]=variants.try_emplace(std::move(ids));
            // GPU dedup is exact over the full snapshot. This ordered
            // container exists only to retain stable downstream ordinals.
            if(!inserted)Fail("MG2 GPU duplicate representative");
            it->second.clusters=std::move(selected);
            it->second.representative=uint32_t(rep);
            representatives[rep]=0u;
            ++unique;
        }
    }
    if(unique!=words[1])Fail("MG2 GPU unique count");
    // Stable ordinals independent of instance traversal order.
    std::unordered_set<uint32_t> acceptedMeshes;
    for(auto& [ids,variant]:variants){
        variant.part=result.variants++;
        representatives[variant.representative]=variant.part;
        acceptedMeshes.insert(variant.clusters.front().page->mesh);
        result.selection.push_back(uint32_t(ids.size()));
        result.selection.insert(result.selection.end(),ids.begin(),ids.end());
    }
    result.pages=acceptedMeshes.size();
    result.routes.reserve(count);
    for(uint32_t i=0;i<count;++i){
        auto key=resolved[i].key;
        key[3]=representatives[words[routesFirst+routeWords*size_t(i)+2u]];
        result.routes.push_back(key);
    }
    if(result.routes.size()!=result.eligible)Fail("MG2: incomplete coverage");
    result.selectedRoutes=uint32_t(result.routes.size());
    std::sort(result.routes.begin(),result.routes.end());
    if(std::ranges::adjacent_find(result.routes,[](const auto& a,const auto& b){
        return a[0]==b[0]&&a[1]==b[1]&&a[2]==b[2];
    })!=result.routes.end())Fail("MG2 duplicate active route identity");
    const bool sameGeometry=std::ranges::equal(result.selection,previous);
    if(sameGeometry&&territoryExcluded==previousExcluded&&
       std::ranges::equal(result.routes,previousRoutes)&&
       std::ranges::equal(result.territory.levels,previousLevels)){
        result.unchanged=true;
        result.routes.clear();
        return result;
    }
    if(sameGeometry)return result;
    for(const auto& [ids,variant]:variants){
        for(const auto& [page,packed]:variant.clusters){
            const auto& cluster=*packed;
            // Offsets and counts in the existing geometry ABI are uint32_t.
            // Reject an unrepresentable generation, not an arbitrary LOD cap.
            if(result.vertices.size()>UINT32_MAX-cluster.vertexCount||
               result.indices.size()>UINT32_MAX-cluster.indices.size()||
               result.clusters.size()>=UINT32_MAX)
                throw std::length_error("MG2: geometry ABI range");
            const auto vertex=uint32_t(result.vertices.size()),index=uint32_t(result.indices.size());
            result.vertices.insert(result.vertices.end(),cluster.vertices.begin(),cluster.vertices.end());
            result.indices.insert(result.indices.end(),cluster.indices.begin(),cluster.indices.end());
            // Unique build IDs even when a source cluster is used by
            // several variants with different primitive offsets.
            result.clusters.push_back({uint32_t(result.clusters.size()),vertex,cluster.vertexCount,index,
                uint32_t(cluster.indices.size()),page->material,page->mesh,variant.part,page->opaque,
                cluster.sourceFirstVertex,cluster.sourceFirstIndex});
        }
    }
    return result;
}
}
