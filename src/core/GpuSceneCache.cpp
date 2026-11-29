#include "GpuSceneCache.h"
#include "Core.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <utility>

namespace OASIS {
void GpuSceneCache::RefreshGeneration() {
    uint64_t hash=1469598103934665603ull;
    const auto* bytes=reinterpret_cast<const uint8_t*>(instances_.data());
    for(size_t i=0;i<instances_.size()*sizeof(GpuInstance);++i){hash^=bytes[i];hash*=1099511628211ull;}
    contentGeneration_=hash?hash:1ull;
}

void GpuSceneCache::Reset() {
    instances_.clear();
    ClearTileRecords();
    architecturalSectors_.clear();
    architecturalDirtySectors_.clear();
    nextTileTopologyGeneration_=0;
    for (auto& ranges : pending_) ranges.clear();
    stats_ = {};
    contentGeneration_ = 0;
}

void GpuSceneCache::Replace(std::vector<GpuInstance> instances) {
    instances_ = std::move(instances);
    for (auto& ranges : pending_) {
        ranges.clear();
        if (!instances_.empty()) ranges.push_back({0, uint32_t(instances_.size())});
    }
    RefreshGeneration();
    ++stats_.replacements;
    stats_.replacementBytes += uint64_t(instances_.size()) * sizeof(GpuInstance);
}

namespace {
uint64_t HashShadowPart(uint64_t hash,const void* bytes,size_t count){
    const auto* p=static_cast<const uint8_t*>(bytes);
    for(size_t i=0;i<count;++i){hash^=p[i];hash*=1099511628211ull;}
    return hash;
}
template<class T>uint64_t HashShadowPart(uint64_t hash,const T& value){
    return HashShadowPart(hash,&value,sizeof(value));
}
void UpdateShadowCell(GpuResidentTile& tile,uint32_t cell){
    uint64_t key=1469598103934665603ull;
    uint32_t casters=0;
    auto& volume=tile.shadowVolumes[cell];
    volume.radius=0.f;
    volume.materials.clear();
    const bool canopyPage=tile.key.layer==ExpansionCanopyTileLayer;
    if(canopyPage){
        // Shadow/probe consumers see one conservative volume per owner page.
        // The per-instance 10m sector and geometry stay unchanged.
        volume.x=float((double(tile.key.x)+.5*double(ExpansionCanopyPageCells))*TerritorialTileMeters);
        volume.z=float((double(tile.key.z)+.5*double(ExpansionCanopyPageCells))*TerritorialTileMeters);
    }
    for(uint64_t identity:tile.cellObjects[cell]){
        const auto found=tile.byIdentity.find(identity);
        if(found==tile.byIdentity.end())Fail("Resident shadow cell has unknown object identity");
        const auto& o=tile.objects[found->second];
        if(!o.enabled||(o.flags&(DynamicObject|DeformedObject|NoShadow)))continue;
        ++casters;
        if(canopyPage){
            const double distance=std::hypot(double(o.cellX)-volume.x,double(o.cellZ)-volume.z);
            const float reach=std::nextafter(float(distance+double(o.cellRadius)),std::numeric_limits<float>::infinity());
            volume.radius=std::max(volume.radius,reach);
        }else{
            volume.x=o.cellX;
            volume.z=o.cellZ;
            volume.radius=std::max(volume.radius,o.cellRadius);
        }
        volume.materials.push_back(o.material);
        key=HashShadowPart(key,o.identity);
        key=HashShadowPart(key,o.mesh);
        key=HashShadowPart(key,o.material);
        key=HashShadowPart(key,o.flags);
        key=HashShadowPart(key,o.position);
        key=HashShadowPart(key,o.previousPosition);
        key=HashShadowPart(key,o.rotation);
        key=HashShadowPart(key,o.previousRotation);
        key=HashShadowPart(key,o.scale);
    }
    std::sort(volume.materials.begin(),volume.materials.end());
    volume.materials.erase(std::unique(volume.materials.begin(),volume.materials.end()),
                           volume.materials.end());
    const uint64_t signature=casters?key:0ull;
    if(signature!=tile.shadowCellSignatures[cell]){
        if(tile.shadowCellRevisions[cell]==UINT64_MAX)
            Fail("Resident shadow cell revision exhausted");
        ++tile.shadowCellRevisions[cell];
    }
    tile.shadowCellSignatures[cell]=signature;
    tile.shadowCasterCounts[cell]=casters;
}
void ChangeTileUsage(GpuResidentTile& tile,const GpuResidentTileObject& o,bool add){
    auto adjust=[&](uint32_t& count){
        if(add){
            if(count==UINT32_MAX)Fail("Resident tile usage counter exhausted");
            ++count;
        }else{
            if(!count)Fail("Resident tile usage counter underflow");
            --count;
        }
    };
    if(o.architecture.kind!=ArchitecturalKind::None)adjust(tile.architecturalRoutes);
    if(add)adjust(tile.materialCounts[o.material]);
    else{
        auto it=tile.materialCounts.find(o.material);
        if(it==tile.materialCounts.end())Fail("Resident tile material usage missing");
        adjust(it->second);
        if(!it->second)tile.materialCounts.erase(it);
    }
    if(o.flags&DeformedObject){
        if(add){
            auto& use=tile.deformableMeshes[o.mesh];
            adjust(use.total);
            if(!(o.flags&NoRayTracing))adjust(use.ray);
        }else{
            auto it=tile.deformableMeshes.find(o.mesh);
            if(it==tile.deformableMeshes.end())
                Fail("Resident tile deformation usage missing");
            adjust(it->second.total);
            if(!(o.flags&NoRayTracing))adjust(it->second.ray);
            if(!it->second.total)tile.deformableMeshes.erase(it);
        }
    }
}
bool SameResidentState(const GpuResidentTileObject& a,const GpuResidentTileObject& b){
    return a.renderId==b.renderId&&a.mesh==b.mesh&&a.material==b.material&&
        a.flags==b.flags&&a.cell==b.cell&&
        a.cellX==b.cellX&&a.cellZ==b.cellZ&&a.cellRadius==b.cellRadius&&
        a.enabled==b.enabled&&a.architecture==b.architecture&&
        std::memcmp(&a.position,&b.position,sizeof(GpuFloat4))==0&&
        std::memcmp(&a.previousPosition,&b.previousPosition,sizeof(GpuFloat4))==0&&
        std::memcmp(&a.rotation,&b.rotation,sizeof(GpuFloat4))==0&&
        std::memcmp(&a.previousRotation,&b.previousRotation,sizeof(GpuFloat4))==0&&
        std::memcmp(&a.scale,&b.scale,sizeof(GpuFloat4))==0;
}
}

// All mutation paths use the existing per-owner usage tables. No second
// instance registry, no frame-time traversal, and no visibility policy here.
void GpuSceneCache::ChangeResidentUsage(const GpuResidentTile& tile,bool add){
    auto adjust=[&](uint64_t& total,uint64_t amount){
        if(add){
            if(amount>UINT64_MAX-total)Fail("Resident summary counter overflow");
            total+=amount;
        }else{
            if(amount>total)Fail("Resident summary counter underflow");
            total-=amount;
        }
    };
    adjust(residentSlotCount_,tile.objects.size());
    auto materials=[&](auto& counts){
        for(const auto& [material,count]:tile.materialCounts){
            if(!count)continue;
            if(add)adjust(counts[material],count);
            else{
                auto it=counts.find(material);
                if(it==counts.end())Fail("Resident summary material missing");
                adjust(it->second,count);
                if(!it->second)counts.erase(it);
            }
        }
    };
    materials(residentMaterials_);
    if(tile.key.layer<64)materials(residentNonCampusMaterials_);
    for(const auto& [mesh,use]:tile.deformableMeshes){
        if(!use.total)continue;
        if(add){
            auto& sum=residentDeformableMeshes_[mesh];
            adjust(sum.total,use.total);
            adjust(sum.ray,use.ray);
        }else{
            auto it=residentDeformableMeshes_.find(mesh);
            if(it==residentDeformableMeshes_.end())Fail("Resident summary deformation missing");
            adjust(it->second.total,use.total);
            adjust(it->second.ray,use.ray);
            if(!it->second.total){
                if(it->second.ray)Fail("Resident summary ray usage without geometry");
                residentDeformableMeshes_.erase(it);
            }
        }
    }
}

void GpuSceneCache::UpsertTile(GpuResidentTile tile) {
    if(tile.objects.size()>UINT32_MAX)Fail("GPU resident tile object count exhausted");
    auto previous=residentTiles_.find(tile.key);
    tile.byIdentity.clear();
    tile.byRenderId.clear();
    tile.materialCounts.clear();tile.architecturalRoutes=0;
    tile.deformableMeshes.clear();
    for(auto& cell:tile.cellObjects)cell.clear();
    if(previous!=residentTiles_.end()){
        const auto& old=previous->second;
        std::vector<GpuResidentTileObject> slots(old.objects.size());
        for(auto& slot:slots)slot.enabled=0;
        std::vector<GpuResidentTileObject> added;
        for(const auto& object:tile.objects){
            if(!object.identity)continue;
            const auto found=old.byIdentity.find(object.identity);
            if(found==old.byIdentity.end())added.push_back(object);
            else{
                auto& slot=slots[found->second];
                if(slot.identity)Fail("GPU resident tile has duplicate 64-bit object identity");
                slot=object;
            }
        }
        auto next=added.begin();
        for(auto& slot:slots)
            if(!slot.identity&&next!=added.end())slot=*next++;
        slots.insert(slots.end(),next,added.end());
        tile.objects=std::move(slots);
    }
    const bool topologyChanged=previous==residentTiles_.end()||
        previous->second.objects.size()!=tile.objects.size();
    bool changed=topologyChanged;
    if(previous!=residentTiles_.end()){
        tile.shadowCellSignatures=previous->second.shadowCellSignatures;
        tile.shadowCellRevisions=previous->second.shadowCellRevisions;
    }
    if(topologyChanged){
        if(nextTileTopologyGeneration_==UINT64_MAX)
            Fail("Resident tile topology generation exhausted");
        tile.topologyGeneration=++nextTileTopologyGeneration_;
        tile.modifiedIndices.resize(tile.objects.size());
        for(uint32_t i=0;i<tile.objects.size();++i)tile.modifiedIndices[i]=i;
        tile.modifiedFlags.assign(tile.objects.size(),1u);
        for(uint32_t slot=0;slot<3;++slot){
            tile.rayModifiedIndices[slot]=tile.modifiedIndices;
            tile.rayModifiedFlags[slot].assign(tile.objects.size(),1u);
        }
    }else{
        tile.topologyGeneration=previous->second.topologyGeneration;
        tile.modifiedIndices=previous->second.modifiedIndices;
        tile.modifiedFlags=previous->second.modifiedFlags;
        tile.rayModifiedIndices=previous->second.rayModifiedIndices;
        tile.rayModifiedFlags=previous->second.rayModifiedFlags;
    }
    for(uint32_t i=0;i<tile.objects.size();++i){
        auto& object=tile.objects[i];
        const auto* old=previous!=residentTiles_.end()&&i<previous->second.objects.size()?
            &previous->second.objects[i]:nullptr;
        if(old&&old->identity==object.identity&&
           (!object.identity||SameResidentState(*old,object)))object.revision=old->revision;
        else{
            if(old&&old->revision==UINT64_MAX)Fail("GPU resident object revision exhausted");
            object.revision=old?old->revision+1:1;
            changed=true;
            if(!tile.modifiedFlags[i]){
                tile.modifiedFlags[i]=1;
                tile.modifiedIndices.push_back(i);
            }
            for(uint32_t slot=0;slot<FrameSlots;++slot)
                if(!tile.rayModifiedFlags[slot][i]){
                    tile.rayModifiedFlags[slot][i]=1;
                    tile.rayModifiedIndices[slot].push_back(i);
                }
        }
        if(!object.identity)continue;
        if(object.cell>=GpuResidentTile::Cells)
            Fail("GPU resident tile has invalid spatial cell");
        if(!tile.byIdentity.emplace(object.identity,i).second)
            Fail("GPU resident tile has duplicate 64-bit object identity");
        if(!tile.byRenderId.emplace(object.renderId,object.identity).second)
            Fail("GPU resident tile has collision in 32-bit render IDs");
        const auto identityOwner=residentIdentityOwners_.find(object.identity);
        if(identityOwner!=residentIdentityOwners_.end()&&!(identityOwner->second==tile.key))
            Fail("GPU resident tiles have colliding 64-bit object identities");
        const auto renderOwner=residentRenderOwners_.find(object.renderId);
        if(renderOwner!=residentRenderOwners_.end()&&!(renderOwner->second==tile.key))
            Fail("GPU resident tiles have colliding 32-bit render IDs");
        tile.cellObjects[object.cell].push_back(object.identity);
        ChangeTileUsage(tile,object,true);
    }
    if(previous!=residentTiles_.end()){
        if(previous->second.objects.size()!=tile.objects.size())changed=true;
        if(changed){
            if(previous->second.revision==UINT64_MAX)Fail("GPU resident tile revision exhausted");
            tile.revision=previous->second.revision+1;
        }else tile.revision=previous->second.revision;
    }else tile.revision=1;
    for(uint32_t cell=0;cell<GpuResidentTile::Cells;++cell)
        UpdateShadowCell(tile,cell);
    if(previous!=residentTiles_.end())for(const auto& object:previous->second.objects){
        residentIdentityOwners_.erase(object.identity);
        residentRenderOwners_.erase(object.renderId);
    }
    for(const auto& object:tile.objects)if(object.identity){
        residentIdentityOwners_.emplace(object.identity,tile.key);
        residentRenderOwners_.emplace(object.renderId,tile.key);
    }
    if(changed){
        if(previous!=residentTiles_.end())ChangeResidentUsage(previous->second,false);
        ChangeResidentUsage(tile,true);
        forestDirtyTiles_.insert(tile.key);
        forestAdmissionDirtyTiles_.insert(tile.key);
        if(tile.architecturalRoutes||(previous!=residentTiles_.end()&&previous->second.architecturalRoutes))
            architecturalDirtyTiles_.insert(tile.key);
    }
    residentTiles_.insert_or_assign(tile.key,std::move(tile));
}

bool GpuSceneCache::PatchTileObject(GpuTileKey key,uint64_t identity,
                                   const GpuResidentTileObject& value){
    auto found=residentTiles_.find(key);
    if(found==residentTiles_.end())Fail("GPU resident tile patch for missing key");
    auto& tile=found->second;
    auto pos=tile.byIdentity.find(identity);
    if(pos==tile.byIdentity.end())Fail("GPU resident tile patch for missing identity");
    auto& object=tile.objects[pos->second];
    if(object.identity!=value.identity||object.renderId!=value.renderId||
       value.cell>=GpuResidentTile::Cells)
        Fail("GPU resident tile patch has invalid identity or cell");
    if(SameResidentState(object,value))return false;
    if(object.revision==UINT64_MAX||tile.revision==UINT64_MAX)
        Fail("GPU resident tile revision exhausted");
    const uint64_t nextRevision=object.revision+1;
    if(object.architecture.kind!=ArchitecturalKind::None||value.architecture.kind!=ArchitecturalKind::None)
        architecturalDirtyTiles_.insert(key);
    const uint32_t previousCell=object.cell;
    if(previousCell!=value.cell){
        std::erase(tile.cellObjects[previousCell],identity);
        auto& members=tile.cellObjects[value.cell];
        members.push_back(identity);
    }
    // A transform-only patch does not change any usage summary.
    const bool usageChanged=object.material!=value.material||
        ((object.flags^value.flags)&DeformedObject)!=0||
        ((object.flags&DeformedObject)!=0&&
         (object.mesh!=value.mesh||((object.flags^value.flags)&NoRayTracing)!=0));
    if(usageChanged)ChangeResidentUsage(tile,false);
    ChangeTileUsage(tile,object,false);
    object=value;object.revision=nextRevision;
    ChangeTileUsage(tile,object,true);
    if(usageChanged)ChangeResidentUsage(tile,true);
    ++tile.revision;
    for(uint32_t slot=0;slot<3;++slot)
        if(!tile.rayModifiedFlags[slot][pos->second]){
            tile.rayModifiedFlags[slot][pos->second]=1u;
            tile.rayModifiedIndices[slot].push_back(pos->second);
        }
    if(!tile.modifiedFlags[pos->second]){
        tile.modifiedFlags[pos->second]=1u;
        tile.modifiedIndices.push_back(pos->second);
    }
    if(previousCell!=object.cell)UpdateShadowCell(tile,previousCell);
    UpdateShadowCell(tile,object.cell);
    forestDirtyTiles_.insert(key);
    forestAdmissionDirtyTiles_.insert(key);
    return true;
}

const GpuResidentTile* GpuSceneCache::FindResidentOwner(uint64_t identity,uint32_t& index) const noexcept{
    const auto owner=residentIdentityOwners_.find(identity);
    if(owner==residentIdentityOwners_.end())return nullptr;
    const auto tile=residentTiles_.find(owner->second);
    if(tile==residentTiles_.end())return nullptr;
    const auto object=tile->second.byIdentity.find(identity);
    if(object==tile->second.byIdentity.end()||object->second>=tile->second.objects.size())return nullptr;
    index=object->second;
    return &tile->second;
}
void GpuSceneCache::RemoveTile(GpuTileKey key){

    const auto found=residentTiles_.find(key);
    if(found==residentTiles_.end())return;
    for(const auto& object:found->second.objects){
        residentIdentityOwners_.erase(object.identity);
        residentRenderOwners_.erase(object.renderId);
    }
    ChangeResidentUsage(found->second,false);
    forestDirtyTiles_.insert(key);
    forestAdmissionDirtyTiles_.insert(key);
    if(found->second.architecturalRoutes)
        architecturalDirtyTiles_.insert(key);
    residentTiles_.erase(found);
}

void GpuSceneCache::CommitTileChanges(GpuTileKey key,uint64_t topologyGeneration,
    std::span<const std::pair<uint32_t,uint64_t>> updates) const {
    const auto found=residentTiles_.find(key);
    if(found==residentTiles_.end()||
       found->second.topologyGeneration!=topologyGeneration)return;
    const auto& tile=found->second;
    for(const auto& [index,revision]:updates){
        if(index>=tile.objects.size()||index>=tile.modifiedFlags.size())
            Fail("Resident tile acknowledgement index out of range");

        if(tile.objects[index].revision==revision)tile.modifiedFlags[index]=0u;
    }
    std::erase_if(tile.modifiedIndices,[&](uint32_t index){
        return !tile.modifiedFlags[index];
    });
}

void GpuSceneCache::CommitRayTileChanges(uint32_t slot,GpuTileKey key,
    uint64_t topologyGeneration,
    std::span<const std::pair<uint32_t,uint64_t>> updates) const {
    if(slot>=FrameSlots)Fail("Resident tile ray slot out of range");
    const auto found=residentTiles_.find(key);
    if(found==residentTiles_.end()||
       found->second.topologyGeneration!=topologyGeneration)return;
    const auto& tile=found->second;
    for(const auto& [index,revision]:updates){
        if(index>=tile.objects.size()||index>=tile.rayModifiedFlags[slot].size())
            Fail("Resident tile ray acknowledgement out of range");
        if(tile.objects[index].revision==revision)
            tile.rayModifiedFlags[slot][index]=0u;
    }
    std::erase_if(tile.rayModifiedIndices[slot],[&](uint32_t index){
        return !tile.rayModifiedFlags[slot][index];
    });
}

void GpuSceneCache::MergeRange(std::vector<GpuSceneDirtyRange>& ranges, GpuSceneDirtyRange range) {
    if (!range.count) return;
    uint64_t first = range.first;
    uint64_t end = first + range.count;
    auto it = ranges.begin();
    while (it != ranges.end() && uint64_t(it->first) + it->count < first) ++it;
    while (it != ranges.end() && uint64_t(it->first) <= end) {
        first = std::min<uint64_t>(first, it->first);
        end = std::max<uint64_t>(end, uint64_t(it->first) + it->count);
        it = ranges.erase(it);
    }
    ranges.insert(it, {uint32_t(first), uint32_t(end - first)});
}

void GpuSceneCache::MarkRange(uint32_t first, uint32_t count) {
    if (!count) return;
    for (auto& ranges : pending_) MergeRange(ranges, {first, count});
}

bool GpuSceneCache::Patch(uint32_t first, std::span<const GpuInstance> instances) {
    if (uint64_t(first) + instances.size() > instances_.size()) return false;
    uint32_t runFirst = 0, runCount = 0;
    bool changed = false;
    auto flush = [&] {
        if (runCount) { MarkRange(runFirst, runCount); runCount = 0; }
    };
    for (uint32_t i = 0; i < instances.size(); ++i) {
        uint32_t index = first + i;
        if (std::memcmp(&instances_[index], &instances[i], sizeof(GpuInstance)) == 0) {
            flush();
            continue;
        }
        instances_[index] = instances[i];
        if (!runCount) runFirst = index;
        ++runCount;
        changed = true;
    }
    flush();
    if(changed)RefreshGeneration();
    return changed;
}

void GpuSceneCache::InvalidateFrame(uint32_t frameSlot) {
    if (frameSlot >= FrameSlots) return;
    auto& ranges = pending_[frameSlot];
    ranges.clear();
    if (!instances_.empty()) ranges.push_back({0, uint32_t(instances_.size())});
}

std::span<const GpuSceneDirtyRange> GpuSceneCache::Pending(uint32_t frameSlot) const {
    if (frameSlot >= FrameSlots) return {};
    return pending_[frameSlot];
}

void GpuSceneCache::Commit(uint32_t frameSlot) {
    if (frameSlot >= FrameSlots) return;
    auto& ranges = pending_[frameSlot];
    if (!ranges.empty()) {
        ++stats_.frameCopies;
        for (const auto& range : ranges) stats_.frameCopyBytes += uint64_t(range.count) * sizeof(GpuInstance);
        ranges.clear();
    }
}
}
