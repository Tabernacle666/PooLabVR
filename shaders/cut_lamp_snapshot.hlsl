// Compact only the native BETA lamp from the authoritative live cut cache.
// The original source and shared wall cells are read-only; no clipping or
// topology reconstruction is performed here.
#include "cut_surface.hlsli"
cbuffer LampSnapshotParameters:register(b0){
    uint originalSrv,liveBlocksSrv,poolSrv,stateSrv;
    uint trianglesUav,headerUav,capacity,originalCount;
    uint lampFirst,lampCount,wallFirst,wallCount;
    uint poolCapacity,blockCount,retireStateUav,reserved1;
};
static const uint NativeLampTag=0x00040000u;
[numthreads(1,1,1)]
void BeginLampSnapshot(uint3 id:SV_DispatchThreadID){
    StructuredBuffer<uint4> state=ResourceDescriptorHeap[stateSrv];
    RWByteAddressBuffer header=ResourceDescriptorHeap[headerUav];
    header.Store4(0,uint4(0,state[0].y,0,0));
}
[numthreads(64,1,1)]
void GatherLampSnapshot(uint lane:SV_GroupIndex,uint3 group:SV_GroupID){
    const uint index=group.x+group.y*65535u;
    if(index>=lampCount+wallCount)return;
    const bool sourceBlock=index<lampCount;
    const uint blockId=sourceBlock?lampFirst+index:wallFirst+index-lampCount;
    RWByteAddressBuffer header=ResourceDescriptorHeap[headerUav];
    uint ignored;
    if(blockId>=blockCount){
        if(lane==0)header.InterlockedOr(12,1,ignored);
        return;
    }
    StructuredBuffer<CutSpatialBlock> blocks=ResourceDescriptorHeap[liveBlocksSrv];
    const CutSpatialBlock block=blocks[blockId];
    if(sourceBlock&&block.geometryState!=0u&&lane==0)header.InterlockedOr(8,1,ignored);
    if(block.geometryState==2u)return;
    if(block.geometryState>2u){
        if(lane==0)header.InterlockedOr(12,2,ignored);
        return;
    }
    const bool original=block.geometryState==0u;
    const uint first=original?block.firstTriangle:block.activeFirst;
    const uint count=original?block.triangleCount:block.activeCount;
    const uint limit=original?originalCount:poolCapacity;
    if(first>limit||count>limit-first){
        if(lane==0)header.InterlockedOr(12,4,ignored);
        return;
    }
    StructuredBuffer<CutTriangle> source=ResourceDescriptorHeap[original?originalSrv:poolSrv];
    RWStructuredBuffer<CutTriangle> target=ResourceDescriptorHeap[trianglesUav];
    for(uint i=lane;i<count;i+=64u){
        const CutTriangle tri=source[first+i];
        if((tri.pad0&NativeLampTag)==0u)continue;
        if(!sourceBlock)header.InterlockedOr(8,1,ignored);
        uint ticket;
        header.InterlockedAdd(0,1,ticket);
        if(ticket<capacity)target[ticket]=tri;
    }
}

// The original cut-cache generation remains valid for all other sources.
[numthreads(1,1,1)]
void RetireLampSource(uint3 id:SV_DispatchThreadID){
    RWStructuredBuffer<uint4> state=ResourceDescriptorHeap[retireStateUav];
    uint4 current=state[0];current.w=1u;state[0]=current;
}
