// Port of Vulkan forest_hit_propagate.comp and forest_hit_resolve.comp.
// Only committed alpha-tested intersections may write hitSamples.
static const uint Invalid=0xffffffffu;
struct Group {float4 sphere;float error;uint firstCluster,clusterCount,depth;};
struct Cluster {float4 sphere;uint refinedGroup,firstVertex,vertexCount,firstIndex;uint indexCount,group;uint2 pad;};
cbuffer ForestFrame:register(b0){
    row_major float4x4 vp[2];float4 eyes[2];uint4 counts;float4 params;uint4 ptlas;
};
StructuredBuffer<Group> hitGroups:register(t0);
StructuredBuffer<Cluster> clusters:register(t1);
StructuredBuffer<uint4> residentGroups:register(t2);
StructuredBuffer<uint> links:register(t3);
StructuredBuffer<uint> groupDemand:register(t4);
RWStructuredBuffer<uint> hitSamples:register(u0);
RWStructuredBuffer<uint4> history:register(u1);
RWStructuredBuffer<uint> eligible:register(u2);
bool Recent(uint4 h){return h.x!=0&&ptlas.w-h.x<=32u;}
uint4 DirectOrPrevious(uint g){
    if(residentGroups[g].x==Invalid)return 0;
    uint4 old=history[g];uint sampleWidth=hitSamples[g];
    if(!Recent(old))old=0;
    if(old.x!=0)old.z=asuint(asfloat(old.z)*exp2(1.0/16.0));
    if(sampleWidth!=Invalid){
        uint smoothWidth=old.x!=0?min(old.z,sampleWidth):sampleWidth;
        return uint4(ptlas.w,sampleWidth,smoothWidth,0);
    }
    return old;
}
uint4 InheritHit(uint4 a,uint4 b){
    if(!Recent(b))return a;
    if(!Recent(a))return b;
    uint smoothWidth=min(a.z,b.z);
    if(b.x>a.x){a.x=b.x;a.y=b.y;}
    else if(b.x==a.x)a.y=min(a.y,b.y);
    a.z=smoothWidth;return a;
}
[numthreads(128,1,1)]
void ForestHitClear(uint3 id:SV_DispatchThreadID){
    if(id.x<counts.z)hitSamples[id.x]=Invalid;
    if(ptlas.y!=0&&id.x<128)hitSamples[counts.z+id.x]=Invalid;
}
[numthreads(128,1,1)]
void ForestHitPropagate(uint3 id:SV_DispatchThreadID){
    uint g=id.x,n=counts.z;if(g>=n)return;
    if(residentGroups[g].x==Invalid){history[n+g]=0;return;}
    uint4 newest=DirectOrPrevious(g);
    Group group=hitGroups[g];
    for(uint j=0;j<group.clusterCount;++j){
        uint finer=clusters[group.firstCluster+j].refinedGroup;
        if(finer!=Invalid)newest=InheritHit(newest,DirectOrPrevious(finer));
    }
    history[n+g]=newest;
}
[numthreads(128,1,1)]
void ForestHitResolve(uint3 id:SV_DispatchThreadID){
    uint g=id.x,n=counts.z;if(g>=n)return;
    uint4 newest=history[n+g];
    uint start=links[g*2u],count=links[g*2u+1u];
    bool loaded=residentGroups[g].x!=Invalid;
    float width=Recent(newest)?asfloat(newest.z):asfloat(0x7f7fffff);
    if(!loaded||!Recent(newest))for(uint j=0;j<count;++j){
        uint parent=links[start+j];uint4 h=history[n+parent];
        if(residentGroups[parent].x!=Invalid&&Recent(h))width=min(width,asfloat(h.z));
    }
    float error=hitGroups[g].error;
    const uint demand=groupDemand[g];
    if(demand>1u&&error<3.0e38)error+=asfloat(demand);
    bool keep=count==0||width<error;
    history[g]=newest;eligible[g]=(keep?1u:0u)|(hitSamples[g]!=Invalid?2u:0u);
}
