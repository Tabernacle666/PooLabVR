// Resolve stable CLAS IDs to actual resident GPU addresses in one batch.
// The BLAS operation consumes the contiguous slices without CPU readback.
StructuredBuffer<uint> clusterIds:register(t0);
StructuredBuffer<uint2> clasAddresses:register(t1);
RWStructuredBuffer<uint2> references:register(u0);
cbuffer GatherFrame:register(b0){uint count;uint3 reserved;};
[numthreads(128,1,1)]
void ForestBlasGather(uint3 group:SV_GroupID,uint lane:SV_GroupIndex){
    uint block=group.x+65535u*group.y;
    if(count==0u||block>(count-1u)/128u)return;
    uint base=block*128u;
    if(lane<count-base)references[base+lane]=clasAddresses[clusterIds[base+lane]];
}
