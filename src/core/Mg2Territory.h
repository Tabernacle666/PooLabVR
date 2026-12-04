#pragma once
#include "WorldRegistry.h"
#include <array>
#include <cstdint>
#include <vector>

namespace OASIS {
inline constexpr uint32_t Mg2TerritoryLevels=8u;
inline constexpr uint32_t Mg2TerritoryBlockLevels=2u;
inline constexpr uint32_t Mg2TerritoryInitialLevel=1u;

struct Mg2TerritoryNode {
    XMFLOAT4 lo{},hi{};
    std::array<float,Mg2TerritoryLevels> error{};
    uint32_t parent{Invalid},reserved[3]{};
};
static_assert(sizeof(Mg2TerritoryNode)==80u);

struct Mg2TerritoryChoice {
    uint32_t level{Invalid};
    float remainingPixels{};
};
static_assert(sizeof(Mg2TerritoryChoice)==8u);

struct Mg2TerritoryTree {
    Pose pose{};
    float scale{};
    uint64_t identity{};
};

struct Mg2TerritoryFamily {
    // A root carries collective meshes. Sub-blocks carry a span of shared tree instances.
    std::array<WorldObject,Mg2TerritoryBlockLevels> blocks{};
    uint64_t blockIdentity{};
    uint32_t firstTree{},treeCount{};
};

struct Mg2TerritoryTreeLevels {
    std::array<std::array<WorldObject,2>,Mg2TerritoryLevels> parts{};
    std::array<float,Mg2TerritoryLevels> error{};
};

struct Mg2Territory {
    std::vector<Mg2TerritoryNode> nodes;
    std::vector<Mg2TerritoryFamily> families;
    std::vector<Mg2TerritoryTree> trees;
    Mg2TerritoryTreeLevels treeLevels;

    template<class Emit>
    void Routes(size_t familyIndex,uint32_t level,Emit&& emit)const{
        if(level==Invalid)return;
        const auto& family=families[familyIndex];
        const uint32_t tint=OASIS_INSTANCE_TERRITORY_COLOR|(level<<OASIS_TERRITORY_COLOR_SHIFT);
        if(level<Mg2TerritoryBlockLevels){
            auto object=family.blocks[level];
            object.flags|=tint;
            emit(family.blockIdentity,object);
            return;
        }
        for(uint32_t i=0;i<family.treeCount;++i){
            const auto& tree=trees[family.firstTree+i];
            for(uint32_t part=0;part<2u;++part){
                auto object=treeLevels.parts[level][part];
                if(object.mesh==Invalid)continue;
                object.current=object.previous=tree.pose;
                object.scale={tree.scale,tree.scale,tree.scale};
                object.flags|=tint;
                emit(tree.identity+part,object);
            }
        }
    }
};

struct Mg2TerritoryPublication {
    std::vector<uint32_t> levels;
    std::array<uint32_t,Mg2TerritoryLevels> blocks{};
    std::vector<WorldRegistry::Change> changes;
    std::vector<uint64_t> removed,addedIdentities;
    std::vector<WorldObject> added;
    float errorPixels{};
};
}
