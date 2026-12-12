#pragma once
#include "ForestData.h"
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
};
Catalog BuildCatalog(const SceneData&);
}
