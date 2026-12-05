// Adapted from NVIDIA vk_lod_clusters partition_setup and block_compact,
// pinned revision 5da505b45074243de8656f8f05ae63b64cec2211.
// Blocks are compacted directly by partition instead of a shared bitmap:
// each block belongs to exactly one partition (tail lanes are masked).
struct Partition {vec4 lo;vec4 hi;uvec4 range;uvec4 demand;uvec4 state;};
layout(set=0,binding=20,std430) buffer Partitions {Partition partitions[];};
layout(set=0,binding=21,std430) buffer Blocks {uvec4 activeBlocks[];};
layout(set=0,binding=22,std430) buffer Dispatch {uint groupsX;uint groupsY;uint groupsZ;} dispatchArgs;
layout(set=0,binding=8,std430) buffer Status {uint count;uint overflow;uint activePartitions;uint activeInstances;} status;
uint activeId(out uint partitionId,out bool valid){
    uvec4 b=activeBlocks[gl_WorkGroupID.x/8u];
    uint offset=(gl_WorkGroupID.x%8u)*128u+gl_LocalInvocationIndex;
    partitionId=b.z;valid=offset<b.y;return b.x+offset;
}
