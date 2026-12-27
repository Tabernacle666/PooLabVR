#pragma once
#include "ForestData.h"
#include "GrassTufts.h"
#include "Assets.h"

namespace OASIS::Forest {
// API-independent donor geometry. Material indices refer to Legacy's existing
// Surface table; there is no duplicate texture pack or native raster route.
struct Catalog {
    std::vector<Geometry> geometry;
    std::vector<Group> groups;
    std::vector<Cluster> clusters;
    std::vector<Node> nodes;
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    // One source mesh per Geometry, in the same order.
    std::vector<uint32_t> sourceMeshes;
    uint32_t modelCount{},grassInteractiveFirst=Invalid,grassInteractiveVertices{},grassInteractiveIndices{};
    uint32_t grassSourceFirst=Invalid,grassSourceFirstGroup=Invalid,grassSourceGroupCount{},grassSourceFirstVertex=Invalid;
    std::vector<uint32_t> grassProvenance; // source vertex IDs, bake-only
    std::vector<Grass::CutCluster> grassRecipes;
    // One source DAG owner for each auxiliary group; not a new render route.
    // Auxiliary groups occupy the final contiguous catalogue range.
    std::vector<uint32_t> grassAuxiliaryOrigins;
    std::vector<std::array<float,Grass::States>> grassTuftPoseDisplacement;
    std::vector<std::vector<uint32_t>> grassTuftGroups;
};
Catalog BuildRigidCatalog(std::vector<Vertex>,std::vector<uint32_t>,std::vector<uint32_t>& provenance);
Catalog BuildCatalog(const SceneData&);
}
