#pragma once
#include <array>
#include <cstdint>
#include <vector>
namespace Relief {
struct TreePoint {float x,y,z;};
struct TreeModel {
    std::vector<TreePoint> positions;
    std::vector<uint32_t> indices, normals;
    uint32_t woodTriangles{};
    float height{},radius{};
};
// Established, bushy, young and veteran in the same order as ForestPopulation.
TreeModel nativeBroadleaf(unsigned model);
}
