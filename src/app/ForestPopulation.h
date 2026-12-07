#pragma once
#include "../forest/ForestCuts.h"
#include "Graphics.h"
#include "BuildingCampus.h"

namespace OASIS::Forest {
// Immutable CPU catalogue, like the donor's offline Populate. No per-frame
// per-tree selection or WorldRegistry publication. The GPU will own the cut.
Population BuildPopulation(const SceneData&,const BuildingCampus&,const AtmosphereSettings&);
}
