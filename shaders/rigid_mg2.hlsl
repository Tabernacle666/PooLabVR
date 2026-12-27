// Expand motion only. ForestSelect, ForestAssignBlas and the continental
// hit-feedback passes own all geometry decisions.
#include "../src/core/GpuInstanceVisual.h"
#include "forest_pose.hlsli"
struct Packet {float3 anchor;float scale;float4 rotation;uint recipe;};
cbuffer Mobile : register(b0){uint firstPartition,firstModel,individuals,liveSlots;};
StructuredBuffer<Packet> packets:register(t0);
StructuredBuffer<uint4> recipes:register(t1);
RWStructuredBuffer<Instance> poses:register(u0);
RWStructuredBuffer<Partition> payload:register(u1);

[numthreads(256,1,1)]
void ForestMobilePoses(uint3 block:SV_GroupID,uint lane:SV_GroupIndex){
    uint partition=firstPartition+block.x;
    uint slot=block.x*256u+lane;
    if(lane==0u){
        Partition p=(Partition)0;
        p.range=uint4(partition*256u,256u,0u,0u);
        // Reclassify all slots, including the retired tail on a shrinking frame.
        p.lo.w=block.x*256u<liveSlots?256.f:0.f;
        p.state.x=1u;
        payload[partition]=p;
    }
    Instance i=(Instance)0;
    i.data.z=partition;
    i.transform.z=1.f;
    if(slot<liveSlots){
        bool individual=slot<individuals;
        uint sub=individual?0u:slot-individuals;
        uint inputSlot=individual?slot:individuals+sub/OASIS_RIGID_SPAN;
        Packet packet=packets[inputSlot];
        uint model=packet.recipe;
        i.data.y=ForestMobileId;
        i.data.w=asuint(packet.rotation.w);
        i.transform.w=packet.rotation.x;i.pitch=packet.rotation.y;i.roll=packet.rotation.z;
        float3 anchor=packet.anchor;
        float scale=packet.scale;
        if(!individual){
            uint member=sub%OASIS_RIGID_BLOCK;
            bool gait=(sub%OASIS_RIGID_SPAN)>=OASIS_RIGID_BLOCK;
            uint offset=packet.recipe+2u*member;
            float4 pos=asfloat(recipes[offset]);
            uint4 ids=recipes[offset+1u];
            model=gait?ids.y:ids.x;
            scale=pos.w;
            anchor+=ForestRotate(i,float3(pos.x,gait?0.f:pos.y,pos.z));
        }
        i.data.x=firstModel+model;
        i.transform.xyz=float3(anchor.x,anchor.z,scale);
        i.y=anchor.y;
    }
    poses[partition*256u+lane]=i;
}
