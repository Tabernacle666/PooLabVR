// Direct HLSL port of Vulkan forest_partition_setup.comp,
// forest_select.comp, forest_partition_aggregate.comp at 7e27b9e3.
// No CPU per-instance cut. One stable partition owns each block; only
// unstable, entered, crossing, aged or explicitly invalidated partitions run.
static const uint Invalid=0xffffffffu;
struct Geometry {uint4 a,b;float4 sphere,color;float alphaCutoff;uint alphaMask;uint2 pad;};
struct Node {float4 sphere;float error;uint group,firstChild,escape;};
struct Instance {float4 transform;uint4 data;};
static const uint ModelSlots=32;
static const uint TreeModels=8;
static const uint GrassModel=14;
struct Partition {float4 lo,hi;uint4 range;uint demand[ModelSlots];uint4 state;};
cbuffer ForestFrame : register(b0){
    row_major float4x4 vp[2];
    float4 eyes[2]; // world xyz, projection scale in pixels
    uint4 counts; // instances, geometries, groups, models
    float4 params; // pixel threshold, ground Y, unused, force classification
    uint4 ptlas; // variant count, selected grass model, partitions, serial
    float4 flora; // fern reach, fruit reach, fern density fraction, fruit density
};
StructuredBuffer<Geometry> geos : register(t0);
StructuredBuffer<Node> nodes : register(t1);
StructuredBuffer<Instance> instances : register(t2);
StructuredBuffer<uint4> blasCache : register(t3);
StructuredBuffer<uint> dispatchShape : register(t4);
RWStructuredBuffer<Partition> partitions : register(u0);
RWStructuredBuffer<uint4> activeBlocks : register(u1);
RWStructuredBuffer<uint> dispatchArgs : register(u2);
RWStructuredBuffer<uint> status : register(u3); // refs, overflow, partitions, instances
RWStructuredBuffer<uint> instanceBlas : register(u4);
RWStructuredBuffer<uint> groupDemand : register(u5);
RWStructuredBuffer<uint> speciesDemand : register(u6);

float3 instanceScale(Instance i){
    return float3(i.transform.z,i.data.x==GrassModel?asfloat(i.data.w):i.transform.z,i.transform.z);
}
float maxScale(Instance i){float3 s=instanceScale(i);return max(s.x,s.y);}
float3 worldPosition(Instance i,float3 p){
    p*=instanceScale(i);
    float c=cos(i.transform.w),s=sin(i.transform.w);
    return float3(c*p.x+s*p.z,p.y,-s*p.x+c*p.z)+float3(i.transform.x,params.y,i.transform.y);
}
float4 worldSphere(Instance i,float4 sphere){return float4(worldPosition(i,sphere.xyz),sphere.w*maxScale(i));}
[numthreads(128,1,1)]
void ForestClear(uint3 id:SV_DispatchThreadID){
    uint i=id.x;
    if(i<counts.z)groupDemand[i]=0;
    if(i<counts.w)speciesDemand[i]=0;
    if(i<4)status[i]=0;
    if(i<4)dispatchArgs[i]=(i==1||i==2)?1:0;
}
uint CullBits(float4 p){
    uint b=0;
    if(p.x < -p.w)b|=1;if(p.x > p.w)b|=2;
    if(p.y < -p.w)b|=4;if(p.y > p.w)b|=8;
    if(p.z > p.w)b|=16;if(p.z < 0)b|=32;
    return b;
}
uint Cover(Partition p,float radius){
    if(radius<=0)return 0;
    float2 center=(eyes[0].xz+eyes[1].xz)*.5;
    float2 nearDistance=max(max(p.lo.xz-center,center-p.hi.xz),0);
    float2 farDistance=max(abs(p.lo.xz-center),abs(p.hi.xz-center));
    if(max(nearDistance.x,nearDistance.y)>radius)return 0;
    return max(farDistance.x,farDistance.y)<=radius?2u:1u;
}
[numthreads(128,1,1)]
void ForestPartitionSetup(uint3 tid:SV_DispatchThreadID){
    uint id=tid.x;if(id>=ptlas.z)return;
    Partition p=partitions[id];uint visible=0;bool crossing=false;
    for(uint eye=0;eye<2;++eye){
        uint andBits=63,orBits=0;
        for(uint n=0;n<8;++n){
            float3 corner=float3((n&1)?p.hi.x:p.lo.x,(n&2)?p.hi.y:p.lo.y,(n&4)?p.hi.z:p.lo.z);
            uint bits=CullBits(mul(float4(corner,1),vp[eye]));
            andBits&=bits;orBits|=bits;
        }
        if(andBits==0){visible|=1u<<eye;crossing=crossing||((orBits&31u)!=0);}
    }
    if(counts.w>TreeModels){
        uint fern=Cover(p,flora.z>0?flora.x:0),fruit=Cover(p,flora.w>0?flora.y:0);
        visible|=(fern<<2)|(fruit<<4);
        crossing=crossing||fern==1u||fruit==1u;
    }
    bool entered=(visible&~p.range.w)!=0||((visible^p.range.w)&~3u)!=0;
    bool aged=ptlas.w-p.range.z>=64;
    partitions[id].range.w=visible;
    if(params.w==0&&p.state.x==0&&!aged&&!crossing&&!entered)return;
    partitions[id].range.z=ptlas.w;
    [unroll] for(uint m=0;m<ModelSlots;++m)partitions[id].demand[m]=0;
    partitions[id].state=0;
    uint blocks=(p.range.y+1023u)/1024u,first;
    InterlockedAdd(dispatchArgs[0],blocks*8u,first);first/=8u;
    for(uint i=0;i<blocks;++i){
        uint start=i*1024u;activeBlocks[first+i]=uint4(p.range.x+start,min(1024u,p.range.y-start),id,0);
    }
    InterlockedAdd(status[2],1);InterlockedAdd(status[3],p.range.y);
}
// Indirect dispatch can cross DX12's per-dimension group limit at high density.
// Keep the full 1D group count separately; flatten the 2D dispatch in consumers.
[numthreads(1,1,1)]
void ForestDispatchShape(){
    uint total=dispatchArgs[0];
    const uint width=65528u; // multiple of eight groups per partition block
    dispatchArgs[3]=total;
    dispatchArgs[0]=min(total,width);
    dispatchArgs[1]=max(1u,(total+width-1u)/width);
    dispatchArgs[2]=1u;
}
groupshared uint localDemand[ModelSlots];
groupshared uint localRefs,localUnstable;
bool Refine(Instance i,float4 sphere,float error){
    if(error>=3.0e38)return true;
    float4 w=worldSphere(i,sphere);float e=error*maxScale(i);
    float a=e*eyes[0].w/max(length(w.xyz-eyes[0].xyz)-w.w,.04);
    float b=e*eyes[1].w/max(length(w.xyz-eyes[1].xyz)-w.w,.04);
    return max(a,b)>params.x;
}
void RequestMerged(Instance i,uint model){
    for(uint g=0;g<counts.y;++g){
        Geometry geo=geos[g];if(geo.a.x!=model)continue;
        uint node=geo.b.x,end=node+geo.b.z;
        while(node<end){
            Node n=nodes[node];
            if(!Refine(i,n.sphere,n.error)){node=n.escape;continue;}
            if(n.group==Invalid){node=n.firstChild;continue;}
            InterlockedOr(groupDemand[n.group],1u);node=n.escape;
        }
    }
}
void ClassifyBlas(uint id,Instance i){
    uint model=i.data.x;
    if(model==GrassModel)model=ptlas.y;
    float4 sphere=asfloat(blasCache[model*2]);
    uint4 range=blasCache[model*2+1];
    // Grass is persistent territorial geometry like trees. Its habitat
    // determines presence; projected error alone determines its CLOD cut.
    // Existing explicit fern/fruit visibility controls remain unchanged.
    if(model>=TreeModels&&model<GrassModel){
        bool fern=model<TreeModels+3u;
        float reach=fern?flora.x:flora.y,density=fern?flora.z:flora.w;
        float2 delta=abs(i.transform.xy-(eyes[0].xz+eyes[1].xz)*.5);
        float random=float(i.data.w&0x00ffffffu)/16777215.0;
        if(reach<=0||density<=0||max(delta.x,delta.y)>reach||(density<1&&random>=density)){
            // Persistent coarse BLAS; zero instance mask, not a fake empty cut.
            instanceBlas[id]=range.x|0x80000000u;return;
        }
    }
    float4 w=worldSphere(i,sphere);
    float p0=eyes[0].w/max(length(w.xyz-eyes[0].xyz)-w.w,.04);
    float p1=eyes[1].w/max(length(w.xyz-eyes[1].xyz)-w.w,.04);
    float scale=max(p0,p1)*maxScale(i);
    uint chosen=range.x,desired=range.x+range.y-1,offset=counts.w*2;
    for(uint v=range.x;v<range.x+range.y;++v){
        uint4 variant=blasCache[offset+v];
        if(variant.y!=0)chosen=v;
        if(asfloat(variant.x)*scale<=params.x){desired=v;break;}
    }
    bool merged=desired==range.x+range.y-1&&range.z!=Invalid;
    if(merged){
        if(blasCache[offset+range.z].y!=0)chosen=range.z;
        RequestMerged(i,model);
    }else{
        InterlockedMax(localDemand[model],desired+1);
        if(chosen!=desired&&range.z!=Invalid&&blasCache[offset+range.z].y!=0&&
           asfloat(blasCache[offset+range.z].x)<asfloat(blasCache[offset+chosen].x))chosen=range.z;
    }
    instanceBlas[id]=chosen;
    if(merged||chosen!=desired)InterlockedAdd(localUnstable,1);
    InterlockedAdd(localRefs,blasCache[offset+chosen].w);
}
[numthreads(128,1,1)]
void ForestSelect(uint3 group:SV_GroupID,uint lane:SV_GroupIndex){
    const uint flatGroup=group.x+65528u*group.y;
    if(flatGroup>=dispatchShape[3])return;
    if(lane<ModelSlots)localDemand[lane]=0;
    if(lane==0){localRefs=0;localUnstable=0;}
    GroupMemoryBarrierWithGroupSync();
    uint4 b=activeBlocks[flatGroup/8u];
    uint offset=(flatGroup%8u)*128u+lane;
    if(offset<b.y){uint id=b.x+offset;ClassifyBlas(id,instances[id]);}
    GroupMemoryBarrierWithGroupSync();
    uint partitionId=b.z;
    if(lane<counts.w&&localDemand[lane]!=0)InterlockedMax(partitions[partitionId].demand[lane],localDemand[lane]);
    if(lane==0){
        InterlockedAdd(partitions[partitionId].state.x,localUnstable);
        uint previous;InterlockedAdd(partitions[partitionId].state.y,localRefs,previous);
        if(previous>0xffffffffu-localRefs)InterlockedOr(partitions[partitionId].state.z,1);
    }
}
[numthreads(128,1,1)]
void ForestPartitionAggregate(uint3 tid:SV_DispatchThreadID){
    uint id=tid.x;if(id>=ptlas.z)return;
    Partition p=partitions[id];
    for(uint i=0;i<counts.w;++i)if(p.demand[i]!=0)InterlockedMax(speciesDemand[i],p.demand[i]);
    uint previous;InterlockedAdd(status[0],p.state.y,previous);
    if(previous>0xffffffffu-p.state.y||p.state.z!=0)InterlockedOr(status[1],1);
}
