#pragma once
#include "../core/WorldCoordinates.h"
#include <map>
#include <functional>
#include "ForestCatalog.h"
#include "ForestResidency.h"
#include "ForestDeltas.h"
#include "ForestPages.h"
#include <unordered_map>
namespace OASIS::Forest {
inline constexpr uint32_t ModelSlots=32; // trees, understory and shared grass foot recipes
struct Bounds {float lo[4]{},hi[4]{};};
struct Model {
    std::array<float,4> sphere{};
    uint32_t first{},count{},mergedIndex=Invalid;
    std::vector<uint32_t> groups;
    Bounds bounds;
};
struct Variant {
    std::vector<uint32_t> clusters,groups;
    float error{};
    uint32_t species{},level{};
    bool merged{};
};
struct Cuts {
    std::vector<Model> models;
    std::vector<Variant> variants;
    std::vector<uint32_t> groupGeometry;
    // uint4 records: model sphere/range followed by variant error/ready/level/refs.
    std::vector<std::array<uint32_t,4>> Metadata()const;
};
Cuts BuildCuts(const Catalog&,const Residency&);
std::vector<uint32_t> RefreshMergedCuts(const Catalog&,Cuts&,const Residency&,std::span<const uint32_t> hitCut);
void MarkBlasRequests(const Cuts&,std::span<uint32_t> requests,std::span<const uint32_t> demand);
std::vector<uint32_t> BuildHitLinks(const Catalog&);
// Consume one completed GPU feedback generation, not per-instance decisions.
// Caller ensures that residency publication and retirement fences are complete.
struct HitFeedback {uint32_t hitGroups{},eligibleGroups{};bool cutChanged{};};
HitFeedback ApplyFeedback(const Cuts&,Residency&,std::span<const uint32_t> speciesDemand,
    std::span<const uint32_t> groupDemand,std::span<const uint32_t> hits,std::vector<uint32_t>& hitCut,
    std::span<const uint32_t> liveInteractiveGroups={});
struct Population : ForestDeltas {
    std::function<void(PlantPage&,uint32_t)> prepare;
    uint32_t treesPerCell=1;
    float fernBakedDensity=1.f;
    std::map<GpuTileKey,PlantPage> pages;
    PlantHandles handles;
    std::span<const Instance> Range(uint32_t first,uint32_t count)const{
        const auto a=handles.Address(first);
        if(!a||count>PageSlots-a->ordinal)return {};
        const auto page=pages.find(a->page);
        return page==pages.end()?std::span<const Instance>{}:page->second.Range(first,count);
    }
    const Instance* Find(uint32_t id)const{
        const auto matches=Range(id,1);
        return matches.empty()?nullptr:&matches.front();
    }
    Orientation OrientationOf(const Instance& i) const {
        const auto at=orientations.find(handles.Address(i.id).value());
        return at==orientations.end()?InstanceOrientation(i):at->second;
    }
};
struct Partition {float lo[4],hi[4];uint32_t range[4]{},demand[ModelSlots]{},state[4]{};};
static_assert(sizeof(Partition)==192);
struct PartitionedPopulation {
    std::vector<Instance> instances;
    std::vector<Partition> partitions;
    uint32_t largest{},blocks{};
    float fernBakedDensity=1.f;
    std::map<GpuTileKey,uint32_t> sectors;
    std::vector<WorldPoint> centers;
    // Locate a stable source ID inside its spatial partition, whose IDs
    // remain sorted. No second continental ID-index array is necessary.
    uint32_t SortedIndex(const Instance& source) const;
};
PartitionedPopulation BuildPartitions(const Population&,const Cuts&,uint32_t maxPartitions);
}
