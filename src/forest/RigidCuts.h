#pragma once
#include "ForestData.h"
#include <vector>

namespace OASIS::Forest {
// Dynamic instances use ordinary mesh ranges. Keep source vertex IDs so
// palette UVs and other attributes survive the conversion back from clusters.
struct RigidCut {
    float error{};
    std::vector<uint32_t> indices;
};
std::vector<RigidCut> BuildRigidCuts(std::vector<Vertex> vertices,std::vector<uint32_t> indices);
}
