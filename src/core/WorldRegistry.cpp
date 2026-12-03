#include "WorldRegistry.h"
#include "OasisMetric.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <unordered_set>
#include <cstring>
#include <cstdio>

namespace OASIS {
void DiagnosticLine(const char*) noexcept;
namespace {
// Logical spatial cells remain 10m. Expansion canopy groups those cells
// into stable ownership pages; actual GPU storage and PTLAS partitions are
// still allocated independently.
constexpr double CellSize=TerritorialTileMeters;
static int64_t CellCoordinate(double position) {
    if(!std::isfinite(position)||std::abs(position)>1.0e7)
        Fail("World object position outside supported coordinate range");
    return static_cast<int64_t>(std::floor(position/CellSize));
}
static GpuTileKey Key(int64_t cx,int64_t cz,int32_t layer) {
    return {cx,cz,layer};
}
static GpuFloat4 Position(const XMFLOAT3& p) {
    return {p.x,p.y,p.z,1.f};
}
static GpuFloat4 Rotation(const XMFLOAT4& q) {
    return {q.x,q.y,q.z,q.w};
}
static bool Valid(const WorldObject& o) {
    return std::isfinite(o.current.p.x)&&std::isfinite(o.current.p.y)&&
        std::isfinite(o.current.p.z)&&std::isfinite(o.previous.p.x)&&
        std::isfinite(o.previous.p.y)&&std::isfinite(o.previous.p.z)&&
        std::isfinite(o.scale.x)&&std::isfinite(o.scale.y)&&std::isfinite(o.scale.z)&&
        std::isfinite(o.boundRadius)&&o.boundRadius>0.f&&
        o.scale.x!=0.f&&o.scale.y!=0.f&&o.scale.z!=0.f;
}
}
GpuTileKey WorldRegistry::TileOf(const WorldObject& o) {
    const auto x=CellCoordinate(o.current.p.x),z=CellCoordinate(o.current.p.z);
    if(o.tileLayer==ExpansionCanopyTileLayer)return ExpansionCanopyPageKey(x,z);
    return Key(x,z,o.tileLayer);
}
GpuResidentTileObject WorldRegistry::Record(const WorldObject& o,uint64_t id,uint32_t renderId) {
    if(!Valid(o))Fail("World object has invalid pose, scale or bounds");
    const int64_t cx=CellCoordinate(o.current.p.x),cz=CellCoordinate(o.current.p.z);
    const float maxScale=std::max({std::abs(o.scale.x),std::abs(o.scale.y),std::abs(o.scale.z)});
    const float radius=float(CellSize*.7071067811865476)+maxScale*o.boundRadius;
    if(!std::isfinite(radius))Fail("World object cell radius overflow");
    GpuResidentTileObject value{};
    value.identity=id;value.renderId=renderId;
    value.mesh=o.mesh;value.material=o.material;value.flags=o.flags;
    value.position=Position(o.current.p);value.previousPosition=Position(o.previous.p);
    value.rotation=Rotation(o.current.q);value.previousRotation=Rotation(o.previous.q);
    value.scale={o.scale.x,o.scale.y,o.scale.z,0.f};
    value.cell=0;
    value.cellX=float((double(cx)+.5)*CellSize);
    value.cellZ=float((double(cz)+.5)*CellSize);
    value.cellRadius=radius;
    value.woodLodHidden=o.enabled&&o.woodLodHidden;
    value.enabled=o.enabled&&!value.woodLodHidden?1u:0u;
    return value;
}
GpuResidentTile WorldRegistry::CopyTile(GpuTileKey key)const {
    auto it=cache_.ResidentTiles().find(key);
    if(it!=cache_.ResidentTiles().end())return it->second;
    GpuResidentTile tile{};tile.key=key;return tile;
}
uint64_t WorldRegistry::Create(const WorldObject& object) {
    auto ids=CreateBatch(std::span<const WorldObject>(&object,1));
    return ids.front();
}
std::vector<uint64_t> WorldRegistry::CreateBatch(std::span<const WorldObject> objects,std::span<const uint64_t> stableIdentities) {
    return ApplyBatch({}, {}, objects,stableIdentities);
}
void WorldRegistry::CreateCanopyBatch(std::span<const WorldObject> objects,
        std::span<const uint32_t> assemblies,std::span<const uint64_t> stableIdentities){
    if(objects.size()%2u||objects.size()/2u!=assemblies.size())
        Fail("Canopy assembly must own two resident routes");
    canopyPlants_.reserve(canopyPlants_.size()+assemblies.size());
    if(!stableIdentities.empty()){
        if(stableIdentities.size()!=objects.size())Fail("Canopy identity count mismatch");
        for(size_t i=0;i<stableIdentities.size();i+=2)
            if(stableIdentities[i+1]!=stableIdentities[i]+1u)Fail("Canopy route identities must be consecutive");
    }
    const auto ids=CreateBatch(objects,stableIdentities);
    for(size_t i=0;i<assemblies.size();++i){
        const auto root=ids[2*i];
        canopyPlants_.emplace(root,CanopyPlant{root,{root,ids[2*i+1]},assemblies[i]});
    }
}
const CanopyPlant* WorldRegistry::FindCanopyPlant(uint64_t identity)const noexcept{
    const auto it=canopyPlants_.find(identity);
    return it==canopyPlants_.end()?nullptr:&it->second;
}
const GpuResidentTileObject* WorldRegistry::CanopyWoodRecord(uint64_t identity)const noexcept{
    const auto* plant=FindCanopyPlant(identity);
    if(!plant)return nullptr;
    uint32_t index{};
    const auto* tile=cache_.FindResidentOwner(plant->routes[0],index);
    return tile&&index<tile->objects.size()?&tile->objects[index]:nullptr;
}
bool WorldRegistry::SetCanopyWoodHidden(uint64_t identity,bool hidden){
    const auto* plant=FindCanopyPlant(identity);
    const auto* source=CanopyWoodRecord(identity);
    if(!plant||!source)return false;
    if(plant->woodLodProtected)hidden=false;
    if(hidden==source->woodLodHidden)return false;
    // An object already disabled by gameplay is not ours to hide or restore.
    if(!source->enabled&&!source->woodLodHidden)return false;
    auto record=*source;
    record.woodLodHidden=hidden;
    record.enabled=hidden?0u:1u;
    const auto owner=owners_.find(identity);
    return owner!=owners_.end()&&cache_.PatchTileObject(owner->second,identity,record);
}
bool WorldRegistry::SetCanopyFoliageSource(uint64_t identity,const WorldObject& source){
    const auto* plant=FindCanopyPlant(identity);
    if(!plant||plant->woodLodProtected)return false;
    const auto route=plant->routes[1];
    uint32_t index{};
    const auto* tile=cache_.FindResidentOwner(route,index);
    if(!tile||index>=tile->objects.size())return false;
    auto record=tile->objects[index];
    if(!record.enabled||record.identity!=route)return false;
    const float radius=float(CellSize*.7071067811865476)+
        std::max({std::abs(record.scale.x),std::abs(record.scale.y),std::abs(record.scale.z)})*source.boundRadius;
    if(record.mesh==source.mesh&&record.material==source.material&&record.cellRadius==radius)return false;
    // Only render geometry changes. Do not overwrite transform, gameplay
    // state, render ID, plant assembly or morphology revision.
    record.mesh=source.mesh;record.material=source.material;record.cellRadius=radius;
    return cache_.PatchTileObject(tile->key,route,record);
}
void WorldRegistry::ForgetCanopyRoute(uint64_t identity){
    if(canopyPlants_.erase(identity))return;
    if(identity){
        const auto it=canopyPlants_.find(identity-1u);
        if(it!=canopyPlants_.end()&&it->second.routes[1]==identity)canopyPlants_.erase(it);
    }
}
bool WorldRegistry::UpdateCanopyPlant(uint64_t identity,uint32_t assembly,
        const std::array<WorldObject,2>& objects,bool morphology,bool transform,bool state){
    const auto it=canopyPlants_.find(identity);
    if(it==canopyPlants_.end())return false;
    auto& plant=it->second;
    morphology=morphology||plant.assembly!=assembly;
    if((morphology&&plant.morphologyRevision==UINT64_MAX)||
       (transform&&plant.transformRevision==UINT64_MAX)||
       (state&&plant.stateRevision==UINT64_MAX))Fail("Canopy plant revision exhausted");
    auto canonical=objects;
    if(morphology||transform||state){
        plant.woodLodProtected=true;
        canonical[0].woodLodHidden=false;
    }
    const std::array<Change,2> changes{{{plant.routes[0],canonical[0]},{plant.routes[1],canonical[1]}}};
    ApplyBatch(changes,{},{});
    plant.assembly=assembly;
    if(morphology)++plant.morphologyRevision;
    if(transform)++plant.transformRevision;
    if(state)++plant.stateRevision;
    return true;
}
bool WorldRegistry::Matches(uint64_t identity,const WorldObject& object)const{
    uint32_t index{};
    const auto* tile=cache_.FindResidentOwner(identity,index);
    if(!tile)return false;
    const auto& a=tile->objects[index];
    const auto b=Record(object,identity,a.renderId);
    return tile->key==TileOf(object)&&a.mesh==b.mesh&&a.material==b.material&&a.flags==b.flags&&
        a.enabled==b.enabled&&a.woodLodHidden==b.woodLodHidden&&a.cellRadius==b.cellRadius&&
        std::memcmp(&a.position,&b.position,sizeof(GpuFloat4))==0&&
        std::memcmp(&a.previousPosition,&b.previousPosition,sizeof(GpuFloat4))==0&&
        std::memcmp(&a.rotation,&b.rotation,sizeof(GpuFloat4))==0&&
        std::memcmp(&a.previousRotation,&b.previousRotation,sizeof(GpuFloat4))==0&&
        std::memcmp(&a.scale,&b.scale,sizeof(GpuFloat4))==0;
}
void WorldRegistry::ApplyCanopyReconcile(std::span<const Change> changes,
        std::span<const uint64_t> removed,std::span<const WorldObject> added,
        std::span<const uint64_t> identities,std::span<const std::pair<uint64_t,uint32_t>> assemblies){
    canopyPlants_.reserve(canopyPlants_.size()+added.size()/2u);
    for(const auto& [id,assembly]:assemblies){
        if(assembly==Invalid)Fail("Invalid canopy reconcile assembly");
        if(const auto* plant=FindCanopyPlant(id);plant&&
           (plant->morphologyRevision==UINT64_MAX||plant->transformRevision==UINT64_MAX))
            Fail("Canopy plant revision exhausted");
    }
    ApplyBatch(changes,removed,added,identities,{},true);
    for(const auto& [id,assembly]:assemblies){
        if(RenderId(id)==Invalid||RenderId(id+1u)==Invalid)Fail("Incomplete reconciled canopy");
        const auto it=canopyPlants_.find(id);
        if(it==canopyPlants_.end())canopyPlants_.emplace(id,CanopyPlant{id,{id,id+1u},assembly});
        else{
            auto& p=it->second;
            if(p.assembly!=assembly){p.assembly=assembly;++p.morphologyRevision;}
            ++p.transformRevision;
        }
    }
}
bool WorldRegistry::EraseCanopyPlant(uint64_t identity){
    const auto it=canopyPlants_.find(identity);
    if(it==canopyPlants_.end())return false;
    const auto routes=it->second.routes;
    return EraseBatch(routes)!=0;
}
std::vector<uint64_t> WorldRegistry::ApplyBatch(std::span<const Change> changes,
        std::span<const uint64_t> removed,std::span<const WorldObject> objects,
        std::span<const uint64_t> stableIdentities,
        std::span<const RouteIdentity> revived,bool compactRemoved) {
    if(!stableIdentities.empty()&&stableIdentities.size()!=objects.size())
        Fail("Territorial identity count mismatch");
    if(!revived.empty()&&(revived.size()!=objects.size()||!stableIdentities.empty()))
        Fail("Building dormant identity count mismatch");
    size_t fresh=objects.size();
    for(const auto& token:revived)if(token.identity)--fresh;
    if(fresh>uint64_t(0x80000000u-nextRenderId_)||
       (stableIdentities.empty()&&fresh>(1ull<<63)-nextIdentity_))
        Fail("World registry identity range exhausted");

    struct TileEdits {
        std::unordered_set<uint64_t> removed;
        std::unordered_map<uint64_t,GpuResidentTileObject> patched;
        std::vector<GpuResidentTileObject> added;
    };
    std::map<GpuTileKey,TileEdits> edits;
    std::vector<std::pair<uint64_t,GpuTileKey>> moved;
    std::vector<uint64_t> crossing;
    for(uint64_t id:removed){
        if(auto owner=owners_.find(id);owner!=owners_.end())
            edits[owner->second].removed.insert(id);
    }
    for(const auto& change:changes){
        const auto owner=owners_.find(change.identity);
        if(owner==owners_.end())Fail("World batch references an unknown object");
        auto& source=edits[owner->second];
        if(source.removed.contains(change.identity))
            Fail("World batch tries to update a removed object");
        const auto renderId=RenderId(change.identity);
        const auto record=Record(change.object,change.identity,renderId);
        const auto target=TileOf(change.object);
        if(target==owner->second){
            source.patched.insert_or_assign(change.identity,record);
        }else{
            source.removed.insert(change.identity);
            edits[target].added.push_back(record);
            moved.emplace_back(change.identity,target);
            crossing.push_back(change.identity);
        }
    }

    std::vector<uint64_t> identities;
    identities.reserve(objects.size());
    auto identity=nextIdentity_;
    auto renderId=nextRenderId_;
    std::unordered_set<uint64_t> batchIdentities;
    if(!stableIdentities.empty()||!revived.empty())batchIdentities.reserve(objects.size());
    std::unordered_set<uint32_t> revivedRenderIds;
    for(size_t i=0;i<objects.size();++i){
        const auto& object=objects[i];
        const auto token=revived.empty()?RouteIdentity{}:revived[i];
        uint64_t id{};
        uint32_t drawId{};
        if(token.identity){
            if(token.identity>=nextIdentity_||!token.renderId||token.renderId>=nextRenderId_||
               owners_.contains(token.identity)||!batchIdentities.insert(token.identity).second||
               !revivedRenderIds.insert(token.renderId).second)
                Fail("Duplicate or invalid dormant building identity");
            id=token.identity;drawId=token.renderId;
        }else{
            id=stableIdentities.empty()?identity++:stableIdentities[i];
            if(!stableIdentities.empty()&&(!(id&(1ull<<63))||owners_.contains(id)||
               !batchIdentities.insert(id).second))Fail("Duplicate or invalid territorial identity");
            drawId=renderId++;
        }
        const auto key=TileOf(object);
        edits[key].added.push_back(Record(object,id,drawId));
        identities.push_back(id);
        moved.emplace_back(id,key);
    }

    // Remove cross-tile identities before inserting at the destination. The
    // cache indexes their ownership globally, independent of tile order.
    EraseBatchImpl(crossing,false);
    for(auto& [key,edit]:edits){
        if(edit.removed.empty()&&edit.added.empty()){
            for(const auto& [id,record]:edit.patched)cache_.PatchTileObject(key,id,record);
            continue;
        }
        auto tile=CopyTile(key);
        const auto oldSlots=tile.objects.size();
        std::erase_if(tile.objects,[&](GpuResidentTileObject& record){
            if(edit.removed.contains(record.identity)||
               (compactRemoved&&!edit.removed.empty()&&!record.identity))return true;
            if(auto patch=edit.patched.find(record.identity);patch!=edit.patched.end())
                record=patch->second;
            return false;
        });
        tile.objects.insert(tile.objects.end(),edit.added.begin(),edit.added.end());
        if(tile.objects.empty())cache_.RemoveTile(key);
        else{
            // Building-only residency transitions shrink the actual slots.
            // Remove/Upsert issues a fresh monotonic topology generation.
            if(compactRemoved&&!edit.removed.empty()&&tile.objects.size()<oldSlots)
                cache_.RemoveTile(key);
            cache_.UpsertTile(std::move(tile));
        }
    }
    for(uint64_t id:removed){owners_.erase(id);ForgetCanopyRoute(id);}
    for(const auto& [id,key]:moved)owners_.insert_or_assign(id,key);
    nextIdentity_=identity;
    nextRenderId_=renderId;
    return identities;
}
uint32_t WorldRegistry::RenderId(uint64_t identity)const{
    const auto found=owners_.find(identity);
    if(found==owners_.end())return Invalid;
    const auto& tile=cache_.ResidentTiles().at(found->second);
    return tile.objects.at(tile.byIdentity.at(identity)).renderId;
}
bool WorldRegistry::Update(uint64_t id,const WorldObject& object) {
    auto owner=owners_.find(id);if(owner==owners_.end())return false;
    const GpuTileKey oldKey=owner->second,newKey=TileOf(object);
    const auto& oldTile=cache_.ResidentTiles().at(oldKey);
    const auto& old=oldTile.objects.at(oldTile.byIdentity.at(id));
    auto canonical=object;
    if(auto plant=canopyPlants_.find(id);plant!=canopyPlants_.end()){
        plant->second.woodLodProtected=true;canonical.woodLodHidden=false;
    }
    const auto updated=Record(canonical,id,old.renderId);
    if(oldKey==newKey)
        return cache_.PatchTileObject(oldKey,id,updated);
    auto source=CopyTile(oldKey);
    const uint32_t index=source.byIdentity.at(id);
    source.objects.erase(source.objects.begin()+index);
    if(oldTile.byIdentity.size()==1)cache_.RemoveTile(oldKey);
    else cache_.UpsertTile(std::move(source));
    auto target=CopyTile(newKey);
    target.objects.push_back(updated);
    cache_.UpsertTile(std::move(target));
    owner->second=newKey;
    return true;
}
bool WorldRegistry::Erase(uint64_t id) {
    return EraseBatch(std::span<const uint64_t>(&id,1))!=0;
}
uint64_t WorldRegistry::EraseBatch(std::span<const uint64_t> ids) {
    return EraseBatchImpl(ids,true);
}
uint64_t WorldRegistry::EraseBatchImpl(std::span<const uint64_t> ids,bool forgetCanopy) {
    std::map<GpuTileKey,std::unordered_set<uint64_t>> removed;
    for(uint64_t id:ids) {
        auto it=owners_.find(id);
        if(it!=owners_.end())removed[it->second].insert(id);
    }
    uint64_t count=0;
    for(const auto& [key,idsInTile]:removed) {
        auto tile=CopyTile(key);
        std::erase_if(tile.objects,[&](const GpuResidentTileObject& o){
            return idsInTile.contains(o.identity);
        });
        count+=idsInTile.size();
        if(tile.byIdentity.size()==idsInTile.size())cache_.RemoveTile(key);
        else cache_.UpsertTile(std::move(tile));
        for(uint64_t id:idsInTile){owners_.erase(id);if(forgetCanopy)ForgetCanopyRoute(id);}
    }
    return count;
}
void WorldRegistry::SetBenchmarkCampus(bool enabled) {
    if(enabled==benchCampusEnabled_)return;
    if(!enabled){
        std::vector<GpuTileKey> keys;
        for(const auto& [key,tile]:cache_.ResidentTiles()){
            bool campus=false,other=false;
            for(const auto& o:tile.objects)if(o.identity){
                if(o.identity&(1ull<<63))other=true;else campus=true;
            }
            if(!campus)continue;
            if(other)Fail("TERR benchmark mixed campus tile");
            keys.push_back(key);
        }
        benchCampus_.reserve(keys.size());
        for(const auto& key:keys){
            const auto& tile=cache_.ResidentTiles().at(key);
            benchCampus_.push_back(tile);
            for(const auto& o:tile.objects)if(o.identity)owners_.erase(o.identity);
            cache_.RemoveTile(key);
        }
    }else{
        for(auto& tile:benchCampus_){
            if(cache_.ResidentTiles().contains(tile.key))Fail("TERR benchmark campus tile collision");
            for(const auto& o:tile.objects)if(o.identity)
                if(!owners_.emplace(o.identity,tile.key).second)Fail("TERR benchmark campus identity collision");
            cache_.UpsertTile(std::move(tile));
        }
        benchCampus_.clear();
    }
    benchCampusEnabled_=enabled;
}
void WorldRegistry::InstallArchitecturalRoutes(std::vector<ArchitecturalRoute> routes){
    if(architecturalCutEnabled_||routes.empty())Fail("Architectural benchmark route installation");
    std::unordered_set<uint64_t> owned;
    for(auto& route:routes){
        if(route.children.size()<2||!route.aggregate.enabled||
           nextIdentity_>=(1ull<<63)||nextRenderId_>=0x80000000u)
            Fail("Architectural benchmark invalid route");
        for(const auto& child:route.children)
            if(!child.identity||!owned.insert(child.identity).second)
                Fail("Architectural benchmark overlapping ownership");
        // Reserve identities without inserting alternate objects into
        // gameplay ownership. Canonical IDs never collide with render IDs.
        route.aggregate.identity=nextIdentity_++;
        route.aggregate.renderId=nextRenderId_++;
        auto& alternatives=architecturalRoutes_[route.tile];
        architecturalImpactOwners_.emplace(route.aggregate.renderId,
            std::make_pair(route.tile,alternatives.size()));
        alternatives.push_back(std::move(route));
    }
    architecturalCutEnabled_=true;
}
std::span<const GpuResidentTileObject> WorldRegistry::ArchitecturalChildren(uint32_t renderId)const{
    const auto found=architecturalImpactOwners_.find(renderId);
    if(found==architecturalImpactOwners_.end())return {};
    const auto& [tile,index]=found->second;
    return architecturalRoutes_.at(tile).at(index).children;
}
namespace {
bool SameArchitecturalSource(const GpuResidentTileObject& current,const GpuResidentTileObject& source){
    // Publication revisions can change on TERR detach/reattach; compare
    // actual identity, geometry, material and transform, not revision alone.
    return current.enabled&&current.identity==source.identity&&current.mesh==source.mesh&&
        current.material==source.material&&current.flags==source.flags&&
        std::memcmp(&current.position,&source.position,sizeof(GpuFloat4))==0&&
        std::memcmp(&current.rotation,&source.rotation,sizeof(GpuFloat4))==0&&
        std::memcmp(&current.scale,&source.scale,sizeof(GpuFloat4))==0&&
        std::memcmp(&current.previousPosition,&source.previousPosition,sizeof(GpuFloat4))==0&&
        std::memcmp(&current.previousRotation,&source.previousRotation,sizeof(GpuFloat4))==0;
}
}
const GpuSceneCache& WorldRegistry::ArchitecturalRenderCut(){
    if(!architecturalCutEnabled_)return cache_;
    architecturalRenderCut_.SetTileViewer(cache_.TileViewerX(),cache_.TileViewerZ());
    architecturalRenderCut_.SetFloraRevision(cache_.FloraRevision());
    const auto& source=cache_.ResidentTiles();
    const bool reset=cache_.ForestTileResetPending();
    if(!reset&&cache_.ForestDirtyTiles().empty())return architecturalRenderCut_;
    if(reset){
        // Retain monotonically increasing topology generations even across
        // complete source resets; GPU leases must never confuse generations.
        std::vector<GpuTileKey> old;
        for(const auto& [key,tile]:architecturalRenderCut_.ResidentTiles())old.push_back(key);
        for(const auto& key:old)architecturalRenderCut_.RemoveTile(key);
    }else{
        // A canonical batch can move identities between several dirty tiles
        // (including swaps). The derived cache still owns their old routes.
        // Retire departures from ALL dirty origins before projecting any
        // destination, regardless of the dirty set's spatial sort order.
        // Keep untouched tiles and surviving slots; no global cache reset.
        for(const auto& key:cache_.ForestDirtyTiles()){
            const auto prior=architecturalRenderCut_.ResidentTiles().find(key);
            if(prior==architecturalRenderCut_.ResidentTiles().end())continue;
            const auto current=source.find(key);
            if(current==source.end()){
                architecturalRenderCut_.RemoveTile(key);
                continue;
            }
            const auto departed=[&](const GpuResidentTileObject& object){
                if(!object.identity||current->second.byIdentity.contains(object.identity))return false;
                uint32_t index{};
                const auto* owner=cache_.FindResidentOwner(object.identity,index);
                // Architectural aggregate identities have no canonical
                // owner; their normal validity/substitution path is below.
                return owner&&!(owner->key==key);
            };
            if(std::none_of(prior->second.objects.begin(),prior->second.objects.end(),departed))continue;
            GpuResidentTile retained{};retained.key=key;
            for(const auto& object:prior->second.objects)
                if(object.identity&&!departed(object))retained.objects.push_back(object);
            if(retained.objects.empty())architecturalRenderCut_.RemoveTile(key);
            else architecturalRenderCut_.UpsertTile(std::move(retained));
        }
    }
    size_t active=0,descendants=0;
    const auto project=[&](GpuTileKey key){
        const auto it=source.find(key);
        if(it==source.end()){architecturalRenderCut_.RemoveTile(key);return;}
        const auto& tile=it->second;
        GpuResidentTile cut{};cut.key=key;
        std::unordered_set<uint64_t> covered;
        const auto alternatives=architecturalRoutes_.find(key);
        if(alternatives!=architecturalRoutes_.end())for(const auto& route:alternatives->second){
            bool valid=true;
            for(const auto& child:route.children){
                const auto found=tile.byIdentity.find(child.identity);
                if(found==tile.byIdentity.end()||!SameArchitecturalSource(tile.objects[found->second],child)){
                    valid=false;break;
                }
            }
            // Exact union has zero geometric substitution error at any
            // distance. MG2 selects the cluster cut of this collective mesh
            // using its normal projected 1.1 px budget. If a source is absent
            // or altered, use its existing local detailed routes instead.
            if(!valid)continue;
            for(const auto& child:route.children)
                if(!covered.insert(child.identity).second)Fail("Architectural duplicate active coverage");
            cut.objects.push_back(route.aggregate);
            ++active;descendants+=route.children.size();
        }
        for(const auto& o:tile.objects)
            if(o.identity&&!covered.contains(o.identity))cut.objects.push_back(o);
        if(cut.objects.empty()){architecturalRenderCut_.RemoveTile(key);return;}
        const auto prior=architecturalRenderCut_.ResidentTiles().find(key);
        // Upsert normally retains vacant slots to preserve IDs. When the
        // selected cut is smaller, explicitly retire that tile topology so
        // the candidate ranges and DXR leases actually shrink.
        if(prior!=architecturalRenderCut_.ResidentTiles().end()&&
           prior->second.objects.size()>cut.objects.size())
            architecturalRenderCut_.RemoveTile(key);
        architecturalRenderCut_.UpsertTile(std::move(cut));
    };
    if(reset)for(const auto& [key,tile]:source)project(key);
    else for(const auto& key:cache_.ForestDirtyTiles())project(key);
    // The render consumer acknowledges the derived cache's own journal.
    cache_.CommitForestTiles();
    if(!architecturalCutReported_){
        architecturalCutReported_=true;
        char line[192];
        std::snprintf(line,sizeof(line),"freeplay_architecture_cut active_routes=%zu replaced_descendants=%zu installed_routes=%zu\r\n",
            active,descendants,architecturalImpactOwners_.size());
        DiagnosticLine(line);
    }
    return architecturalRenderCut_;
}
RenderContributions WorldRegistry::Contributions()noexcept {
    RenderContributions result{};
    result.context=this;
    result.residentTiles=[](void* ptr)->const GpuSceneCache*{
        return &static_cast<WorldRegistry*>(ptr)->ArchitecturalRenderCut();
    };
    return result;
}
}
