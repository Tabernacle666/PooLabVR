#pragma once
#include "Mg2Data.h"
#include <vector>
#include <array>

namespace OASIS::MG2 {

struct Catalog {
    std::vector<Geometry> geometry;
    std::vector<Group> groups;
    std::vector<Cluster> clusters;
    std::vector<Node> nodes;
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    uint32_t modelCount{};
};
struct Mesh {
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    std::array<float,4> color{1,1,1,1};
    std::vector<unsigned char> boundary; // Optional locked vertices shared by adjacent patches
};
using SceneData=std::vector<std::vector<Mesh>>;
Catalog BuildCatalog(const SceneData&);
}
