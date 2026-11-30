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
    value.enabled=o.enabled?1u:0u;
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
    const std::array<Change,2> changes{{{plant.routes[0],objects[0]},{plant.routes[1],objects[1]}}};
    ApplyBatch(changes,{},{});
    plant.assembly=assembly;
    if(morphology)++plant.morphologyRevision;
    if(transform)++plant.transformRevision;
    if(state)++plant.stateRevision;
    return true;
}
bool WorldRegistry::EraseCanopyPlant(uint64_t identity){
    const auto it=canopyPlants_.find(identity);
    if(it==canopyPlants_.end())return false;
    const auto routes=it->second.routes;
    return EraseBatch(routes)!=0;
}
std::vector<uint64_t> WorldRegistry::ApplyBatch(std::span<const Change> changes,
        std::span<const uint64_t> removed,std::span<const WorldObject> objects,
        std::span<const uint64_t> stableIdentities) {
    if(!stableIdentities.empty()&&stableIdentities.size()!=objects.size())
        Fail("Territorial identity count mismatch");
    if(objects.size()>uint64_t(0x80000000u-nextRenderId_)||
       (stableIdentities.empty()&&objects.size()>(1ull<<63)-nextIdentity_))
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
    if(!stableIdentities.empty())batchIdentities.reserve(objects.size());
    for(size_t i=0;i<objects.size();++i){
        const auto& object=objects[i];
        const auto id=stableIdentities.empty()?identity++:stableIdentities[i];
        if(!stableIdentities.empty()&&(!(id&(1ull<<63))||owners_.contains(id)||
           !batchIdentities.insert(id).second))Fail("Duplicate or invalid territorial identity");
        const auto key=TileOf(object);
        edits[key].added.push_back(Record(object,id,renderId));
        identities.push_back(id);
        moved.emplace_back(id,key);
        ++renderId;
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
        std::erase_if(tile.objects,[&](GpuResidentTileObject& record){
            if(edit.removed.contains(record.identity))return true;
            if(auto patch=edit.patched.find(record.identity);patch!=edit.patched.end())
                record=patch->second;
            return false;
        });
        tile.objects.insert(tile.objects.end(),edit.added.begin(),edit.added.end());
        if(tile.objects.empty())cache_.RemoveTile(key);
        else cache_.UpsertTile(std::move(tile));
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
    const auto updated=Record(object,id,old.renderId);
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
        architecturalRoutes_[route.tile].push_back(std::move(route));
    }
    architecturalCutEnabled_=true;
}
void WorldRegistry::InstallArchitecturalVariants(std::vector<ArchitecturalRoute> routes){
    // H04: siblings must be disjoint, but ancestors intentionally cover
    // the same canonical descendants as finer families.
    std::array<std::unordered_set<uint64_t>,5> owned;
    for(auto& route:routes){
        if(route.children.empty()||route.variants.size()!=1||nextIdentity_>=(1ull<<63)||nextRenderId_>=0x80000000u)
            Fail("Architectural variant installation");
        const auto level=route.variants.front().level;
        if(level==0||level>=owned.size())Fail("Architectural family level");
        for(const auto& child:route.children)
            if(!child.identity||!owned[level].insert(child.identity).second)Fail("Architectural family sibling overlap");
        route.aggregate.identity=nextIdentity_++;route.aggregate.renderId=nextRenderId_++;
        architecturalVariantRoutes_[route.tile].push_back(std::move(route));
    }
    for(auto& [tile,cohorts]:architecturalVariantRoutes_)
        std::stable_sort(cohorts.begin(),cohorts.end(),[](const auto& a,const auto& b){
            return a.variants.front().level>b.variants.front().level;
        });
    if(!architecturalVariantRoutes_.empty())architecturalCutEnabled_=true;
}
void WorldRegistry::SetArchitecturalView(XMFLOAT3 eye,float focal){
    if(architecturalVariantRoutes_.empty()||!std::isfinite(focal)||focal<=0.f)return;
    if(architecturalViewValid_&&Length(Sub(eye,architecturalLastEye_))<.5f&&focal<=architecturalLastFocal_)return;
    architecturalViewValid_=true;architecturalLastEye_=eye;architecturalLastFocal_=focal;
    for(auto& [tile,routes]:architecturalVariantRoutes_)for(auto& route:routes){
        // The whole original source sphere, both eyes and forward motion.
        // Reserve a 1.5m guard for stereo offsets, sampling and approach.
        const float distance=std::max(.001f,Length(Sub(eye,route.center))-route.radius-1.5f);
        int selected=-1;
        for(size_t i=0;i<route.variants.size();++i){
            const auto& variant=route.variants[i];
            const float budget=route.selected==int(i)?1.1f:1.1f*.8f;
            if(variant.error*focal<=budget*distance)selected=int(i);
        }
        if(selected!=route.selected){route.selected=selected;architecturalVariantDirty_.insert(tile);}
    }
}
std::array<uint64_t,9> WorldRegistry::ArchitecturalActiveVariants()const{
    std::array<uint64_t,9> result{};
    for(const auto& [key,counts]:architecturalActive_)for(size_t i=0;i<counts.size();++i)result[i]+=counts[i];
    return result;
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
    const auto& source=cache_.ResidentTiles();
    const bool reset=cache_.ForestTileResetPending();
    if(!reset&&cache_.ForestDirtyTiles().empty()&&architecturalVariantDirty_.empty())return architecturalRenderCut_;
    if(reset){
        architecturalActive_.clear();
        // Retain monotonically increasing topology generations even across
        // complete source resets; GPU leases must never confuse generations.
        std::vector<GpuTileKey> old;
        for(const auto& [key,tile]:architecturalRenderCut_.ResidentTiles())old.push_back(key);
        for(const auto& key:old)architecturalRenderCut_.RemoveTile(key);
    }
    const auto project=[&](GpuTileKey key){
        const auto it=source.find(key);
        if(it==source.end()){architecturalRenderCut_.RemoveTile(key);architecturalActive_.erase(key);return;}
        const auto& tile=it->second;
        GpuResidentTile cut{};cut.key=key;
        std::unordered_set<uint64_t> covered;
        std::array<uint64_t,9> active{};
        const auto coarse=architecturalVariantRoutes_.find(key);
        if(coarse!=architecturalVariantRoutes_.end())for(const auto& route:coarse->second){
            if(route.selected<0)continue;
            bool valid=true;
            for(const auto& child:route.children){
                const auto found=tile.byIdentity.find(child.identity);
                // An admitted ancestor replaces its entire cohort. Never
                // emit a finer representation that overlaps that cut.
                if(covered.contains(child.identity)||found==tile.byIdentity.end()||
                   !SameArchitecturalSource(tile.objects[found->second],child)){valid=false;break;}
            }
            if(!valid)continue;
            auto object=route.aggregate;
            const auto& variant=route.variants.at(size_t(route.selected));object.mesh=variant.mesh;
            for(const auto& child:route.children)
                if(!covered.insert(child.identity).second)Fail("Architectural duplicate coarse coverage");
            cut.objects.push_back(object);++active.at(variant.level);
        }
        const auto alternatives=architecturalRoutes_.find(key);
        if(alternatives!=architecturalRoutes_.end())for(const auto& route:alternatives->second){
            bool valid=true;
            for(const auto& child:route.children){
                const auto found=tile.byIdentity.find(child.identity);
                if(covered.contains(child.identity)||found==tile.byIdentity.end()||!SameArchitecturalSource(tile.objects[found->second],child)){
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
            cut.objects.push_back(route.aggregate);++active[0];
        }
        architecturalActive_[key]=active;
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
    else{
        std::set<GpuTileKey> changed(architecturalVariantDirty_);
        for(const auto& key:cache_.ForestDirtyTiles())changed.insert(key);
        for(const auto& key:changed)project(key);
    }
    architecturalVariantDirty_.clear();
    // Canonical journal is private to this derived cut in benchmark mode;
    // the render consumer acknowledges the derived cache's own journal.
    cache_.CommitForestTiles();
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
