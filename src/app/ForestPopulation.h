#pragma once
#include "../forest/ForestData.h"
#include "Graphics.h"
#include "BuildingCampus.h"

namespace OASIS::Forest {
struct Population {
    float groundY{};
    uint32_t treesPerCell=1;
    std::vector<Instance> instances;
};
// Immutable CPU catalogue, like the donor's offline Populate. No per-frame
// per-tree selection or WorldRegistry publication. The GPU will own the cut.
Population BuildPopulation(const SceneData&,const BuildingCampus&,const AtmosphereSettings&);
}
