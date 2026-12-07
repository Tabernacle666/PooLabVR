// Direct port of Vulkan forest_assign_blas.comp / forest_ptlas_finalize.comp.
// NVAPI's 104/16-byte argument and 24-byte operation ABIs checked in C++.
// C2 excludes the donor's tree-section gameplay: no CPU instance update path.
struct Instance {float4 transform;uint4 data;};
cbuffer ForestFrame:register(b0){
    row_major float4x4 vp[2];float4 eyes[2];uint4 counts;float4 params;uint4 ptlas;
    // counts: instances, geometries, groups, models
    // params: error pixels, ground Y, initial-build flag, force classification
    // ptlas: variant count, unused, partitions, serial
};
cbuffer PtlasArgsAddress:register(b1){uint2 argsAddress;};
StructuredBuffer<Instance> instances:register(t0);
StructuredBuffer<uint> instanceBlas:register(t1);
StructuredBuffer<uint2> blasAddresses:register(t2);
StructuredBuffer<uint4> blasCache:register(t3);
StructuredBuffer<uint4> activeBlocks:register(t4);
StructuredBuffer<uint> dispatchShape:register(t5);
RWStructuredBuffer<uint2> previousBlas:register(u0);
RWStructuredBuffer<uint> args:register(u1);
RWStructuredBuffer<uint> op:register(u2); // 24-byte operation, count, actual updates
groupshared uint localCount,baseSlot;
[numthreads(1,1,1)]
void ForestPtlasReset(){
    bool initial=params.z!=0;
    op[0]=initial?0u:1u;op[1]=initial?counts.x:0u;
    op[2]=argsAddress.x;op[3]=argsAddress.y;
    op[4]=initial?104u:16u;op[5]=0u;
    op[6]=1u;op[7]=0u;
}
void WriteInitial(uint id,Instance i,uint2 blas){
    float scale=i.transform.z,c=cos(i.transform.w)*scale,s=sin(i.transform.w)*scale;
    uint b=id*26u;
    uint4 r0=asuint(float4(c,0,s,i.transform.x));
    uint4 r1=asuint(float4(0,scale,0,params.y));
    uint4 r2=asuint(float4(-s,0,c,i.transform.y));
    for(uint j=0;j<4;++j){args[b+j]=r0[j];args[b+4+j]=r1[j];args[b+8+j]=r2[j];}
    uint bounds=counts.w*2u+ptlas.x+i.data.x*2u;
    float3 localLo=asfloat(blasCache[bounds]).xyz,localHi=asfloat(blasCache[bounds+1]).xyz;
    float3 center=(localLo+localHi)*.5,halfSize=(localHi-localLo)*.5;
    float3 wc=float3(dot(float2(c,s),center.xz)+i.transform.x,
        center.y*scale+params.y,dot(float2(-s,c),center.xz)+i.transform.y);
    float3 extent=float3(dot(abs(float2(c,s)),halfSize.xz),scale*halfSize.y,
        dot(abs(float2(s,c)),halfSize.xz))+.02;
    uint3 lo=asuint(wc-extent),hi=asuint(wc+extent);
    for(uint j=0;j<3;++j){args[b+12+j]=lo[j];args[b+15+j]=hi[j];}
    // InstanceID is the sorted GPU-array index, NOT the stable botanical ID.
    args[b+18]=id;args[b+19]=0xffu;args[b+20]=0u;args[b+21]=17u;
    args[b+22]=id;args[b+23]=i.data.z;args[b+24]=blas.x;args[b+25]=blas.y;
}
[numthreads(128,1,1)]
void ForestAssignBlas(uint3 group:SV_GroupID,uint lane:SV_GroupIndex){
    uint flatGroup=group.x+65528u*group.y;
    if(flatGroup>=dispatchShape[3])return;
    uint4 block=activeBlocks[flatGroup/8u];
    uint offset=(flatGroup%8u)*128u+lane,id=block.x+offset;
    bool valid=offset<block.y;
    uint2 blas=0;
    if(valid)blas=blasAddresses[instanceBlas[id]];
    if(params.z!=0){
        if(valid){WriteInitial(id,instances[id],blas);previousBlas[id]=blas;}
        return;
    }
    if(lane==0)localCount=0;
    GroupMemoryBarrierWithGroupSync();
    bool changed=false;
    if(valid)changed=any(blas!=previousBlas[id]);
    uint slot=0;if(changed)InterlockedAdd(localCount,1u,slot);
    GroupMemoryBarrierWithGroupSync();
    if(lane==0){
        baseSlot=0;
        if(localCount!=0)InterlockedAdd(op[1],localCount,baseSlot);
    }
    GroupMemoryBarrierWithGroupSync();
    if(changed){
        uint b=(baseSlot+slot)*4u;
        args[b]=id;args[b+1]=0;args[b+2]=blas.x;args[b+3]=blas.y;
        previousBlas[id]=blas;
    }
}
[numthreads(1,1,1)]
void ForestPtlasFinalize(){
    op[7]=op[1];
    // Same donor behavior for an empty update: one unchanged reference,
    // never a CPU readback of the operation count or a full rewrite.
    if(params.z==0&&op[1]==0){
        uint2 blas=previousBlas[0];
        args[0]=0;args[1]=0;args[2]=blas.x;args[3]=blas.y;op[1]=1u;
    }
}
