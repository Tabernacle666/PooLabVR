#pragma once
#include "../core/WorldCoordinates.h"
#include <map>
#include <memory>
#include <functional>
#include "ForestCatalog.h"
#include "ForestResidency.h"
#include "ForestDeltas.h"
#include "ForestPartitions.h"
#include "PlantStream.h"
#include <unordered_map>
namespace OASIS::Forest {
struct Model {
    std::array<float,4> sphere{};
    uint32_t first{},count{},mergedIndex=Invalid,firstGeometry{};
    std::vector<uint32_t> groups;
    Bounds bounds;
};
struct Variant {
    std::vector<uint32_t> clusters,groups;
    float error{};
    uint32_t species{},level{};
    bool merged{};
    std::shared_ptr<const Grass::Crushed> grassOwners;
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
struct Population : ForestDeltas, PlantStream {
    uint32_t treesPerCell=1;
    float fernBakedDensity=1.f;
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
PartitionedPopulation BuildPartitions(const Population&,const Cuts&,uint32_t maxPartitions);
}

