#pragma once
#include "ForestCatalog.h"
#include "ForestResidency.h"
#include "GrassTufts.h"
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
std::vector<uint32_t> BuildHitLinks(const Catalog&);
struct Population {
    float groundY{};
    uint32_t treesPerCell=1;
    float fernBakedDensity=1.f;
    std::vector<Instance> instances;
    // Session-only overrides, owned by the canonical population. Gameplay
    // reads/writes these on its session thread; GPU publication uses a
    // separate sorted mirror and immutable submission uploads.
    mutable std::unordered_map<uint32_t,Orientation> orientations;
    mutable std::unordered_map<uint32_t,Grass::Directions> crushedGrass;
    mutable Grass::TrailWindow grassTrail;
    Orientation OrientationOf(const Instance& i) const {
        const auto at=orientations.find(i.id);
        return at==orientations.end()?Orientation{i.yaw,0.f,0.f}:at->second;
    }
};
struct Partition {float lo[4],hi[4];uint32_t range[4]{},demand[ModelSlots]{},state[4]{};};
static_assert(sizeof(Partition)==192);
struct PartitionedPopulation {
    std::vector<Instance> instances;
    std::vector<Partition> partitions;
    uint32_t largest{},blocks{};
    float groundY{},fernBakedDensity=1.f;
    uint32_t gridSide{};
    float gridMinX{},gridMinZ{};
    double gridSpanX{},gridSpanZ{};
    std::vector<uint32_t> gridToPartition;
    // Locate a stable source ID inside its spatial partition, whose IDs
    // remain sorted. No second continental ID-index array is necessary.
    uint32_t SortedIndex(const Instance& source) const;
};
PartitionedPopulation BuildPartitions(const Population&,const Cuts&,uint32_t maxPartitions);
}
