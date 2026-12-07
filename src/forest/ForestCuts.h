#pragma once
#include "ForestCatalog.h"
#include "ForestResidency.h"
namespace OASIS::Forest {
inline constexpr uint32_t ModelSlots=4; // donor's four-lane demand ABI; normal Legacy has three models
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
struct Population {
    float groundY{};
    uint32_t treesPerCell=1;
    std::vector<Instance> instances;
};
struct Partition {float lo[4],hi[4];uint32_t range[4]{},demand[4]{},state[4]{};};
static_assert(sizeof(Partition)==80);
struct PartitionedPopulation {
    std::vector<Instance> instances;
    std::vector<Partition> partitions;
    uint32_t largest{},blocks{};
    float groundY{};
};
PartitionedPopulation BuildPartitions(const Population&,const Cuts&,uint32_t maxPartitions);
}
