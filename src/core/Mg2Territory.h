#pragma once
#include "WorldRegistry.h"
#include <array>
#include <cstdint>
#include <vector>

namespace OASIS {
inline constexpr uint32_t Mg2TerritoryLevels=8u;
inline constexpr uint32_t Mg2TerritoryBlockLevels=2u;
inline constexpr uint32_t Mg2TerritoryInitialLevel=1u;
inline constexpr uint32_t Mg2TerritoryPartsPerTree=2u;
inline constexpr uint32_t Mg2TerritoryTreeSources=Mg2TerritoryLevels*Mg2TerritoryPartsPerTree;
inline constexpr uint32_t Mg2TerritorySourceBit=0x80000000u;
inline constexpr int32_t Mg2TerritoryBlockCells=25,Mg2TerritoryChildCells=5;
inline constexpr int32_t Mg2TerritoryBlockLayer=1000, Mg2TerritoryTreeLayer=1001;

struct Mg2TerritoryNode {
    XMFLOAT4 lo{},hi{};
    std::array<float,Mg2TerritoryLevels> error{};
    // A root spans children and holds the first collective source. A child
    // spans trees and uses the shared tree-level sources.
    uint32_t parent{Invalid},first{},count{},source{};
};
static_assert(sizeof(Mg2TerritoryNode)==80u);

struct Mg2TerritoryRouteRef {
    uint32_t source{},tree{Invalid};
};
static_assert(sizeof(Mg2TerritoryRouteRef)==8u);

struct Mg2TerritoryTree {
    Pose pose{};
    float scale{};
    uint64_t identity{};
    uint32_t family{};
};

struct Mg2TerritoryFamily {
    // A root carries collective meshes. Sub-blocks carry a span of shared tree instances.
    std::array<WorldObject,Mg2TerritoryBlockLevels> blocks{};
    uint64_t blockIdentity{};
    GpuTileKey key{};
};

struct Mg2TerritoryTreeLevels {
    std::array<std::array<WorldObject,Mg2TerritoryPartsPerTree>,Mg2TerritoryLevels> parts{};
    std::array<float,Mg2TerritoryLevels> error{};
};

struct Mg2Territory {
    std::vector<Mg2TerritoryNode> nodes;
    std::vector<uint32_t> roots;
    std::vector<Mg2TerritoryFamily> families;
    std::vector<Mg2TerritoryTree> trees;
    Mg2TerritoryTreeLevels treeLevels;
    uint32_t admissibleLevels{},terminalLevel{};

    bool Admits(uint32_t level)const{
        return level<Mg2TerritoryLevels&&(admissibleLevels&(1u<<level))!=0u;
    }
    uint32_t Family(Mg2TerritoryRouteRef route)const{
        return route.tree==Invalid?roots.at((route.source-Mg2TerritoryTreeSources)/Mg2TerritoryBlockLevels):
            trees.at(route.tree).family;
    }
    uint32_t Level(Mg2TerritoryRouteRef route)const{
        return route.tree==Invalid?(route.source-Mg2TerritoryTreeSources)%Mg2TerritoryBlockLevels:
            route.source/Mg2TerritoryPartsPerTree;
    }
    uint32_t Part(Mg2TerritoryRouteRef route)const{return route.source%Mg2TerritoryPartsPerTree;}
    uint64_t Identity(Mg2TerritoryRouteRef route)const{
        return route.tree==Invalid?families.at(Family(route)).blockIdentity:trees.at(route.tree).identity+Part(route);
    }
    const WorldObject& Source(Mg2TerritoryRouteRef route)const{
        const auto level=Level(route);
        return route.tree==Invalid?families.at(Family(route)).blocks.at(level):treeLevels.parts.at(level).at(Part(route));
    }
};

struct Mg2GpuTerritoryTree {
    XMFLOAT4 positionScale{},rotation{};
    uint32_t identityLow{},identityHigh{};
};
static_assert(sizeof(Mg2GpuTerritoryTree)==40u);

struct Mg2TerritoryCut {
    std::vector<uint32_t> levels;
    std::array<uint32_t,Mg2TerritoryLevels> blocks{};
    std::vector<Mg2TerritoryRouteRef> routes;
};
}
