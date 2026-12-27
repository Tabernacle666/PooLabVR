#ifndef OASIS_GPU_INSTANCE_VISUAL
#define OASIS_GPU_INSTANCE_VISUAL

// Shared by CPU producers and HLSL consumers of GpuInstance.
#define OASIS_INSTANCE_COCKPIT_DISPLAY (1u << 14u)
#define OASIS_INSTANCE_SPEED_DUST      (1u << 15u)
// One thread per animal, with separate body and gait instance spans.
#define OASIS_RIGID_BLOCK 64u
#define OASIS_RIGID_SPAN (2u*OASIS_RIGID_BLOCK)
#define OASIS_RESOURCE_ABI_VERSION    8u

#define OASIS_INSTANCE_BUILDING (1u << 18u)
#define OASIS_INSTANCE_GHOST_PROXY (1u << 17u)
#define OASIS_INSTANCE_GHOST_VISIBLE (1u << 19u)
#define OASIS_RAY_GHOST_PROXY 32u
#define OASIS_RAY_GHOST_VISIBLE 64u
#define OASIS_LIGHT_GHOST_OCCLUSION 16u
#define OASIS_INSTANCE_FOREST (1u << 20u)
// A positive geometric contract, independent of campus/forest ownership.
#define OASIS_INSTANCE_UNIT_BOX (1u << 21u)
#define OASIS_INSTANCE_FOREST_INSECTS (1u << 22u)
// Bark UV0 is authored in local metres and follows uniform instance scale.
#define OASIS_INSTANCE_METRIC_BARK    (1u << 23u)
// LOD-00 diagnostic flag is added only to floor/understory instances at install.
#define OASIS_INSTANCE_LOD_VEGETATION (1u << 24u)
#define OASIS_INSTANCE_TERRITORY_CROWN (1u << 25u)
#define OASIS_INSTANCE_TERRITORY_COLOR (1u << 26u)
#define OASIS_TERRITORY_COLOR_SHIFT 27u
// sRGB reference colors converted once to linear material/display values.
#define OASIS_TERRITORY_PALETTE \
    float3(0.01444384f,0.09084171f,1.00000000f),float3(1.00000000f,0.74540421f,0.00000000f),float3(0.84687323f,0.00000000f,0.46207700f),float3(0.00000000f,0.56471151f,0.05126946f), \
    float3(1.00000000f,0.21586050f,0.00000000f),float3(0.00000000f,0.71569350f,0.80695226f),float3(0.85499261f,0.01444384f,0.01444384f),float3(0.22696587f,0.01370208f,0.80695226f)
#define OASIS_LOD_DIAGNOSTIC_MASK 16u
#define OASIS_PRISM_CATEGORY(flags) (((flags)&OASIS_INSTANCE_FOREST)!=0u?((((flags)&(OASIS_INSTANCE_LOD_VEGETATION|OASIS_INSTANCE_FOREST_INSECTS))!=0u)?8u:1u):(((flags)&OASIS_INSTANCE_BUILDING)!=0u?2u:4u))
#define OASIS_PRISM_VISIBLE(mask,category) ((mask)==0u||(((mask)&OASIS_LOD_DIAGNOSTIC_MASK)!=0u?((mask)&(category))!=0u:((mask)&((category)==8u?1u:(category)))!=0u))
#define OASIS_LIGHT_BUILDING 8u
#endif
