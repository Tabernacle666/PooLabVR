// GPU equivalent of ApplyFeedback, CompleteDemand and RefreshMergedCuts.
// Source IDs and dependency links are baked once, independent of the camera.
struct Group {float4 sphere;float error;uint firstCluster,clusterCount,depth;};
struct Cluster {float4 sphere;uint refinedGroup,firstVertex,vertexCount,firstIndex;uint indexCount,group;uint2 pad;};
struct Job {
    uint model,slot,first,count;
    uint2 dest0,dest1;
    uint firstRef,revision,remap,limit;
};
StructuredBuffer<Group> Groups:register(t0);
StructuredBuffer<Cluster> Clusters:register(t1);
StructuredBuffer<uint> Parents:register(t2);
StructuredBuffer<uint> Demand:register(t3);
StructuredBuffer<uint> Species:register(t4);
StructuredBuffer<uint> Eligible:register(t5);
StructuredBuffer<uint2> Clas:register(t6);
StructuredBuffer<uint> Data:register(t7);
StructuredBuffer<Job> Jobs:register(t8);
StructuredBuffer<uint> Desired:register(t9);
StructuredBuffer<uint> Remap:register(t10);
StructuredBuffer<uint4> Resident:register(t11);
RWStructuredBuffer<uint> Open:register(u0);
RWStructuredBuffer<uint4> Meta:register(u1);
RWStructuredBuffer<uint2> Addresses:register(u2);
RWStructuredBuffer<uint4> Overrides:register(u3);
RWStructuredBuffer<uint2> Refs:register(u4);
RWStructuredBuffer<uint4> Args:register(u5);
RWStructuredBuffer<uint2> Dest:register(u6);
RWStructuredBuffer<uint> Control:register(u7);
RWStructuredBuffer<uint4> Cache:register(u8);
cbuffer Config:register(b0){
    uint ng,nm,nv,nj;
    uint2 refsVA;uint grassFirst,capacity;
    uint variantBase,sourceBase,cacheBase,jobWidth;
};
cbuffer Pass:register(b1){uint depth,unused;};
static const uint Invalid=0xffffffffu;

void Seed(uint g){
    if(g>=ng)return;
    if(g==0){
#ifdef OASIS_NODE
        Control[3]=2;
#else
        Control[3]=1;
#endif
    }
    uint model=Data[2*g],minimum=Data[2*g+1];
    bool root=Parents[2*g+1]==0;
    bool wanted=Demand[g]!=0||Species[model]>=minimum;
    Open[g]=uint(root||(wanted&&(Eligible[g]&1u)!=0));
}
#ifdef OASIS_NODE
struct Grid {uint3 size:SV_DispatchGrid;};
[Shader("node")][NodeLaunch("broadcasting")][NodeIsProgramEntry]
[NodeMaxDispatchGrid(65535,256,1)][NumThreads(128,1,1)]
void SeedNode(DispatchNodeInputRecord<Grid> input,uint3 id:SV_DispatchThreadID){
    Seed(id.x+id.y*65535u*128u);
}
#else
[numthreads(128,1,1)]
void ForestSeed(uint3 id:SV_DispatchThreadID){Seed(id.x+id.y*65535u*128u);}
[numthreads(128,1,1)]
void ForestParents(uint3 id:SV_DispatchThreadID){
    uint g=id.x+id.y*65535u*128u;
    if(g>=ng||Groups[g].depth!=depth||Open[g]==0)return;
    uint first=Parents[2*g],n=Parents[2*g+1];
    for(uint i=0;i<n;++i)InterlockedOr(Open[Parents[first+i]],1u);
}
// The full requested DAG is reported to the residency owner separately.
// All actual cuts use the resident parent-closed subset, never missing CLAS.
[numthreads(128,1,1)]
void ForestResident(uint3 id:SV_DispatchThreadID){
    uint g=id.x+id.y*65535u*128u;
    if(g<ng&&Resident[g].x==Invalid)Open[g]=0;
}
[numthreads(128,1,1)]
void ForestChanged(uint3 id:SV_DispatchThreadID){
    uint g=id.x+id.y*65535u*128u;
    if(g>=ng)return;
    if(Open[g]!=Open[g+ng])InterlockedOr(Control[4+Data[2*g]],1u);
    Open[g+ng]=Open[g];
}
[numthreads(64,1,1)]
void ForestAvailability(uint3 tid:SV_DispatchThreadID){
    uint v=tid.x;
    if(v>=nv)return;
    uint b=variantBase+4*v;
    uint off=Data[b],n=Data[b+1];
    if(n==0)return; // merged
    bool allowed=true;
    for(uint j=0;j<n;++j)if(Open[Data[off+j]]==0){allowed=false;break;}
    if(Meta[2*nm+v].y!=uint(allowed))InterlockedOr(Control[1],1);
    Meta[2*nm+v].y=uint(allowed);
}

groupshared uint scan[128],cursor,maxError;
[numthreads(128,1,1)]
void ForestAssemble(uint3 group:SV_GroupID,uint lane:SV_GroupIndex){
    uint row=group.x+group.y*jobWidth;
    if(row>=nj)return;
    Job job=Jobs[row];
    bool edited=job.slot!=Invalid;
    uint model=job.model;
    uint merged=Meta[2*model+1].z;
    uint variant=edited?Desired[row-cacheBase]:merged;
    if(edited&&variant!=merged){
        const uint first=Meta[2*model+1].x;
        while(variant>first&&Meta[2*nm+variant].y==0) --variant;
    }
    uint4 prior=Cache[row];
    if(prior.w!=0&&prior.y==job.revision&&prior.z==variant&&
        (variant!=merged||Control[4+model]==0))return;
    uint b=variantBase+4*variant;
    uint start=variant==merged?job.first:Data[b+2];
    uint n=variant==merged?job.count:Data[b+3];
    if(lane==0){cursor=0;maxError=0;}
    GroupMemoryBarrierWithGroupSync();
    // Stable ordered prefix per wave block. A replacement maps a source
    // cluster to all its fragments, including the unmodified owners.
    for(uint base=0;base<n;base+=128u){
        uint i=base+lane,id=0,first=0,count=0;
        if(i<n){
            id=Data[start+i];
            Cluster c=Clusters[id];
            bool include=true;
            if(variant==merged){
                include=Open[c.group]!=0;
                if(include&&c.refinedGroup!=Invalid){
                    include=Open[c.refinedGroup]==0;
                    if(include)InterlockedMax(maxError,asuint(Groups[c.refinedGroup].error));
                }
            }
            if(include){
                count=1;
                if(edited){
                    uint at=job.remap+2*(id-grassFirst);
                    first=Remap[at];count=Remap[at+1];
                }
            }
        }
        scan[lane]=count;
        GroupMemoryBarrierWithGroupSync();
        for(uint shift=1;shift<128;shift*=2){
            uint plus=lane>=shift?scan[lane-shift]:0;
            GroupMemoryBarrierWithGroupSync();
            scan[lane]+=plus;
            GroupMemoryBarrierWithGroupSync();
        }
        uint dst=job.firstRef+cursor+scan[lane]-count;
        for(uint j=0;j<count;++j){
            uint source=edited?Remap[first+j]:id;
            if(dst+j-job.firstRef<job.limit&&dst+j<capacity)Refs[dst+j]=Clas[source];
        }
        GroupMemoryBarrierWithGroupSync();
        if(lane==0)cursor+=scan[127];
        GroupMemoryBarrierWithGroupSync();
    }
    if(lane!=0)return;
    if(cursor==0||cursor>job.limit||cursor>capacity-job.firstRef){
        // Retain the old address, invalidate the cache hit and retry next frame.
        Cache[row].w=0;InterlockedOr(Control[2],1);InterlockedOr(Control[1],1);return;
    }
    uint bank=prior.x^1u;
    uint2 address=bank!=0?job.dest1:job.dest0;
    uint slot;InterlockedAdd(Control[0],1,slot);
    uint64_t p=(uint64_t(refsVA.y)<<32)+refsVA.x+uint64_t(job.firstRef)*8;
    Args[slot]=uint4(cursor,0,uint(p),uint(p>>32));
    Dest[slot]=address;
    Cache[row]=uint4(bank,job.revision,variant,1);
    if(edited)Overrides[job.slot]=uint4(address,row-cacheBase+1,cursor);
    else{
        Addresses[merged]=address;
        Meta[nm*2+merged]=uint4(maxError,1,0,cursor);
        // Merged consumers already keep their own partitions unstable.
    }
}
[numthreads(64,1,1)]
void ForestRefineReset(uint3 id:SV_DispatchThreadID){
    if(id.x<4+nm)Control[id.x]=0;
}
#endif
