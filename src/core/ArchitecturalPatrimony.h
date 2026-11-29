#pragma once
#include "GpuSceneCache.h"
#include "Mg2Pages.h"
#include "DiskBake.h"
#include <tuple>
#include <memory>
#include <cmath>
#include <algorithm>
#include <limits>
#include <set>
#include <optional>
#include <cstring>
#include <utility>
#include <meshoptimizer.h>

namespace OASIS {
// Explicit semantic room/material ownership. The vegetation grid is not used.
// Opaque rigid dressing and certified static structural boxes are eligible.
// Structural cuts are raster/shadow only: original damage and DXR identities
// remain exact. Glazing and animated/special routes are never substituted.
class ArchitecturalPatrimony {
public:
    enum class Scope:uint8_t {Room,Floor,Section,Building};
    struct Key {
        uint64_t building{},room{};
        int32_t level{};
        uint32_t material{},flags{};
        Scope scope{Scope::Room};
        ArchitecturalKind branch{ArchitecturalKind::RoomDecor};
        bool Structural()const noexcept{
            return branch==ArchitecturalKind::Facade||branch==ArchitecturalKind::RoomPart||branch==ArchitecturalKind::CommonPart;
        }
        bool operator==(const Key&)const=default;
        bool operator<(const Key& b)const noexcept {
            return std::tie(scope,building,branch,level,room,material,flags)<
                   std::tie(b.scope,b.building,b.branch,b.level,b.room,b.material,b.flags);
        }
    };
    static std::optional<Key> Parent(Key k) noexcept {
        switch(k.scope){
        case Scope::Room:k.scope=Scope::Floor;k.room=0;return k;
        case Scope::Floor:k.scope=Scope::Section;k.level=k.level<0?-1:(k.level/4)*4;return k;
        case Scope::Section:k.scope=Scope::Building;k.level=0;return k;
        default:return {};
        }
    }
    struct Placement {
        uint64_t id{},revision{};
        uint32_t mesh{};
        GpuFloat4 position{},rotation{},scale{};
        ArchitecturalRoute owner{};
        bool SameSource(const Placement& b)const noexcept{
            return mesh==b.mesh&&owner==b.owner&&
                std::memcmp(&position,&b.position,sizeof(position))==0&&
                std::memcmp(&rotation,&b.rotation,sizeof(rotation))==0&&
                std::memcmp(&scale,&b.scale,sizeof(scale))==0;
        }
        bool Same(const Placement& b)const noexcept{
            return id==b.id&&revision==b.revision&&SameSource(b);
        }
        bool Matches(const GpuResidentTileObject& o)const noexcept{
            return Same({o.identity,o.revision,o.mesh,o.position,o.rotation,o.scale,o.architecture});
        }
    };
    struct Source {
        Key key;
        std::vector<Placement> placements;
        std::vector<std::shared_ptr<const Source>> children;
        uint64_t sourceRoutes{};
    };
    struct Node {
        std::vector<Placement> placements;
        std::vector<std::shared_ptr<const Node>> children;
        std::shared_ptr<const Source> source;
        uint64_t sourceRoutes{};
        template<class F> bool Visit(F&& visitor)const{
            for(const auto& p:placements)if(!visitor(p))return false;
            for(const auto& child:children)if(!child->Visit(visitor))return false;
            return true;
        }
    };
    using Nodes=std::map<Key,std::shared_ptr<const Node>>;
    struct Cooked {
        std::vector<Vertex> triangles;
        XMFLOAT3 origin{};
        XMFLOAT4 support{}; // world bounds including the entire original source
        XMFLOAT4 bounds{};  // local bounds, conservative for both proxy and source
        float error{};
        uint64_t sourceTriangles{},sourceMeshlets{};
        bool exact{},hit{},written{},fingerprinted{};
        std::array<unsigned char,32> fingerprint{};
    };
    struct MemoEntry {std::shared_ptr<const Source> source;std::shared_ptr<const Cooked> cooked;};
    using Memo=std::map<Key,MemoEntry>;
    static bool Eligible(const GpuResidentTileObject& o) noexcept {
        const auto kind=o.architecture.kind;
        const bool structure=kind==ArchitecturalKind::Facade||kind==ArchitecturalKind::RoomPart||
            kind==ArchitecturalKind::CommonPart;
        const bool dressing=kind==ArchitecturalKind::RoomDecor||kind==ArchitecturalKind::HallDecor||
            kind==ArchitecturalKind::Worktop;
        const uint32_t required=BuildingObject|(structure?uint32_t(StructuralBoxObject):uint32_t(NoCollision));
        const uint32_t allowed=required|NoCollision|NoShadow|NoRayTracing;
        return o.identity&&o.enabled&&o.architecture.building&&
            (structure||(dressing&&o.architecture.room))&&
            (o.flags&required)==required&&!(o.flags&~allowed)&&
            o.scale.x>1.e-6f&&o.scale.y>1.e-6f&&o.scale.z>1.e-6f&&
            std::memcmp(&o.position,&o.previousPosition,sizeof(o.position))==0&&
            std::memcmp(&o.rotation,&o.previousRotation,sizeof(o.rotation))==0;
    }
    const Nodes& Live()const noexcept{return live_;}
    std::shared_ptr<const Source> FindSource(const Key& key)const noexcept{
        const auto it=sources_.find(key);
        return it==sources_.end()?nullptr:it->second;
    }
    std::set<Key> TakeRemovedSources(){
        return std::exchange(removedSources_,{});
    }

    Nodes Refresh(const GpuSceneCache* cache){
        Nodes changes;
        std::set<Key> touched,sourceParents;
        const auto setSource=[&](const Key& key,std::shared_ptr<const Source> source){
            if(source)sources_.insert_or_assign(key,std::move(source));
            else if(sources_.erase(key))removedSources_.insert(key);
            UpdateParent(sourceChildren_,key,sources_.contains(key),sourceParents);
            touched.insert(key);
        };
        const bool sourceChanged=source_!=cache;
        if(sourceChanged){
            for(const auto& [key,source]:sources_)removedSources_.insert(key);
            sources_.clear();
            sourceChildren_.clear();
            sectorKeys_.clear();
        }
        if(!cache||sourceChanged||cache->ArchitecturalResetPending()){
            for(const auto& [key,node]:live_)changes.emplace(key,nullptr);
            live_.clear();
            members_.clear();
            tileMembers_.clear();
            liveChildren_.clear();
            source_=cache;
            if(cache)for(const auto& [key,tile]:cache->ResidentTiles())InsertTile(key,tile,touched);
        }else{
            for(const auto& key:cache->ArchitecturalDirtyTiles())RemoveTile(key,touched);
            for(const auto& key:cache->ArchitecturalDirtyTiles()){
                const auto it=cache->ResidentTiles().find(key);
                if(it!=cache->ResidentTiles().end())InsertTile(key,it->second,touched);
            }
        }
        if(cache){
            const auto refreshSector=[&](const auto& key,const auto& sector){
                std::map<Key,std::vector<Placement>> groups;
                for(const auto& object:sector.structure){
                    const auto group=Group(object);
                    if(group.Structural()&&Eligible(object))groups[group].push_back(Place(object));
                }
                auto& previous=sectorKeys_[key];
                for(const auto& part:previous)
                    if(!groups.contains(part))setSource(part,nullptr);
                previous.clear();
                for(auto& [group,placements]:groups){
                    previous.insert(group);
                    Sort(placements);
                    if(!SameSources(FindSource(group),placements))
                        setSource(group,MakeSource(group,std::move(placements)));
                }
                // Remove sources of rooms deleted in the authored sector.
                for(const auto branch:{ArchitecturalKind::RoomDecor,ArchitecturalKind::Worktop}){
                    const Key first{key.first,0,key.second,0,0,Scope::Room,branch};
                    for(auto it=sources_.lower_bound(first);it!=sources_.end();){
                        const auto part=(it++)->first;
                        if(part.scope!=Scope::Room||part.building!=key.first||
                           part.branch!=branch||part.level!=key.second)break;
                        if(!sector.rooms.contains(part.room))setSource(part,nullptr);
                    }
                }
            };
            if(sourceChanged||cache->ArchitecturalResetPending()){
                for(auto it=sectorKeys_.begin();it!=sectorKeys_.end();){
                    const auto current=it++;
                    if(cache->ArchitecturalSectors().contains(current->first))continue;
                    refreshSector(current->first,GpuSceneCache::ArchitecturalSector{});
                    sectorKeys_.erase(current);
                }
                for(const auto& [key,sector]:cache->ArchitecturalSectors())refreshSector(key,sector);
            }else{
                for(const auto& key:cache->ArchitecturalDirtySectors())
                    refreshSector(key,cache->ArchitecturalSectors().at(key));
            }
        }
        const auto setLive=[&](const Key& key,std::shared_ptr<const Node> node){
            if(node)live_.insert_or_assign(key,node);
            else live_.erase(key);
            changes.insert_or_assign(key,std::move(node));
            UpdateParent(liveChildren_,key,live_.contains(key),touched);
        };
        // Bottom-up order lets a parent bind only a complete authored cut.
        while(!touched.empty()||!sourceParents.empty()){
            const auto key=sourceParents.empty()||
                (!touched.empty()&&*touched.begin()<*sourceParents.begin())?
                *touched.begin():*sourceParents.begin();
            const bool sourceParent=sourceParents.erase(key)!=0;
            touched.erase(key);
            if(sourceParent){
                auto source=std::make_shared<Source>();
                source->key=key;
                if(const auto children=sourceChildren_.find(key);children!=sourceChildren_.end()){
                    for(const auto& child:children->second){
                        const auto& ptr=sources_.at(child);
                        source->children.push_back(ptr);
                        source->sourceRoutes+=ptr->sourceRoutes;
                    }
                }
                const auto previous=FindSource(key);
                if(source->children.empty()){
                    if(previous)setSource(key,nullptr);
                }else if(!previous||previous->children!=source->children){
                    setSource(key,std::move(source));
                }
                touched.erase(key);
            }
            const auto old=live_.find(key);
            auto node=std::make_shared<Node>();
            if(key.scope==Scope::Room){
                const auto members=members_.find(key);
                if(members==members_.end()){
                    if(old!=live_.end())setLive(key,nullptr);
                    continue;
                }
                node->placements.reserve(members->second.size());
                for(const auto& [id,placement]:members->second)node->placements.push_back(placement);
                Sort(node->placements);
                node->sourceRoutes=node->placements.size();
                auto source=FindSource(key);
                bool matches=SameSources(source,node->placements);
                if(!key.Structural()&&!matches){
                    // Keep the dressing source after its first instantiation.
                    source=MakeSource(key,node->placements);
                    setSource(key,source);
                    touched.erase(key);
                    matches=true;
                }
                if(matches)node->source=std::move(source);
                if(old!=live_.end()&&old->second->source==node->source&&
                   old->second->placements.size()==node->placements.size()&&
                   std::equal(node->placements.begin(),node->placements.end(),old->second->placements.begin(),
                        [](const auto& a,const auto& b){return a.Same(b);}))continue;
            }else{
                const auto children=liveChildren_.find(key);
                if(children==liveChildren_.end()){
                    if(old!=live_.end())setLive(key,nullptr);
                    continue;
                }
                for(const auto& child:children->second){
                    const auto& ptr=live_.at(child);
                    node->children.push_back(ptr);
                    node->sourceRoutes+=ptr->sourceRoutes;
                }
                const auto source=FindSource(key);
                if(source&&source->children.size()==node->children.size()&&
                   std::equal(source->children.begin(),source->children.end(),node->children.begin(),
                        [](const auto& authored,const auto& live){return live->source==authored;}))
                    node->source=source;
                if(old!=live_.end()&&old->second->source==node->source&&old->second->children==node->children)continue;
            }
            setLive(key,std::move(node));
        }
        if(cache)cache->CommitArchitecturalChanges();
        return changes;
    }
    // Worker-only. CPU source meshes are immutable for the lifetime of
    // this task; ResetForest joins the catalog worker before clearing them.
    static std::shared_ptr<const Cooked> Cook(const std::shared_ptr<const Source>& node,
        const MeshData& source,uint32_t twoSided,Memo& memo){
        if(const auto it=memo.find(node->key);it!=memo.end()&&it->second.source==node)return it->second.cooked;
        const auto result=node->children.size()==1u?Cook(node->children.front(),source,twoSided,memo):
            std::make_shared<const Cooked>(CookNode(*node,source,twoSided,memo));
        memo.insert_or_assign(node->key,MemoEntry{node,result});
        return result;
    }
private:
    static Cooked CookNode(const Source& node,const MeshData& source,uint32_t twoSided,Memo& memo){
        Cooked result;
        if(!node.sourceRoutes)return result;
        float inheritedError=0.f;
        bool inheritedExact=true;
        if(!node.placements.empty()){
            const auto& first=node.placements.front().position;
            result.origin={first.x,first.y,first.z};
        }else{
            if(node.children.empty())return result;
            const auto first=Cook(node.children.front(),source,twoSided,memo);
            if(first->triangles.empty())return result;
            result.origin=first->origin;
        }
        SceneData assembled;
        assembled.materials.resize(1);
        assembled.materials.front().doubleSided=twoSided;
        auto& dst=assembled.meshes;
        XMFLOAT3 lo{INFINITY,INFINITY,INFINITY},hi{-INFINITY,-INFINITY,-INFINITY};
        for(const auto& o:node.placements){
            if(o.mesh>=source.ranges.size())return {};
            const auto& r=source.ranges[o.mesh];
            result.sourceMeshlets+=r.meshletCount;
            if(!r.indexCount||r.indexCount%3u||!r.vertexCount||
               uint64_t(r.firstVertex)+r.vertexCount>source.vertices.size()||
               uint64_t(r.firstIndex)+r.indexCount>source.indices.size()||
               r.vertexCount>UINT32_MAX-dst.vertices.size()||r.indexCount>UINT32_MAX-dst.indices.size())return {};
            const uint32_t base=uint32_t(dst.vertices.size());
            const auto q=XMVectorSet(o.rotation.x,o.rotation.y,o.rotation.z,o.rotation.w);
            const auto scale=XMVectorSet(o.scale.x,o.scale.y,o.scale.z,1.f);
            const auto offset=XMVectorSet(o.position.x-result.origin.x,o.position.y-result.origin.y,o.position.z-result.origin.z,0.f);
            for(uint32_t n=0;n<r.vertexCount;++n){
                auto v=source.vertices[r.firstVertex+n];
                XMStoreFloat3(&v.position,XMVector3Rotate(XMLoadFloat3(&v.position)*scale,q)+offset);
                XMStoreFloat3(&v.normal,XMVector3Normalize(XMVector3Rotate(XMLoadFloat3(&v.normal)/scale,q)));
                if(!std::isfinite(v.position.x)||!std::isfinite(v.position.y)||!std::isfinite(v.position.z)||
                   !std::isfinite(v.normal.x)||!std::isfinite(v.normal.y)||!std::isfinite(v.normal.z)||
                   !std::isfinite(v.uv.x)||!std::isfinite(v.uv.y)||!std::isfinite(v.uv1.x)||!std::isfinite(v.uv1.y))return {};
                lo={std::min(lo.x,v.position.x),std::min(lo.y,v.position.y),std::min(lo.z,v.position.z)};
                hi={std::max(hi.x,v.position.x),std::max(hi.y,v.position.y),std::max(hi.z,v.position.z)};
                dst.vertices.push_back(v);
            }
            for(uint32_t n=0;n<r.indexCount;++n){
                const auto index=source.indices[r.firstIndex+n];
                if(index<r.firstVertex||index-r.firstVertex>=r.vertexCount)return {};
                dst.indices.push_back(base+index-r.firstVertex);
            }
        }
        if(!node.children.empty()){
            for(const auto& child:node.children){
                const auto cut=Cook(child,source,twoSided,memo);
                if(cut->triangles.empty()||cut->triangles.size()>UINT32_MAX-dst.vertices.size())return {};
                const auto offset=Sub(cut->origin,result.origin);
                const auto c=Sub({cut->support.x,cut->support.y,cut->support.z},result.origin);
                const float r=cut->support.w;
                lo={std::min(lo.x,c.x-r),std::min(lo.y,c.y-r),std::min(lo.z,c.z-r)};
                hi={std::max(hi.x,c.x+r),std::max(hi.y,c.y+r),std::max(hi.z,c.z+r)};
                result.sourceTriangles+=cut->sourceTriangles;
                result.sourceMeshlets+=cut->sourceMeshlets;
                inheritedExact&=cut->exact;
                inheritedError=std::max(inheritedError,cut->error);
                for(auto v:cut->triangles){
                    v.position=Add(v.position,offset);
                    dst.indices.push_back(uint32_t(dst.vertices.size()));dst.vertices.push_back(v);
                }
            }
            // Weld only bit-identical position/normal/UV0/UV1 tuples.
            // Never weld a UV seam or change the authored material.
            std::vector<uint32_t> remap(dst.vertices.size());
            const size_t count=meshopt_generateVertexRemap(remap.data(),dst.indices.data(),dst.indices.size(),
                dst.vertices.data(),dst.vertices.size(),sizeof(Vertex));
            std::vector<Vertex> welded(count);
            meshopt_remapVertexBuffer(welded.data(),dst.vertices.data(),dst.vertices.size(),sizeof(Vertex),remap.data());
            meshopt_remapIndexBuffer(dst.indices.data(),dst.indices.data(),dst.indices.size(),remap.data());
            dst.vertices.swap(welded);
        }else result.sourceTriangles=dst.indices.size()/3u;
        if(dst.indices.empty()||dst.vertices.empty())return {};
        const XMFLOAT3 center{float((double(lo.x)+hi.x)*.5),float((double(lo.y)+hi.y)*.5),float((double(lo.z)+hi.z)*.5)};
        double radius=0.;
        for(const auto& v:dst.vertices){
            const double x=double(v.position.x)-center.x,y=double(v.position.y)-center.y,z=double(v.position.z)-center.z;
            radius=std::max(radius,std::sqrt(x*x+y*y+z*z));
        }
        if(!node.children.empty()){
            // The child proxy vertices may be smaller than their source support.
            // Bound the complete original geometry, not just the simplified mesh.
            for(const auto& child:node.children){
                const auto cut=Cook(child,source,twoSided,memo);
                const auto c=Sub({cut->support.x,cut->support.y,cut->support.z},result.origin);
                const double x=double(c.x)-center.x,y=double(c.y)-center.y,z=double(c.z)-center.z;
                radius=std::max(radius,std::sqrt(x*x+y*y+z*z)+double(cut->support.w));
            }
        }
        // Add conservative floating point slack for world-space translation.
        const float slack=1.e-5f*std::max({1.f,std::abs(result.origin.x),std::abs(result.origin.y),std::abs(result.origin.z),float(radius)});
        result.bounds={center.x,center.y,center.z,std::nextafter(float(radius)+slack,INFINITY)};
        result.support={center.x+result.origin.x,center.y+result.origin.y,center.z+result.origin.z,result.bounds.w+slack};
        if(!std::isfinite(result.bounds.w))return {};
        // Cache the actual reduced cut, not the registry identity or camera pose.
        // Hash the fully transformed source, topology and simplifier policy.
        DiskBake::Hash hash;
        const uint64_t vertices=dst.vertices.size(),indices=dst.indices.size();
        std::filesystem::path path;
        // Structural leaf geometry is kept exact so it can seed Hi-Z.
        const uint32_t policy=node.key.Structural()? (node.key.scope==Scope::Room?1u:2u):0u;
        const uint32_t version=3u;
        if(node.sourceRoutes>=2u&&hash.Add(&version,sizeof(version))&&hash.Add(&policy,sizeof(policy))&&
           hash.Add(&twoSided,sizeof(twoSided))&&hash.Add(&vertices,sizeof(vertices))&&hash.Add(&indices,sizeof(indices))&&
           hash.Add(dst.vertices.data(),dst.vertices.size()*sizeof(Vertex))&&
           hash.Add(dst.indices.data(),dst.indices.size()*sizeof(uint32_t))&&hash.Finish(result.fingerprint)){
            result.fingerprinted=true;
            std::string sig;constexpr char hex[]="0123456789abcdef";
            for(const auto byte:result.fingerprint){sig+=hex[byte>>4];sig+=hex[byte&15];}
            if(policy!=1u)path=DiskBake::Key(L"architectural-patrimony",("lod25-clod-root-v3/"+sig).c_str(),{});
        }
        const auto exact=[&]{
            result.triangles.clear();result.triangles.reserve(dst.indices.size());
            for(const auto index:dst.indices)result.triangles.push_back(dst.vertices[index]);
        };
        if(!path.empty()){
            DiskBake::Reader io(path);
            if(io.Pod(result.error)&&io.Vec(result.triangles)&&io.Finish()&&
                std::isfinite(result.error)&&result.error>=0.f&&
                result.triangles.size()%3u==0u&&result.triangles.size()<dst.indices.size()&&
                (!result.triangles.empty()||result.error==0.f)){
                result.exact=result.triangles.empty()&&inheritedExact;
                if(result.triangles.empty())exact();
                result.error+=inheritedError+slack;result.hit=true;return result;
            }
            result.triangles.clear();result.error=0.f;
        }
        // A single instance cannot replace several routes. Its exact source
        // still participates in its parent's reduction, without a new DAG.
        if(node.sourceRoutes>=2u&&policy!=1u){
            if(!Mg2Pages::BakeArchitecturalRoot(dst,twoSided,node.key.Structural(),result.triangles,result.error)||
               result.triangles.size()>=dst.indices.size()){
                result.triangles.clear();result.error=0.f;
            }
        }
        // An empty cached cut is a proven non-reduction, not missing source.
        if(!path.empty()){
            DiskBake::Writer io(path);
            result.written=io.Pod(result.error)&&io.Vec(result.triangles)&&io.Finish();
        }
        result.exact=result.triangles.empty()&&inheritedExact;
        if(result.triangles.empty())exact();
        result.error+=inheritedError+slack;
        return result;
    }
    using ParentIndex=std::map<Key,std::set<Key>>;

    static Key Group(const GpuResidentTileObject& object)noexcept{
        const auto& owner=object.architecture;
        const auto branch=owner.kind==ArchitecturalKind::HallDecor?ArchitecturalKind::RoomDecor:owner.kind;
        return {owner.building,owner.room,owner.level,object.material,object.flags,Scope::Room,branch};
    }
    static Placement Place(const GpuResidentTileObject& object)noexcept{
        return {object.identity,object.revision,object.mesh,object.position,object.rotation,object.scale,
                object.architecture};
    }
    static void Sort(std::vector<Placement>& placements){
        std::sort(placements.begin(),placements.end(),[](const auto& a,const auto& b){
            return std::tie(a.owner.kind,a.owner.source,a.owner.subroute,a.mesh,a.id)<
                   std::tie(b.owner.kind,b.owner.source,b.owner.subroute,b.mesh,b.id);
        });
    }
    static bool SameSources(const std::shared_ptr<const Source>& source,const std::vector<Placement>& placements){
        return source&&source->placements.size()==placements.size()&&
            std::equal(source->placements.begin(),source->placements.end(),placements.begin(),
                [](const auto& a,const auto& b){return a.SameSource(b);});
    }
    static std::shared_ptr<const Source> MakeSource(const Key& key,std::vector<Placement> placements){
        for(auto& placement:placements)placement.id=placement.revision=0;
        const auto count=placements.size();
        return std::make_shared<const Source>(Source{key,std::move(placements),{},count});
    }
    static void UpdateParent(ParentIndex& index,const Key& key,bool present,std::set<Key>& touched){
        if(const auto upper=Parent(key)){
            if(present)index[*upper].insert(key);
            else if(auto it=index.find(*upper);it!=index.end()){
                it->second.erase(key);
                if(it->second.empty())index.erase(it);
            }
            touched.insert(*upper);
        }
    }
    void RemoveTile(const GpuTileKey& key,std::set<Key>& touched){
        const auto found=tileMembers_.find(key);
        if(found==tileMembers_.end())return;
        for(const auto& [group,id]:found->second){
            auto& members=members_.at(group);
            members.erase(id);
            if(members.empty())members_.erase(group);
            touched.insert(group);
        }
        tileMembers_.erase(found);
    }
    void InsertTile(const GpuTileKey& key,const GpuResidentTile& tile,std::set<Key>& touched){
        if(!tile.architecturalRoutes)return;
        std::vector<std::pair<Key,uint64_t>> owned;
        for(const auto& object:tile.objects){
            if(!Eligible(object))continue;
            const auto group=Group(object);
            if(!members_[group].emplace(object.identity,Place(object)).second)
                Fail("LOD25 duplicate architectural route");
            owned.emplace_back(group,object.identity);
            touched.insert(group);
        }
        if(!owned.empty())tileMembers_.emplace(key,std::move(owned));
    }

    const GpuSceneCache* source_{};
    Nodes live_;
    std::map<Key,std::shared_ptr<const Source>> sources_;
    std::set<Key> removedSources_;
    std::map<GpuSceneCache::ArchitecturalSectorKey,std::set<Key>> sectorKeys_;
    std::map<Key,std::map<uint64_t,Placement>> members_;
    std::map<GpuTileKey,std::vector<std::pair<Key,uint64_t>>> tileMembers_;
    ParentIndex liveChildren_,sourceChildren_;
};
}
