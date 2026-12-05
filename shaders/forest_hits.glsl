// Hit-based streaming, based on NVIDIA vk_lod_clusters hitbased_streaming.md.
// Exact generating-group links from the existing DAG replace overlap
// approximations. History uses full 32-bit frame stamps, not cyclic packing.
struct HitGroup {vec4 sphere;float error;uint firstCluster;uint clusterCount;uint depth;};
layout(set=0,binding=1,std430) readonly buffer HitGroups {HitGroup hitGroups[];};
layout(set=0,binding=23,std430) buffer HitSamples {uint hitSamples[];};
