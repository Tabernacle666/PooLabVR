#include "common.hlsli"
#include "../src/core/Mg2Error.h"

// The table is ordered coarse to fine and always ends with the zero-error
// reference. Use the closest eye and the larger of the two focal lengths.
// param1 is focal / targetPixels, calculated from the actual render extent.
GpuInstance RigidSelect(GpuInstance pose,uint first){
    StructuredBuffer<uint4> catalog=ResourceDescriptorHeap[param0];
    float depth=asfloat(0x7f7fffffu);
    [loop]for(uint v=0;v<ViewCount;++v){
        precise float3 delta=(pose.positionRadius.xyz-eye[v].xyz)+(pose.positionLow.xyz-eyeLow[v].xyz);
        depth=min(depth,length(delta));
    }
    float radius=asfloat(catalog[first].z)*pose.scale.x;
    depth=max(0.f,depth-radius);
    uint4 cut=catalog[first];
    [loop]while(Mg2Refine(asfloat(cut.y)*pose.scale.x,depth,asfloat(param1),1.f)){
        ++first;
        cut=catalog[first];
    }
    pose.positionRadius.w=radius;
    pose.mesh=cut.x;
    pose.visualData=0u;
    return pose;
}

// Input contains close or partial parts first, followed by one packet per
// complete formation. The GPU writes ordinary instances once for all passes.
[numthreads(OASIS_RIGID_BLOCK,1,1)]
void RigidMg2Main(uint3 group:SV_GroupID,uint lane:SV_GroupIndex){
    StructuredBuffer<GpuInstance> packets=ResourceDescriptorHeap[passIndex];
    RWStructuredBuffer<GpuInstance> outputInstances=ResourceDescriptorHeap[InstanceUAV];
    uint individualGroups=(param2+OASIS_RIGID_BLOCK-1u)/OASIS_RIGID_BLOCK;
    if(group.x<individualGroups){
        uint i=group.x*OASIS_RIGID_BLOCK+lane;
        if(i<param2){
            GpuInstance pose=packets[i];
            outputInstances[objectIndex+i]=RigidSelect(pose,pose.visualData);
        }
        return;
    }
    uint formation=group.x-individualGroups;
    GpuInstance part=packets[param2+formation];
    StructuredBuffer<uint4> catalog=ResourceDescriptorHeap[param0];
    uint recipe=part.visualData+2u*lane;
    float4 local=asfloat(catalog[recipe]);
    uint4 parts=catalog[recipe+1u];
    part.scale=local.www;
    part.id+=parts.z;
    part.positionLow.xyz+=Rotate(float3(local.x,0.f,local.z),part.rotation);
    uint dst=objectIndex+param2+formation*OASIS_RIGID_SPAN+lane;
    GpuInstance torso=part;
    torso.positionLow.xyz+=Rotate(float3(0.f,local.y,0.f),part.rotation);
    outputInstances[dst]=RigidSelect(torso,parts.x);
    part.id++;
    outputInstances[dst+OASIS_RIGID_BLOCK]=RigidSelect(part,parts.y);
}
