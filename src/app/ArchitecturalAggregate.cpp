#include "ArchitecturalAggregate.h"
#include "BuildingSession.h"
#include "BuildingCampus.h"
#include <bit>
#include <cfloat>
#include <cstring>
#include "OasisMetric.h"
#include "AppSession.h"
#include <meshoptimizer.h>
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cmath>
#include <fstream>
#include <map>
#include <set>
#include <tuple>
#include <unordered_set>
#include <limits>
#include <stdexcept>

namespace OASIS {
namespace {
using Json=nlohmann::json;
bool Finite(XMFLOAT3 p){return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z);}
Json XYZ(XMFLOAT3 p){return Json::array({p.x,p.y,p.z});}
void Require(bool condition,const char* message){if(!condition)throw std::runtime_error(message);}
// For a source triangle, the distance to one fixed target triangle is
// convex. The greatest of the three vertex distances therefore bounds
// every point of the source triangle. Use this witness in BOTH directions.
float SegmentDistance2(XMFLOAT3 p,XMFLOAT3 a,XMFLOAT3 b){
    const auto ab=Sub(b,a);const float d=Dot(ab,ab);
    const auto v=Sub(p,Add(a,Scale(ab,d>1.e-20f?std::clamp(Dot(Sub(p,a),ab)/d,0.f,1.f):0.f)));
    return Dot(v,v);
}
float TriangleDistance2(XMFLOAT3 p,XMFLOAT3 a,XMFLOAT3 b,XMFLOAT3 c){
    const auto u=Sub(b,a),v=Sub(c,a),q=Sub(p,a);
    const float uu=Dot(u,u),uv=Dot(u,v),vv=Dot(v,v),qu=Dot(q,u),qv=Dot(q,v);
    const float det=uu*vv-uv*uv;
    if(det>1.e-20f){
        const float s=(qu*vv-qv*uv)/det,t=(qv*uu-qu*uv)/det;
        if(s>=0.f&&t>=0.f&&s+t<=1.f){
            const auto d=Sub(q,Add(Scale(u,s),Scale(v,t)));return Dot(d,d);
        }
    }
    return std::min({SegmentDistance2(p,a,b),SegmentDistance2(p,b,c),SegmentDistance2(p,c,a)});
}
float DirectedWitness(const std::vector<Vertex>& v,const std::vector<uint32_t>& from,
                      const std::vector<uint32_t>& to,float limit){
    if(to.empty()||uint64_t(from.size()/3)*uint64_t(to.size()/3)>250000u)
        return std::numeric_limits<float>::infinity();
    float worst=0.f;const float limit2=limit*limit;
    for(size_t i=0;i<from.size();i+=3){
        const auto a=v[from[i]].position,b=v[from[i+1]].position,c=v[from[i+2]].position;
        float best=std::numeric_limits<float>::infinity();
        for(size_t j=0;j<to.size();j+=3){
            const auto x=v[to[j]].position,y=v[to[j+1]].position,z=v[to[j+2]].position;
            const float e=std::max({TriangleDistance2(a,x,y,z),TriangleDistance2(b,x,y,z),TriangleDistance2(c,x,y,z)});
            best=std::min(best,e);if(best<=1.e-12f)break;
        }
        worst=std::max(worst,best);if(worst>limit2)return std::sqrt(worst)+1.e-5f;
    }
    return std::sqrt(worst)+1.e-5f;
}
float CertifiedBound(const std::vector<Vertex>& v,const std::vector<uint32_t>& source,
                     const std::vector<uint32_t>& candidate,float limit){
    const float a=DirectedWitness(v,source,candidate,limit);
    if(a>limit)return a;
    return std::max(a,DirectedWitness(v,candidate,source,limit));
}
std::vector<uint32_t> LargestTriangle(const std::vector<Vertex>& v,const std::vector<uint32_t>& ix){
    float best=-1.f;size_t winner=0;
    for(size_t i=0;i<ix.size();i+=3){
        const auto a=Sub(v[ix[i+1]].position,v[ix[i]].position),b=Sub(v[ix[i+2]].position,v[ix[i]].position);
        const float ab=Dot(a,b),area=Dot(a,a)*Dot(b,b)-ab*ab;
        if(area>best){best=area;winner=i;}
    }
    return {ix[winner],ix[winner+1],ix[winner+2]};
}
// MG2-H04: R0 is the unchanged exact source; R1-R4 are distinct
// spatial ownership families, not eight error variants of the same group.
// These are cook targets, never activation distances. Actual certified
// bounds and the unchanged 1.1px selector decide the cut.
constexpr std::array<float,4> ArchitecturalBudgets{.04f,.10f,.20f,.30f};
}
ArchitecturalAggregate FabricateArchitecturalAggregate(const SceneData& scene,
    std::span<const ArchitecturalInput> input,XMFLOAT3 origin,float targetErrorMeters,bool certify){
    Require(Finite(origin)&&std::isfinite(targetErrorMeters)&&targetErrorMeters>=0.f,
        "Invalid architectural aggregate origin/error");
    ArchitecturalAggregate result;result.origin=origin;
    // Do not combine translucent objects: their individual sorting remains
    // meaningful. Keep context separate from exclusive room ownership.
    using Key=std::tuple<uint32_t,uint32_t,bool,uint64_t>;
    std::map<Key,size_t> groups;
    std::unordered_set<uint64_t> seen;
    for(const auto& source:input){
        const auto& o=source.object;
        if(!o.enabled)continue;
        Require(o.identity&&seen.insert(o.identity).second,"Duplicate architectural input");
        Require(o.mesh<scene.meshes.ranges.size()&&o.material<scene.materials.size(),
            "Architectural source index");
        Require((o.flags&(DynamicObject|DeformedObject))==0,"Nonrigid architectural source");
        const auto& range=scene.meshes.ranges[o.mesh];
        Require(range.vertexCount&&range.indexCount&&range.indexCount%3u==0&&
            uint64_t(range.firstVertex)+range.vertexCount<=scene.meshes.vertices.size()&&
            uint64_t(range.firstIndex)+range.indexCount<=scene.meshes.indices.size(),
            "Invalid architectural mesh range");
        const bool blended=(o.flags&AlphaBlendObject)||scene.materials[o.material].alphaMode==2u;
        // These are input flags, not a declaration that an aggregate is a
        // structural unit box. Never propagate StructuralBoxObject onto it.
        const uint32_t flags=o.flags&~uint32_t(StructuralBoxObject);
        const Key key{o.material,flags,source.context,blended?o.identity:0u};
        const auto [it,inserted]=groups.try_emplace(key,result.groups.size());
        if(inserted){
            ArchitecturalGroup group;group.material=o.material;group.flags=flags;
            group.context=source.context;result.groups.push_back(std::move(group));
        }
        auto& group=result.groups[it->second];
        Require(group.vertices.size()+range.vertexCount<=UINT32_MAX,
            "Architectural aggregate vertex overflow");
        const uint32_t first=uint32_t(group.vertices.size());
        const Pose pose{{o.position.x-origin.x,o.position.y-origin.y,o.position.z-origin.z},
            {o.rotation.x,o.rotation.y,o.rotation.z,o.rotation.w}};
        Require(Finite(pose.p)&&std::isfinite(o.scale.x)&&std::isfinite(o.scale.y)&&
            std::isfinite(o.scale.z)&&o.scale.x!=0&&o.scale.y!=0&&o.scale.z!=0,
            "Invalid architectural transform");
        const auto matrix=XMMatrixScaling(o.scale.x,o.scale.y,o.scale.z)*Matrix(pose);
        const auto normalMatrix=XMMatrixTranspose(XMMatrixInverse(nullptr,matrix));
        const bool flipped=XMVectorGetX(XMMatrixDeterminant(matrix))<0.f;
        std::vector<Vertex> vertices;vertices.reserve(range.vertexCount);
        for(uint32_t i=0;i<range.vertexCount;++i){
            auto v=scene.meshes.vertices[range.firstVertex+i];
            v.position=TransformPoint(v.position,matrix);
            v.normal=Unit(TransformDirection(v.normal,normalMatrix));
            Require(Finite(v.position)&&Finite(v.normal)&&Length(v.normal)>.5f,
                "Invalid architectural vertex/normal");
            vertices.push_back(v);
        }
        std::vector<uint32_t> indices;indices.reserve(range.indexCount);
        for(uint32_t i=0;i<range.indexCount;i+=3){
            uint32_t tri[3]{};
            for(uint32_t j=0;j<3;++j){
                const auto index=scene.meshes.indices[range.firstIndex+i+j];
                Require(index>=range.firstVertex&&index-range.firstVertex<range.vertexCount,
                    "Architectural source index outside range");
                tri[j]=index-range.firstVertex;
            }
            if(flipped)std::swap(tri[1],tri[2]);
            indices.insert(indices.end(),tri,tri+3);
        }
        // Preserve architectural solids, panes, masked materials and shared
        // context exactly. For all other rigid opaque source parts use the
        // same generic attribute-aware simplifier, never a furniture whitelist.
        // Error is an exploratory metric, not a conservative Hausdorff bound.
        std::vector<uint32_t> reduced=indices;
        const auto& material=scene.materials[o.material];
        const bool emissive=material.emissionMetallic.x>0.f||material.emissionMetallic.y>0.f||
            material.emissionMetallic.z>0.f;
        if(!source.context&&!blended&&!(o.flags&StructuralBoxObject)&&
           material.alphaMode==0u&&indices.size()>(certify?3u:36u)&&targetErrorMeters>0.f&&(!certify||!emissive)){
            static_assert(offsetof(Vertex,uv)==offsetof(Vertex,normal)+sizeof(XMFLOAT3));
            static_assert(offsetof(Vertex,uv1)==offsetof(Vertex,uv)+sizeof(XMFLOAT2));
            constexpr float weights[]{.5f,.5f,.5f,.5f,.5f,.5f,.5f};
            std::vector<uint32_t> candidate(indices.size());
            float metric=0.f;
            const size_t target=std::max<size_t>(3,(indices.size()/12)*3);
            // An extremely small part may be represented by one original
            // triangle; retain its material and prove its geometric error.
            if(certify){
                auto single=LargestTriangle(vertices,indices);
                const float e=CertifiedBound(vertices,indices,single,targetErrorMeters);
                if(e<=targetErrorMeters){reduced=std::move(single);group.simplifyMetric=std::max(group.simplifyMetric,e);}
            }
            const size_t count=reduced.size()==3?0:meshopt_simplifyWithAttributes(candidate.data(),indices.data(),
                indices.size(),&vertices.front().position.x,vertices.size(),sizeof(Vertex),
                &vertices.front().normal.x,sizeof(Vertex),weights,std::size(weights),nullptr,
                target,targetErrorMeters*OasisSceneUnitsPerMeter,
                meshopt_SimplifyErrorAbsolute|(certify?0u:meshopt_SimplifyLockBorder),&metric);
            if(count>=3&&count<=indices.size()&&count%3==0&&std::isfinite(metric)&&
               metric<=targetErrorMeters*OasisSceneUnitsPerMeter){
                candidate.resize(count);
                const float e=certify?CertifiedBound(vertices,indices,candidate,targetErrorMeters):metric;
                if(e<=targetErrorMeters&&candidate.size()<reduced.size()){
                    reduced=std::move(candidate);group.simplifyMetric=std::max(group.simplifyMetric,e);
                }
            }
        }
        if(certify&&reduced.size()<indices.size()){
            // One row per distinct source/scale/level/result, not per placement.
            static std::set<std::tuple<uint32_t,uint32_t,float,float,float,float,size_t>> reported;
            if(reported.emplace(o.mesh,o.material,o.scale.x,o.scale.y,o.scale.z,targetErrorMeters,reduced.size()).second){
                const float e=CertifiedBound(vertices,indices,reduced,targetErrorMeters);
                char line[384];std::snprintf(line,sizeof(line),
                    "arch_object_candidate mesh=%u material=%u scale=%.5f,%.5f,%.5f budget_m=%.3f bound_m=%.6f triangles_before=%zu triangles_after=%zu\r\n",
                    o.mesh,o.material,o.scale.x,o.scale.y,o.scale.z,targetErrorMeters,e,indices.size()/3,reduced.size()/3);
                DiagnosticLine(line);
            }
        }
        for(auto index:indices)group.exactIndices.push_back(first+index);
        for(auto index:reduced){
            Require(index<vertices.size(),"Invalid architectural simplified index");
            group.candidateIndices.push_back(first+index);
        }
        group.vertices.insert(group.vertices.end(),vertices.begin(),vertices.end());
        group.identities.push_back(o.identity);
        result.exactTriangles+=indices.size()/3;
        result.candidateTriangles+=reduced.size()/3;
        ++result.sources;
    }
    Require(result.sources&&!result.groups.empty(),"Empty architectural aggregate");
    return result;
}

namespace {
struct Glb {
    Json j={{"asset",{{"version","2.0"},{"generator","OASIS architectural aggregate"}}},
        {"scene",0},{"scenes",Json::array({Json{{"nodes",Json::array()}}})},
        {"nodes",Json::array()},{"meshes",Json::array()},{"materials",Json::array()},
        {"bufferViews",Json::array()},{"accessors",Json::array()}};
    std::vector<uint8_t> bin;
    template<class T> uint32_t Access(std::span<const T> values,uint32_t count,
        uint32_t component,const char* type,uint32_t target,Json bounds=Json::object()){
        while(bin.size()%4)bin.push_back(0);
        const auto offset=bin.size();
        const auto* data=reinterpret_cast<const uint8_t*>(values.data());
        bin.insert(bin.end(),data,data+values.size_bytes());
        auto& views=j["bufferViews"];
        const auto view=uint32_t(views.size());
        views.push_back({{"buffer",0},{"byteOffset",offset},{"byteLength",values.size_bytes()},{"target",target}});
        auto& access=j["accessors"];const auto index=uint32_t(access.size());
        Json a={{"bufferView",view},{"componentType",component},{"count",count},{"type",type}};
        a.update(bounds);access.push_back(std::move(a));return index;
    }
    void Write(const std::filesystem::path& path){
        while(bin.size()%4)bin.push_back(0);
        j["buffers"]=Json::array({Json{{"byteLength",bin.size()}}});
        auto json=j.dump();while(json.size()%4)json.push_back(' ');
        Require(28ull+json.size()+bin.size()<=UINT32_MAX,"Architectural GLB size");
        std::ofstream out(path,std::ios::binary|std::ios::trunc);
        const auto word=[&](uint32_t v){out.write(reinterpret_cast<const char*>(&v),4);};
        word(0x46546c67);word(2);word(uint32_t(28+json.size()+bin.size()));
        word(uint32_t(json.size()));word(0x4e4f534a);out.write(json.data(),std::streamsize(json.size()));
        word(uint32_t(bin.size()));word(0x004e4942);
        out.write(reinterpret_cast<const char*>(bin.data()),std::streamsize(bin.size()));
        out.close();Require(bool(out),"Architectural GLB write failed");
    }
};
void WriteRepresentation(const SceneData& scene,const ArchitecturalAggregate& aggregate,
    const std::filesystem::path& file,bool candidate){
    Glb glb;
    for(const auto& group:aggregate.groups){
        const auto& indices=candidate?group.candidateIndices:group.exactIndices;
        // Compact actually used vertices. Engine LH -> glTF RH: invert Z
        // and reverse winding, exactly inverse to the existing importer.
        std::vector<uint32_t> remap(group.vertices.size(),Invalid),outIndices;
        std::vector<float> pos,norm,uv,uv1;
        XMFLOAT3 lo{FLT_MAX,FLT_MAX,FLT_MAX},hi{-FLT_MAX,-FLT_MAX,-FLT_MAX};
        const auto append=[&](uint32_t old){
            auto& id=remap.at(old);if(id!=Invalid){outIndices.push_back(id);return;}
            id=uint32_t(pos.size()/3);outIndices.push_back(id);
            const auto& v=group.vertices[old];
            const XMFLOAT3 p{v.position.x,v.position.y,-v.position.z};
            pos.insert(pos.end(),{p.x,p.y,p.z});norm.insert(norm.end(),{v.normal.x,v.normal.y,-v.normal.z});
            uv.insert(uv.end(),{v.uv.x,v.uv.y});uv1.insert(uv1.end(),{v.uv1.x,v.uv1.y});
            lo={std::min(lo.x,p.x),std::min(lo.y,p.y),std::min(lo.z,p.z)};
            hi={std::max(hi.x,p.x),std::max(hi.y,p.y),std::max(hi.z,p.z)};
        };
        for(size_t i=0;i<indices.size();i+=3){append(indices[i]);append(indices[i+2]);append(indices[i+1]);}
        const auto count=uint32_t(pos.size()/3);
        const auto p=glb.Access<float>(pos,count,5126,"VEC3",34962,{{"min",XYZ(lo)},{"max",XYZ(hi)}});
        const auto n=glb.Access<float>(norm,count,5126,"VEC3",34962);
        const auto u=glb.Access<float>(uv,count,5126,"VEC2",34962);
        const auto u1=glb.Access<float>(uv1,count,5126,"VEC2",34962);
        const auto ix=glb.Access<uint32_t>(outIndices,uint32_t(outIndices.size()),5125,"SCALAR",34963);
        const auto& m=scene.materials[group.material];
        const auto clamp=[](float x){return std::clamp(x,0.f,1.f);};
        const auto name=group.material<scene.materialNames.size()?scene.materialNames[group.material]:"material";
        Json material={{"name",name},{"pbrMetallicRoughness",{
            {"baseColorFactor",Json::array({clamp(m.colorRoughness.x),clamp(m.colorRoughness.y),
                clamp(m.colorRoughness.z),clamp(m.alpha)})},
            {"metallicFactor",clamp(m.emissionMetallic.w)},{"roughnessFactor",clamp(m.colorRoughness.w)}}},
            {"doubleSided",bool(m.doubleSided)},{"emissiveFactor",Json::array({
                clamp(m.emissionMetallic.x),clamp(m.emissionMetallic.y),clamp(m.emissionMetallic.z)})},
            {"extras",{{"oasisMaterial",group.material},{"oasisUnlit",m.unlit},
                {"oasisAlbedoTexture",m.albedo},{"oasisNormalTexture",m.normal},
                {"oasisEmissiveTexture",m.emissive}}}};
        if(m.alphaMode==2u||(group.flags&AlphaBlendObject))material["alphaMode"]="BLEND";
        else if(m.alphaMode==1u){material["alphaMode"]="MASK";material["alphaCutoff"]=clamp(m.cutoff);}
        const auto mi=uint32_t(glb.j["materials"].size());
        glb.j["materials"].push_back(std::move(material));
        const auto mesh=uint32_t(glb.j["meshes"].size());
        glb.j["meshes"].push_back({{"name",name},{"primitives",Json::array({Json{
            {"attributes",{{"POSITION",p},{"NORMAL",n},{"TEXCOORD_0",u},{"TEXCOORD_1",u1}}},
            {"indices",ix},{"material",mi},{"mode",4}}})},
            {"extras",{{"sharedContext",group.context},{"sourceFlags",group.flags}}}});
        const auto node=uint32_t(glb.j["nodes"].size());
        glb.j["nodes"].push_back({{"name",name},{"mesh",mesh}});
        glb.j["scenes"][0]["nodes"].push_back(node);
    }
    glb.Write(file);
}
}
void ExportArchitecturalAggregate(const SceneData& scene,const ArchitecturalAggregate& aggregate,
    const std::filesystem::path& directory,uint64_t building,int level,uint64_t room,uint64_t revision){
    std::filesystem::create_directories(directory);
    WriteRepresentation(scene,aggregate,directory/"room_exact.glb",false);
    WriteRepresentation(scene,aggregate,directory/"room_candidate.glb",true);
    Json manifest={{"building",std::to_string(building)},{"level",level},{"room",std::to_string(room)},
        {"geometryRevision",std::to_string(revision)},{"originEngineMeters",XYZ(aggregate.origin)},
        {"sourceRoutes",aggregate.sources},{"collectiveRoutes",aggregate.groups.size()},
        {"exactTriangles",aggregate.exactTriangles},{"candidateTriangles",aggregate.candidateTriangles},
        {"certifiedErrorMeters",nullptr},{"materialPolicy","factor-only GLB preview; source material IDs retained"},
        {"groups",Json::array()}};
    for(const auto& g:aggregate.groups){
        Json ids=Json::array();for(auto id:g.identities)ids.push_back(std::to_string(id));
        manifest["groups"].push_back({{"material",g.material},{"sourceFlags",g.flags},{"sharedContext",g.context},
            {"sourceIdentities",std::move(ids)},{"exactTriangles",g.exactIndices.size()/3},
            {"candidateTriangles",g.candidateIndices.size()/3},{"simplifierMetric",g.simplifyMetric}});
    }
    std::ofstream out(directory/"room_manifest.json",std::ios::binary|std::ios::trunc);
    out<<manifest.dump(2)<<'\n';out.close();Require(bool(out),"Architectural manifest write failed");
}

// Explicit authoring operation after Install(), before Configure(). The
// normal room/worktop producers are the source of all actual furniture,
// door transforms, lights, decorations and placed GLB parts.
void BuildingSession::ExportFirstArchitecturalOffice(const SceneData& scene,WorldRegistry& world,
    const std::filesystem::path& directory){
    Require(worktop_!=nullptr,"Architectural export requires campus catalog");
    const Buildings::Sector* selected=nullptr;const Buildings::Room* room=nullptr;
    for(const auto& sector:sectors_){
        if(sector->level<0)continue;
        for(const auto& r:sector->rooms){
            if(r.use!=Buildings::Use::Office)continue;
            if(!std::any_of(sector->parts.begin(),sector->parts.end(),[&](const auto& p){
                return p.facade&&p.paneRoom==r.id&&p.material==Buildings::Material::Glass;}))continue;
            selected=sector.get();room=&r;break;
        }
        if(room)break;
    }
    Require(room&&selected,"No authored exterior office found");
    const auto& b=room->bounds;
    const float floor=definition_.Elevation(selected->level),top=definition_.Elevation(selected->level+1);
    const auto origin=Scene({(b.left+b.right)*.5f,floor,(b.front+b.back)*.5f});
    // On the initial install all rooms are resident. Materialize the normal
    // resolved placements, not a synthetic reconstruction of the 27 profiles.
    StreamWorktops(world,origin);
    MarkDiagnosticStartupProgress();
    const auto decor=roomDecor_.find(room->id);
    Require(decor!=roomDecor_.end(),"Office decoration recipe did not publish");
    std::vector<ArchitecturalInput> inputs;
    std::unordered_set<uint64_t> seen;
    const auto add=[&](uint64_t handle,bool context){
        if(!seen.insert(handle).second)return;
        uint32_t index=0;
        const auto* tile=world.Resident().FindResidentOwner(handle,index);
        Require(tile&&index<tile->objects.size(),"Missing architectural resident source");
        const auto& object=tile->objects[index];
        if(object.enabled)inputs.push_back({object,context});
    };
    // Room-owned parts, bound facade panes, and the actual shared structural
    // volumes touching the room. Walls are emitted before a.room is set in
    // BuildingGeometry.cpp; a room-only ID filter would lose its back wall.
    // Context stays tagged: it must not later be retired twice across rooms.
    const float margin=.45f;
    for(const auto& p:selected->parts){
        const bool owned=p.room==room->id||p.paneRoom==room->id;
        const auto& q=p.bounds;
        const bool context=!p.room&&!p.paneRoom&&
            q.hi.x>=b.left-margin/definition_.xScale&&q.lo.x<=b.right+margin/definition_.xScale&&
            q.hi.z>=b.front-margin&&q.lo.z<=b.back+margin&&
            q.hi.y>=floor-.05f&&q.lo.y<=top+.05f;
        if(!owned&&!context)continue;
        const auto found=resident_.find(p.id);
        Require(found!=resident_.end(),"Missing authored office structural part");
        add(found->second.handle,context&&!owned);
    }
    for(auto handle:decor->second.handles)add(handle,false);
    size_t worktopCount=0;
    for(const auto& entry:worktops_)if(entry.second.mount.room==room->id){
        for(auto handle:entry.second.handles)add(handle,false);
        ++worktopCount;
    }
    Require(worktopCount!=0,"Office worktop recipe did not publish");
    // A deliberately conservative exploratory cook target, not an activation
    // threshold and not proof of the 1.1 pixel error contract.
    const auto result=FabricateArchitecturalAggregate(scene,inputs,origin,.10f);
    ExportArchitecturalAggregate(scene,result,directory,definition_.id,selected->level,room->id,geometryRevision_);
}

// The real producers are called once before Graphics::Configure. No camera
// filter is used to build the catalogue; each room's independent residency
// remains authoritative during the benchmark.
void BuildingSession::CollectArchitecturalOwnership(WorldRegistry& world,
    std::unordered_map<uint64_t,uint64_t>& ownership){
    StreamWorktops(world,Spawn().p);
    const auto add=[&](uint64_t handle,uint64_t cohort){
        if(!ownership.emplace(handle,cohort).second)
            throw std::runtime_error("Duplicate architectural source ownership");
    };
    for(const auto& sector:sectors_){
        for(const auto& part:sector->parts){
            const auto found=resident_.find(part.id);
            if(found!=resident_.end())add(found->second.handle,
                part.room?part.room:part.paneRoom?part.paneRoom:0u);
        }
    }
    for(const auto& [room,decor]:roomDecor_)for(auto handle:decor.handles)add(handle,room);
    for(const auto& [host,worktop]:worktops_)for(auto handle:worktop.handles)add(handle,worktop.mount.room);
    MarkDiagnosticStartupProgress();
}

namespace {
// Translation-invariant recipe. Material and every source transform
// component must match; no rounding, approximate mesh or assumed symmetry.
// Canonical sorting removes dependence on handle/publication order.
struct ArchitecturalOccurrence {
    GpuTileKey tile{};
    XMFLOAT3 origin{};
    std::vector<ArchitecturalInput> inputs;
};
struct ArchitecturalComposition {
    uint64_t triangles{},vertices{};
    std::vector<ArchitecturalOccurrence> occurrences;
};
using CompositionKey=std::vector<uint64_t>;
uint32_t FloatKey(float v){return std::bit_cast<uint32_t>(v==0.f?0.f:v);}
uint64_t RelativeKey(float a,float b){
    // The represented input positions are float, but subtract in double.
    // Matching double differences ensures the same translated placement,
    // rather than accepting a quantization collision.
    const double v=double(a)-double(b);
    return std::bit_cast<uint64_t>(v==0.?0.:v);
}
auto SourceOrder(const ArchitecturalInput& in){
    const auto& o=in.object;
    return std::tuple{o.mesh,o.material,o.flags,
        FloatKey(o.scale.x),FloatKey(o.scale.y),FloatKey(o.scale.z),
        FloatKey(o.rotation.x),FloatKey(o.rotation.y),FloatKey(o.rotation.z),FloatKey(o.rotation.w),
        o.position.x,o.position.y,o.position.z};
}
void RegisterComposition(const SceneData& scene,GpuTileKey tile,
    std::vector<ArchitecturalInput> inputs,
    std::map<CompositionKey,ArchitecturalComposition>& catalogue,bool allowSingle=false){
    if(inputs.empty()||(!allowSingle&&inputs.size()<2))return;
    std::sort(inputs.begin(),inputs.end(),[](const auto& a,const auto& b){
        return SourceOrder(a)<SourceOrder(b);
    });
    const auto& anchor=inputs.front().object.position;
    XMFLOAT3 origin{anchor.x,anchor.y,anchor.z};
    CompositionKey key;key.reserve(inputs.size()*13+1);
    key.push_back(inputs.size());
    uint64_t tris=0,verts=0;
    for(const auto& input:inputs){
        const auto& o=input.object;
        key.insert(key.end(),{o.mesh,o.material,o.flags,
            FloatKey(o.scale.x),FloatKey(o.scale.y),FloatKey(o.scale.z),
            FloatKey(o.rotation.x),FloatKey(o.rotation.y),FloatKey(o.rotation.z),FloatKey(o.rotation.w),
            RelativeKey(o.position.x,origin.x),RelativeKey(o.position.y,origin.y),
            RelativeKey(o.position.z,origin.z)});
        const auto& r=scene.meshes.ranges.at(o.mesh);
        tris+=r.indexCount/3;verts+=r.vertexCount;
    }
    auto& composition=catalogue[std::move(key)];
    composition.triangles=tris;composition.vertices=verts;
    composition.occurrences.push_back({tile,origin,std::move(inputs)});
}
}
void PrepareArchitecturalBenchmark(SceneData& scene,WorldRegistry& world,BuildingCampus& campus){
    std::unordered_map<uint64_t,uint64_t> ownership;
    for(const auto& letter:campus.Letters())letter->CollectArchitecturalOwnership(world,ownership);
    const auto& tiles=world.Resident().ResidentTiles();
    const size_t initialVertices=scene.meshes.vertices.size();
    const bool solidMetadata=!scene.triangleSolids.empty();

    // Enumerate recipes before allocating ANY mesh. In addition to complete
    // material groups, consider same-mesh subgroups of mixed compositions.
    // They can repeat even when the room's other furniture varies.
    using Key=std::tuple<uint64_t,uint32_t,uint32_t>;
    std::map<CompositionKey,ArchitecturalComposition> catalogue;
    std::array<std::map<CompositionKey,ArchitecturalComposition>,4> familyCatalogues;
    const bool variants=GetEnvironmentVariableW(L"OASIS_ARCHITECTURAL_VARIANTS",nullptr,0)!=0;
    struct SourceAudit {uint64_t instances{},small140{},small260{};float max140{},max260{},maxDiameter{};};
    std::map<std::pair<uint32_t,uint32_t>,SourceAudit> audit;
    const float facade=campus.Pilot().Scene({0.f,0.f,0.f}).z;
    const float eyeY=campus.LodExtent().z+1.52f;
    uint64_t considered=0,eligible=0;
    for(const auto& [tileKey,tile]:tiles){
        std::map<Key,std::vector<ArchitecturalInput>> groups;
        // Tile keys already encode building and storey. Material/flags
        // remain separate. Every R1 group is contained in an R2 group,
        // every R2 in an R3, and every R3 in an R4. The coarse building
        // representation is distributed over its existing residency tiles.
        using FamilyKey=std::vector<uint64_t>;
        std::array<std::map<FamilyKey,std::vector<ArchitecturalInput>>,4> familyGroups;
        for(const auto& o:tile.objects){
            if(!o.identity||!o.enabled||!(o.flags&BuildingObject)||
               (o.flags&(DynamicObject|DeformedObject|AlphaBlendObject)))continue;
            const auto owner=ownership.find(o.identity);
            if(owner==ownership.end()||o.mesh>=scene.meshes.ranges.size()||
               o.material>=scene.materials.size()||scene.materials[o.material].alphaMode!=0u)continue;
            groups[{owner->second,o.material,o.flags}].push_back({o,false});
            if(variants){
                const uint64_t section=(double(o.position.x)-double(tileKey.x)*TerritorialTileMeters>=TerritorialTileMeters*.5?1u:0u)|
                    (double(o.position.z)-double(tileKey.z)*TerritorialTileMeters>=TerritorialTileMeters*.5?2u:0u);
                FamilyKey key{o.material,o.flags};
                familyGroups[3][key].push_back({o,false}); // R4 building tile
                key.push_back(section);
                familyGroups[2][key].push_back({o,false}); // R3 local section
                key.push_back(owner->second);
                familyGroups[1][key].push_back({o,false}); // R2 room fragment
                // R1 placement cohort: common authored transform within
                // the room. Distinct transforms remain separate sources.
                key.insert(key.end(),{FloatKey(o.position.x),FloatKey(o.position.y),FloatKey(o.position.z),
                    FloatKey(o.rotation.x),FloatKey(o.rotation.y),FloatKey(o.rotation.z),FloatKey(o.rotation.w)});
                familyGroups[0][key].push_back({o,false});
                const auto& b=scene.meshes.ranges[o.mesh].bounds;
                const float scale=std::max({std::abs(o.scale.x),std::abs(o.scale.y),std::abs(o.scale.z)});
                const float radius=b.w*scale;
                const auto center=TransformPoint({b.x,b.y,b.z},XMMatrixScaling(o.scale.x,o.scale.y,o.scale.z)*
                    Matrix(Pose{{o.position.x,o.position.y,o.position.z},{o.rotation.x,o.rotation.y,o.rotation.z,o.rotation.w}}));
                const auto projected=[&](float d){return 2.f*radius*982.f/std::max(.001f,Length(Sub(center,{16.f,eyeY,facade-d}))-radius);};
                auto& a=audit[{o.mesh,o.material}];const float p140=projected(140.f),p260=projected(260.f);
                ++a.instances;a.small140+=p140<=1.1f;a.small260+=p260<=1.1f;
                a.max140=std::max(a.max140,p140);a.max260=std::max(a.max260,p260);
                a.maxDiameter=std::max(a.maxDiameter,2.f*radius);
            }
            ++eligible;
        }
        if(variants)for(size_t family=0;family<familyGroups.size();++family)
            for(auto& [key,inputs]:familyGroups[family])
                RegisterComposition(scene,tileKey,std::move(inputs),familyCatalogues[family],family==0);
        for(auto& [key,inputs]:groups){
            if(inputs.size()<2)continue;
            ++considered;
            std::map<uint32_t,std::vector<ArchitecturalInput>> subgroups;
            for(const auto& input:inputs)subgroups[input.object.mesh].push_back(input);
            if(subgroups.size()>1)for(auto& [mesh,sub]:subgroups)
                RegisterComposition(scene,tileKey,std::move(sub),catalogue);
            RegisterComposition(scene,tileKey,std::move(inputs),catalogue);
        }
        MarkDiagnosticStartupProgress();
    }

    // The first experiment expanded 286k unique source triangles into
    // 24.68M. Admit only repeated recipes, and cap the added catalogue by
    // the existing MG2 source catalogue in all three dimensions. This is
    // an experimental startup admission guard, NOT the target VRAM budget
    // or a camera/quality threshold. Existing source ranges remain intact.
    uint64_t triangleBudget=0,vertexBudget=0,meshBudget=0;
    std::unordered_set<uint32_t> sourceMeshes;
    for(const auto& part:scene.mg2ForestParts){
        if(!sourceMeshes.insert(part.mesh).second)continue;
        const auto& range=scene.meshes.ranges.at(part.mesh);
        triangleBudget+=range.indexCount/3;vertexBudget+=range.vertexCount;++meshBudget;
    }
    std::vector<const ArchitecturalComposition*> ranked;
    uint64_t oneOff=0;
    for(const auto& [key,composition]:catalogue){
        if(composition.occurrences.size()<2){++oneOff;continue;}
        ranked.push_back(&composition);
    }
    const auto merit=[](const ArchitecturalComposition& c){
        return double(c.occurrences.size())*double(c.occurrences.front().inputs.size()-1)/
            double(std::max<uint64_t>(1,c.triangles));
    };
    // Catalogue map order provides deterministic tie-breaking.
    std::stable_sort(ranked.begin(),ranked.end(),[&](auto a,auto b){return merit(*a)>merit(*b);});
    std::unordered_set<uint64_t> covered;
    std::vector<WorldRegistry::ArchitecturalRoute> routes;
    uint64_t triangles=0,vertices=0,children=0,meshes=0,reuse=0,budgetSkipped=0;
    for(const auto* candidate:ranked){
        std::vector<const ArchitecturalOccurrence*> available;
        for(const auto& occurrence:candidate->occurrences){
            if(std::none_of(occurrence.inputs.begin(),occurrence.inputs.end(),[&](const auto& i){
                return covered.contains(i.object.identity);
            }))available.push_back(&occurrence);
        }
        if(available.size()<2)continue;
        if(meshes>=meshBudget||candidate->triangles>triangleBudget-triangles||
           candidate->vertices>vertexBudget-vertices){++budgetSkipped;continue;}
        const auto& representative=*available.front();
        auto exact=FabricateArchitecturalAggregate(scene,representative.inputs,representative.origin,0.f);
        if(exact.groups.size()!=1||exact.sources!=representative.inputs.size()||
           exact.exactTriangles!=candidate->triangles||exact.exactTriangles!=exact.candidateTriangles)
            throw std::runtime_error("Architectural exact composition coverage");
        auto& group=exact.groups.front();
        auto& m=scene.meshes;
        if(m.vertices.size()+group.vertices.size()>UINT32_MAX||
           m.indices.size()+group.exactIndices.size()>UINT32_MAX||m.ranges.size()>=0x7fffffffu)
            throw std::length_error("Architectural geometry address space");
        MeshRange range{};
        range.firstVertex=uint32_t(m.vertices.size());
        range.firstIndex=uint32_t(m.indices.size());
        range.firstMeshlet=uint32_t(m.meshlets.size());
        m.vertices.insert(m.vertices.end(),group.vertices.begin(),group.vertices.end());
        for(auto index:group.exactIndices)m.indices.push_back(range.firstVertex+index);
        FinishRange(m,range);
        const auto mesh=uint32_t(m.ranges.size());
        m.ranges.push_back(range);m.deformations.emplace_back();m.motions.emplace_back();
        if(solidMetadata)scene.triangleSolids.insert(scene.triangleSolids.end(),range.indexCount/3,Invalid);
        scene.mg2ForestParts.push_back({mesh,group.material});
        // One mesh and one MG2 hierarchy, any number of placement routes.
        for(const auto* occurrence:available){
            WorldRegistry::ArchitecturalRoute route{};
            route.tile=occurrence->tile;
            route.children.reserve(occurrence->inputs.size());
            for(const auto& input:occurrence->inputs){
                if(!covered.insert(input.object.identity).second)
                    throw std::runtime_error("Architectural overlapping composition");
                route.children.push_back(input.object);
            }
            const auto origin=occurrence->origin;
            auto& o=route.aggregate;
            o.mesh=mesh;o.material=group.material;o.flags=group.flags;
            o.position=o.previousPosition={origin.x,origin.y,origin.z,1.f};
            o.rotation=o.previousRotation={0,0,0,1};o.scale={1,1,1,0};
            o.cell=0;o.cellX=float((double(route.tile.x)+.5)*TerritorialTileMeters);
            o.cellZ=float((double(route.tile.z)+.5)*TerritorialTileMeters);
            const float dx=origin.x+range.bounds.x-o.cellX,dz=origin.z+range.bounds.z-o.cellZ;
            o.cellRadius=std::hypot(dx,dz)+range.bounds.w;
            o.enabled=1;
            children+=route.children.size();
            routes.push_back(std::move(route));
        }
        ++meshes;reuse+=available.size()-1;
        triangles+=range.indexCount/3;vertices+=range.vertexCount;
        MarkDiagnosticStartupProgress();
    }
    if(scene.meshes.skin.size()>initialVertices)
        throw std::runtime_error("Architectural source skin layout");
    scene.meshes.skin.resize(scene.meshes.vertices.size());
    const auto count=routes.size();
    if(count)world.InstallArchitecturalRoutes(std::move(routes));
    if(variants){
        for(const auto& [key,a]:audit){
            auto name=key.first<scene.meshNodeNames.size()?scene.meshNodeNames[key.first]:std::string("unnamed");
            for(auto& c:name)if(c==' '||c=='\t'||c=='\r'||c=='\n')c='_';
            char line[512];std::snprintf(line,sizeof(line),
                "arch_object_measure mesh=%u material=%u name=%.100s instances=%llu diameter_m_max=%.5f px140_max=%.4f px260_max=%.4f subpixel140=%llu subpixel260=%llu estimated_focal_px=982\r\n",
                key.first,key.second,name.c_str(),(unsigned long long)a.instances,a.maxDiameter,a.max140,a.max260,
                (unsigned long long)a.small140,(unsigned long long)a.small260);
            DiagnosticLine(line);
        }
        // Admit larger cohorts first. A single cooked mesh per family
        // and recipe frees budget formerly consumed by multiple error
        // variants of identical ownership. The original total guards stay.
        uint64_t newTriangles=0,newVertices=0,newMeshes=0,skipped=0,recipeCount=0;
        std::array<uint64_t,9> cooked{},placements{};
        std::vector<WorldRegistry::ArchitecturalRoute> coarseRoutes;
        constexpr std::array<uint64_t,4> cumulativePercent{100,90,70,40};
        const auto familyMerit=[](const ArchitecturalComposition& c){
            const auto n=c.occurrences.front().inputs.size();
            return double(c.occurrences.size())*double(n>1?n-1:1)/
                double(std::max<uint64_t>(1,c.triangles));
        };
        for(size_t reverse=familyCatalogues.size();reverse>0;--reverse){
            const size_t family=reverse-1;
            const auto& recipes=familyCatalogues[family];
            recipeCount+=recipes.size();
            const auto percent=cumulativePercent[family];
            const auto triangleLimit=triangleBudget*percent/100;
            const auto vertexLimit=vertexBudget*percent/100;
            const auto meshLimit=meshBudget*percent/100;
            std::vector<const ArchitecturalComposition*> rankedFamily;
            for(const auto& [key,c]:recipes)rankedFamily.push_back(&c);
            std::stable_sort(rankedFamily.begin(),rankedFamily.end(),[&](auto a,auto b){
                return familyMerit(*a)>familyMerit(*b);
            });
            const float target=ArchitecturalBudgets[family];
            for(const auto* c:rankedFamily){
                if(newMeshes>=meshLimit||newTriangles>=triangleLimit||newVertices>=vertexLimit)break;
                if(c->triangles>triangleBudget||c->vertices>vertexBudget){++skipped;continue;}
                const auto& representative=c->occurrences.front();
                std::vector<WorldRegistry::ArchitecturalVariant> levels;
                XMFLOAT3 center{};float radius=0.f;
                auto candidate=FabricateArchitecturalAggregate(scene,representative.inputs,representative.origin,target,true);
                if(candidate.groups.size()!=1||candidate.exactTriangles!=c->triangles)continue;
                auto& group=candidate.groups.front();
                if(candidate.candidateTriangles>=c->triangles||group.candidateIndices.empty())continue;
                if(group.simplifyMetric>target)continue;
                {
                    XMFLOAT3 lo{FLT_MAX,FLT_MAX,FLT_MAX},hi{-FLT_MAX,-FLT_MAX,-FLT_MAX};
                    for(const auto& v:group.vertices){
                        lo={std::min(lo.x,v.position.x),std::min(lo.y,v.position.y),std::min(lo.z,v.position.z)};
                        hi={std::max(hi.x,v.position.x),std::max(hi.y,v.position.y),std::max(hi.z,v.position.z)};
                    }
                    center=Scale(Add(lo,hi),.5f);radius=Length(Sub(hi,center));
                }
                std::vector<uint32_t> remap(group.vertices.size(),Invalid),indices;
                std::vector<Vertex> compact;indices.reserve(group.candidateIndices.size());
                for(const auto old:group.candidateIndices){
                    auto& id=remap.at(old);if(id==Invalid){id=uint32_t(compact.size());compact.push_back(group.vertices[old]);}
                    indices.push_back(id);
                }
                if(newMeshes>=meshLimit||candidate.candidateTriangles>triangleLimit-newTriangles||
                   compact.size()>vertexLimit-newVertices){++skipped;continue;}
                auto& m=scene.meshes;
                if(m.vertices.size()+compact.size()>UINT32_MAX||m.indices.size()+indices.size()>UINT32_MAX||m.ranges.size()>=0x7fffffffu)
                    throw std::length_error("Architectural variant address space");
                MeshRange range{};range.firstVertex=uint32_t(m.vertices.size());
                range.firstIndex=uint32_t(m.indices.size());range.firstMeshlet=uint32_t(m.meshlets.size());
                m.vertices.insert(m.vertices.end(),compact.begin(),compact.end());
                for(auto index:indices)m.indices.push_back(range.firstVertex+index);
                FinishRange(m,range);const auto mesh=uint32_t(m.ranges.size());
                m.ranges.push_back(range);m.deformations.emplace_back();m.motions.emplace_back();
                if(solidMetadata)scene.triangleSolids.insert(scene.triangleSolids.end(),range.indexCount/3,Invalid);
                scene.mg2ForestParts.push_back({mesh,group.material});
                const auto level=uint32_t(family+1);
                scene.architecturalVariants.emplace(mesh,SceneData::ArchitecturalVariantInfo{group.simplifyMetric,level});
                levels.push_back({mesh,level,group.simplifyMetric});
                ++cooked[level];placements[level]+=c->occurrences.size();
                ++newMeshes;newTriangles+=range.indexCount/3;newVertices+=range.vertexCount;
                char line[512];std::snprintf(line,sizeof(line),
                    "arch_variant_cook mesh=%u level=%u budget_m=%.3f error_m=%.6f source_triangles=%llu triangles=%u children=%zu placements=%zu radius_m=%.5f\r\n",
                    mesh,level,target,group.simplifyMetric,(unsigned long long)c->triangles,range.indexCount/3,
                    representative.inputs.size(),c->occurrences.size(),radius);
                DiagnosticLine(line);
            if(!levels.empty())for(const auto& occurrence:c->occurrences){
                WorldRegistry::ArchitecturalRoute route{};route.tile=occurrence.tile;route.variants=levels;
                for(const auto& input:occurrence.inputs)route.children.push_back(input.object);
                const auto origin=occurrence.origin;route.center=Add(origin,center);route.radius=radius;
                const auto& first=occurrence.inputs.front().object;
                auto& o=route.aggregate;o.mesh=levels.front().mesh;o.material=first.material;
                o.flags=first.flags&~uint32_t(StructuralBoxObject);
                o.position=o.previousPosition={origin.x,origin.y,origin.z,1.f};
                o.rotation=o.previousRotation={0,0,0,1};o.scale={1,1,1,0};
                o.cell=0;o.cellX=float((double(route.tile.x)+.5)*TerritorialTileMeters);
                o.cellZ=float((double(route.tile.z)+.5)*TerritorialTileMeters);
                o.cellRadius=std::hypot(route.center.x-o.cellX,route.center.z-o.cellZ)+radius;
                o.enabled=1;coarseRoutes.push_back(std::move(route));
            }
            MarkDiagnosticStartupProgress();
            }
        }
        const auto coarseCount=coarseRoutes.size();
        if(coarseCount)world.InstallArchitecturalVariants(std::move(coarseRoutes));
        scene.meshes.skin.resize(scene.meshes.vertices.size());
        char line[384];std::snprintf(line,sizeof(line),
            "arch_variant_catalog recipes=%zu routes=%zu meshes=%llu triangles=%llu vertices=%llu budget_skipped=%llu\r\n",
            size_t(recipeCount),coarseCount,(unsigned long long)newMeshes,(unsigned long long)newTriangles,
            (unsigned long long)newVertices,(unsigned long long)skipped);DiagnosticLine(line);
        for(size_t i=1;i<=ArchitecturalBudgets.size();++i){
            std::snprintf(line,sizeof(line),"arch_variant_level level=%zu target_m=%.3f unique=%llu placements=%llu\r\n",
                i,ArchitecturalBudgets[i-1],(unsigned long long)cooked[i],(unsigned long long)placements[i]);DiagnosticLine(line);
        }
    }
    // A zero-hit catalogue is an informative result, not a crash. Keep
    // native source routes and explicitly report that no comparison exists.
    char line[768];
    std::snprintf(line,sizeof(line),
        "terr_architecture_shared considered=%llu eligible=%llu recipes=%llu repeated=%llu one_off=%llu "
        "unique_meshes=%llu groups=%llu reuse=%llu children=%llu routes_saved=%llu "
        "unique_vertices=%llu vertex_budget=%llu unique_triangles=%llu triangle_budget=%llu "
        "mesh_budget=%llu budget_skipped=%llu source_error_m=0 mg2_error_px=1.1 active=%u\r\n",
        (unsigned long long)considered,(unsigned long long)eligible,
        (unsigned long long)catalogue.size(),(unsigned long long)ranked.size(),(unsigned long long)oneOff,
        (unsigned long long)meshes,(unsigned long long)count,(unsigned long long)reuse,
        (unsigned long long)children,(unsigned long long)(children-count),
        (unsigned long long)vertices,(unsigned long long)vertexBudget,
        (unsigned long long)triangles,(unsigned long long)triangleBudget,
        (unsigned long long)meshBudget,(unsigned long long)budgetSkipped,unsigned(count!=0));
    DiagnosticLine(line);
}
}
