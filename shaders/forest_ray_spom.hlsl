// Separate PSOs; the original forest shader compiles with no SPOM code.
#define OASIS_FOREST_SPOM 1
#define ForestRayColorDepth ForestRaySpomColorDepth
#define ForestRaySolarColorDepth ForestRaySpomSolarColorDepth
#include "forest_ray.hlsl"
