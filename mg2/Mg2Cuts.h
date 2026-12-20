#pragma once
#include "../core/WorldCoordinates.h"
#include <map>
#include <memory>
#include <functional>
#include "Mg2Catalog.h"
#include "Mg2Residency.h"

#include "Mg2Partitions.h"
#include "ObjectStream.h"
#include <unordered_map>
namespace OASIS::MG2 {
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

    std::vector<std::array<uint32_t,4>> Metadata()const;
};
Cuts BuildCuts(const Catalog&,const Residency&);
std::vector<uint32_t> RefreshMergedCuts(const Catalog&,Cuts&,const Residency&,std::span<const uint32_t> hitCut);
void MarkBlasRequests(const Cuts&,std::span<uint32_t> requests,std::span<const uint32_t> demand);
std::vector<uint32_t> BuildHitLinks(const Catalog&);

struct HitFeedback {uint32_t hitGroups{},eligibleGroups{};bool cutChanged{};};
HitFeedback ApplyFeedback(const Cuts&,Residency&,std::span<const uint32_t> speciesDemand,
    std::span<const uint32_t> groupDemand,std::span<const uint32_t> hits,std::vector<uint32_t>& hitCut);
struct Population : ObjectStream {
    std::function<void(const Population&,PartitionedPopulation&,const Cuts&,std::vector<uint32_t>&)> populate;
    mutable std::map<ObjectAddress,Orientation> orientations;
    double maxScale=1.;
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
