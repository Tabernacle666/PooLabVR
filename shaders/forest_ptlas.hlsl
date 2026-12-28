// Direct port of Vulkan forest_assign_blas.comp / forest_ptlas_finalize.comp.
// NVAPI's 104/16-byte argument and 24-byte operation ABIs checked in C++.
// Pose edits invalidate only the affected sorted slots; geometry stays shared.
#include "forest_pose.hlsli"
#include "../src/core/PrairieWear.h"
#include "../src/core/MeadowWind.h"
cbuffer ForestFrame:register(b0){
    row_major float4x4 vp[2];float4 eyes[2];uint4 counts;float4 params;uint4 ptlas;
    float4 flora;uint4 changedFixedFrom[8];uint4 changedMergedModels;
    float4 fogAir,fogOptics;
    float4 herdX,herdZ,herdClock;
    // counts: instances, geometries, groups, models
    // params: error pixels, argument buffer size in 64 KiB units, initial-build flag, force classification
    // ptlas: variant count, unused, partitions, serial
};
cbuffer PtlasArgsAddress:register(b1){uint2 argsAddress,translationAddress;uint translationCount;};
StructuredBuffer<Instance> instances:register(t0);
StructuredBuffer<uint> instanceBlas:register(t1);
StructuredBuffer<uint2> blasAddresses:register(t2);
StructuredBuffer<uint4> blasCache:register(t3);
StructuredBuffer<uint4> activeBlocks:register(t4);
StructuredBuffer<uint> dispatchShape:register(t5);
StructuredBuffer<uint4> grassOverrides:register(t6);
StructuredBuffer<float3> renderCenters:register(t7);
RWStructuredBuffer<uint2> previousBlas:register(u0);
RWStructuredBuffer<uint> args:register(u1);
RWStructuredBuffer<uint> op:register(u2); // 24-byte operation, count, actual updates
groupshared uint localWrite,localUpdate,baseWrite,baseUpdate;
[numthreads(1,1,1)]
void ForestPtlasReset(){
    bool initial=params.z!=0;
    op[0]=0u;op[1]=initial?counts.x:0u;
    op[2]=argsAddress.x;op[3]=argsAddress.y;op[4]=104u;op[5]=0u;
    op[6]=1u;op[7]=0u;op[8]=0u;op[9]=0u;
    op[10]=16u;op[11]=0u;op[18]=0u;op[19]=0u;
}
void WriteInstance(uint slot,uint id,Instance i,uint2 blas,bool enabled){
    const float3 anchor=ForestAnchor(i);
    const float3 scale=ForestScale(i);
    const float3x3 rot=ForestRotation(i);
    float3 m0=rot[0]*scale,m1=rot[1]*scale,m2=rot[2]*scale;
    // Shear only the vertical column. Every blade stays rooted, including
    // rotated stands. Use a swept front so a newly streamed stand has history.
    if(enabled&&herdClock.y!=0.f&&ForestGrass(i)){
        float3 p=anchor+renderCenters[ForestPartitionId(i)];
        float x=dot(p,herdX.xyz)+herdX.w,z=dot(p,herdZ.xyz)+herdZ.w;
        const float t=herdClock.w;
        float flatten=0.f,remain=1.f;
        if(herdClock.y==1.f){
            const PrairieState history=PrairieAt(x,z,t,herdClock.x);
            flatten=history.folded;remain=1.f-history.bare;
        }
        const float3 up=float3(rot[0].y,rot[1].y,rot[2].y);
        const float3 axis=MeadowAxis(up,herdX.xyz,herdZ.xyz,MeadowAt(x,z,t,scale.y));
        const float3 flow=herdX.xyz+herdZ.xyz*PrairieSlope(x);
        // Preserve the authored standing length and the original fully
        // trampled pose. Only the Y column changes, so roots stay fixed.
        float3 tip=lerp(axis,up*(1.f-.89f)+flow*.77f,flatten)*scale.y*max(.01f,remain);
        m0.y=tip.x;m1.y=tip.y;m2.y=tip.z;
    }
    uint b=slot*26u;
    uint4 r0=asuint(float4(m0,anchor.x));
    uint4 r1=asuint(float4(m1,anchor.y));
    uint4 r2=asuint(float4(m2,anchor.z));
    for(uint j=0;j<4;++j){args[b+j]=r0[j];args[b+4+j]=r1[j];args[b+8+j]=r2[j];}
    uint bounds=counts.w*2u+ptlas.x+i.data.x*2u;
    float3 localLo=asfloat(blasCache[bounds]).xyz,localHi=asfloat(blasCache[bounds+1]).xyz;
    float3 center=(localLo+localHi)*.5,halfSize=(localHi-localLo)*.5;
    float3 wc=float3(dot(m0,center)+anchor.x,
        dot(m1,center)+anchor.y,dot(m2,center)+anchor.z);
    float3 extent=float3(dot(abs(m0),halfSize),dot(abs(m1),halfSize),
        dot(abs(m2),halfSize))+.02;
    uint3 lo=asuint(wc-extent),hi=asuint(wc+extent);
    for(uint j=0;j<3;++j){args[b+12+j]=lo[j];args[b+15+j]=hi[j];}
    // InstanceID is the sorted GPU-array index, NOT the stable botanical ID.
    const uint mask=ForestGrass(i)?ForestGrassMask:ForestAllMask;
    args[b+18]=id;args[b+19]=enabled?mask:0u;args[b+20]=0u;args[b+21]=17u;
    args[b+22]=id;args[b+23]=ForestPartitionId(i);args[b+24]=blas.x;args[b+25]=blas.y;
}
void WriteUpdate(uint slot,uint id,uint2 blas){
    uint b=uint(params.y)*16384u-(slot+1u)*4u;
    args[b]=id;args[b+1]=0u;args[b+2]=blas.x;args[b+3]=blas.y;
}
[numthreads(128,1,1)]
void ForestAssignBlas(uint3 group:SV_GroupID,uint lane:SV_GroupIndex){
    uint flatGroup=group.x+65528u*group.y;
    if(flatGroup>=dispatchShape[3])return;
    uint4 block=activeBlocks[flatGroup/2u];
    uint offset=(flatGroup%2u)*128u+lane,id=block.x+offset;
    bool valid=offset<block.y;
    uint2 blas=0,tagged=0;bool enabled=false;
    if(valid){
        uint selected=instanceBlas[id];enabled=(selected&0x80000000u)==0;
        blas=blasAddresses[selected&0x7fffffffu];
        if(ForestGrass(instances[id])){
            uint4 replacement=grassOverrides[id];
            if(replacement.z!=0u){
                if(replacement.w!=0u)blas=replacement.xy;
                else enabled=false; // no surviving roots in this cut
            }
        }
        if(enabled&&herdClock.y==1.f&&ForestGrass(instances[id])){
            const Instance plant=instances[id];
            const float3 p=ForestAnchor(plant)+renderCenters[ForestPartitionId(plant)];
            const float x=dot(p,herdX.xyz)+herdX.w,z=dot(p,herdZ.xyz)+herdZ.w;
            const PrairieState history=PrairieAt(x,z,herdClock.w,herdClock.x);
            // A destroyed root is retired once and is not animated again.
            enabled=history.bare<1.f;
        }
        // AS addresses are aligned; low bit records the previous instance mask.
        tagged=uint2(blas.x|(enabled?1u:0u),blas.y);
    }
    if(params.z!=0){
        if(valid){WriteInstance(id,id,instances[id],blas,enabled);previousBlas[id]=tagged;}
        return;
    }
    if(lane==0){localWrite=0;localUpdate=0;}
    GroupMemoryBarrierWithGroupSync();
    bool changed=false,rewrite=false;
    if(valid){
        uint2 previous=previousBlas[id];changed=any(tagged!=previous);
        rewrite=changed&&(all(previous==0u)||((previous.x^tagged.x)&1u)!=0);
        if(enabled&&instances[id].data.y==ForestMobileId){changed=true;rewrite=true;}
        if(herdClock.z!=0.f&&enabled&&ForestGrass(instances[id])){changed=true;rewrite=true;}
    }
    uint slot=0;
    if(rewrite)InterlockedAdd(localWrite,1u,slot);
    else if(changed)InterlockedAdd(localUpdate,1u,slot);
    GroupMemoryBarrierWithGroupSync();
    if(lane==0){
        baseWrite=0;baseUpdate=0;
        if(localWrite!=0)InterlockedAdd(op[1],localWrite,baseWrite);
        if(localUpdate!=0)InterlockedAdd(op[7],localUpdate,baseUpdate);
    }
    GroupMemoryBarrierWithGroupSync();
    if(changed){
        if(rewrite)WriteInstance(baseWrite+slot,id,instances[id],blas,enabled);
        else WriteUpdate(baseUpdate+slot,id,blas);
        previousBlas[id]=tagged;
    }
}
[numthreads(1,1,1)]
void ForestPtlasFinalize(){
    uint writes=op[1],updates=op[7];op[19]=writes+updates;
    bool translate=any(translationAddress!=0u);
    if(writes==0&&updates==0&&!translate){
        uint2 tagged=previousBlas[0],blas=uint2(tagged.x&~1u,tagged.y);
        if((tagged.x&1u)==0){WriteInstance(0,0,instances[0],blas,false);op[1]=1u;writes=1u;}
        else{WriteUpdate(0,0,blas);updates=1u;}
    }
    uint count=writes!=0?1u:0u;
    if(updates!=0){
        uint offset=uint(params.y)*65536u-updates*16u;
        uint lo=argsAddress.x+offset;
        uint b=count*6u;
        op[b]=1u;op[b+1]=updates;op[b+2]=lo;op[b+3]=argsAddress.y+(lo<argsAddress.x?1u:0u);
        op[b+4]=16u;op[b+5]=0u;++count;
    }
    if(translate){
        uint b=count*6u;
        op[b]=2u;op[b+1]=translationCount;op[b+2]=translationAddress.x;op[b+3]=translationAddress.y;
        op[b+4]=16u;op[b+5]=0u;++count;
    }
    op[18]=count;
}
