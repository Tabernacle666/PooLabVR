static const uint Invalid=0xffffffffu;
static const uint PartitionDirty=1u,PartitionMergedDemand=2u;
static const uint FogBandShift=8u,FogBandMask=31u;
struct Geometry {uint4 a,b;float4 sphere,color;float alphaCutoff;uint alphaMask;uint2 pad;};
struct Node {float4 sphere;float error;uint group,firstChild,escape;};
#include "mg2_pose.hlsli"
#include "mg2_fog.hlsli"
static const uint ModelSlots=32;
struct Partition {float4 lo,hi;uint4 range;uint demand[ModelSlots];uint4 state;float4 classifiedEyes[2];};
cbuffer Mg2Frame : register(b0){
    row_major float4x4 vp[2];
    float4 eyes[2];
    uint4 counts;
    float4 params;
    uint4 ptlas;
    uint4 changedFixedFrom[8];
    uint4 changedMergedModels;
    float4 fogAir,fogOptics;
};
StructuredBuffer<Geometry> geos : register(t0);
StructuredBuffer<Node> nodes : register(t1);
StructuredBuffer<Instance> instances : register(t2);
StructuredBuffer<uint4> blasCache : register(t3);
StructuredBuffer<uint> dispatchShape : register(t4);
RWStructuredBuffer<Partition> partitions : register(u0);
RWStructuredBuffer<uint4> activeBlocks : register(u1);
RWStructuredBuffer<uint> dispatchArgs : register(u2);
RWStructuredBuffer<uint> status : register(u3);
RWStructuredBuffer<uint> instanceBlas : register(u4);
RWStructuredBuffer<uint> groupDemand : register(u5);
RWStructuredBuffer<uint> speciesDemand : register(u6);
RWStructuredBuffer<uint> mergedDemand : register(u7);
uint DemandWords(){return (counts.z+31u)/32u;}
uint DemandIndex(uint partition,uint word){return word*ptlas.z+partition;}

StructuredBuffer<float3> renderCenters:register(t5);
float maxScale(Instance i){float3 s=Mg2Scale(i);return max(s.z,max(s.x,s.y));}
float3 worldPosition(Instance i,float3 p){
    return Mg2Rotate(i,p*Mg2Scale(i))+Mg2Anchor(i)+renderCenters[Mg2PartitionId(i)];
}
float4 worldSphere(Instance i,float4 sphere){return float4(worldPosition(i,sphere.xyz),sphere.w*maxScale(i));}
[numthreads(128,1,1)]
void Mg2Clear(uint3 id:SV_DispatchThreadID){
    uint i=id.x;
    if(i<counts.z)groupDemand[i]=0;
    if(i<DemandWords())groupDemand[counts.z+i]=0;
    if(i<counts.w)speciesDemand[i]=0;
    if(i<4)status[i]=0;
    if(i<4)dispatchArgs[i]=(i==1||i==2)?1:0;
}
[numthreads(128,1,1)]
void Mg2PartitionSetup(uint3 tid:SV_DispatchThreadID){
    uint id=tid.x;if(id>=ptlas.z)return;
    Partition p=partitions[id];

    const uint liveCount=uint(p.lo.w);
    if(params.z==0&&liveCount==0&&p.state.x==0)return;
    const uint slotCount=(params.z!=0||liveCount==0)?p.range.y:liveCount;

    uint lowBand=16u,highBand=16u;
    if(liveCount!=0&&fogOptics.x>0.f&&dot(fogAir.xyz,fogAir.xyz)>.5f){
        const float3 center=renderCenters[id]+(p.lo.xyz+p.hi.xyz)*.5f;
        const float3 extent=(p.hi.xyz-p.lo.xyz)*.5f;
        const float h=dot(abs(fogAir.xyz),extent);
        lowBand=Mg2FogBand(fogAir,fogOptics.y,fogOptics.x,eyes[0],eyes[1],center-fogAir.xyz*h*.5f);
        highBand=Mg2FogBand(fogAir,fogOptics.y,fogOptics.x,eyes[0],eyes[1],center+fogAir.xyz*h*.5f);
    }
    const uint fogBands=liveCount!=0?(lowBand|(highBand<<5u)):0u;
    const bool fogChanged=fogBands!=((p.state.x>>FogBandShift)&1023u);
    bool publicationChanged=(p.range.w&changedMergedModels.x)!=0;
    [unroll] for(uint m=0;m<ModelSlots;++m){
        uint changed=changedFixedFrom[m/4u][m%4u];
        if(changed!=0&&(p.demand[m]>=changed||(p.range.w&(1u<<m))!=0))publicationChanged=true;
    }

    bool moved=false;
    [unroll] for(uint k=0;k<2;++k){
        float4 last=p.classifiedEyes[k];
        float3 delta=(eyes[k].xyz-renderCenters[id])-last.xyz;
        moved=moved||eyes[k].w!=last.w||length(delta)>=asfloat(p.state.w);
    }

    bool classify=params.z!=0||params.w!=0||(p.state.x&PartitionDirty)!=0||
        moved||publicationChanged||fogChanged;
    if(!classify)return;
    partitions[id].range.z=ptlas.w;
    partitions[id].range.w=0;
    [unroll] for(uint m=0;m<ModelSlots;++m)partitions[id].demand[m]=0;
    partitions[id].state=uint4(fogBands<<FogBandShift,0,0,asuint(3.0e38f));
    [unroll] for(uint j=0;j<2;++j)
        partitions[id].classifiedEyes[j]=float4(eyes[j].xyz-renderCenters[id],eyes[j].w);

    for(uint word=0;word<DemandWords();++word)mergedDemand[DemandIndex(id,word)]=0;
    uint blocks=(slotCount+255u)/256u,first;
    InterlockedAdd(dispatchArgs[0],blocks*2u,first);first/=2u;
    for(uint i=0;i<blocks;++i){
        uint start=i*256u;activeBlocks[first+i]=uint4(p.range.x+start,min(256u,slotCount-start),id,fogBands);
    }
    InterlockedAdd(status[2],1);InterlockedAdd(status[3],slotCount);
}

[numthreads(1,1,1)]
void Mg2DispatchShape(){
    uint total=dispatchArgs[0];
    const uint width=65528u;
    dispatchArgs[3]=total;
    dispatchArgs[0]=min(total,width);
    dispatchArgs[1]=max(1u,(total+width-1u)/width);
    dispatchArgs[2]=1u;
}
groupshared uint localDemand[ModelSlots];
groupshared uint localRefs,localFlags,localMargin,localMergedModels;
groupshared float3 fogCenter;
groupshared float fogExtent;

void TrackMargin(float error,float2 distances,float modelScale,float transmission){
    if(error>0.0){
        float2 slack=distances-(error*modelScale*transmission/params.x)*float2(eyes[0].w,eyes[1].w);
        float margin=abs(min(slack.x,slack.y));

        float tolerance=1.0e-6*max(1.0,max(distances.x,distances.y));
        InterlockedMin(localMargin,asuint(max(0.0,margin-tolerance)));
    }
}
bool CutFits(float error,float scale,float2 distances,float modelScale,float transmission){
    TrackMargin(error,distances,modelScale,transmission);
    return error*scale*transmission<=params.x;
}

float FogWeight(Instance i,float4 w,uint bands){
    if(bands==(16u|(16u<<5u)))return 1.f;
    const float3 center=fogCenter;
    const float extent=fogExtent;
    if(extent<=.04f)return float(max(bands&FogBandMask,bands>>5u))/16.f;
    const float h=dot(w.xyz-center,fogAir.xyz);
    const float low=float(bands&FogBandMask),high=float(bands>>5u);
    const float a=saturate((h-w.w)/extent+.5f),b=saturate((h+w.w)/extent+.5f);
    return ceil(max(lerp(low,high,a),lerp(low,high,b)))/16.f;
}
bool Refine(Instance i,float4 sphere,float error,uint bands){
    if(error>=3.0e38)return true;
    float4 w=worldSphere(i,sphere);float modelScale=maxScale(i),e=error*modelScale;
    float2 distances=max(float2(length(w.xyz-eyes[0].xyz),length(w.xyz-eyes[1].xyz))-w.w,.04);

    const float transmission=FogWeight(i,w,bands);
    TrackMargin(error,distances,modelScale,transmission);
    float a=e*eyes[0].w*transmission/distances.x;
    float b=e*eyes[1].w*transmission/distances.y;
    return max(a,b)>params.x;
}
void RequestMerged(Instance i,uint model,uint bands){
    const uint part=Mg2PartitionId(i);
    for(uint g=0;g<counts.y;++g){
        Geometry geo=geos[g];if(geo.a.x!=model)continue;
        uint node=geo.b.x,end=node+geo.b.z;
        while(node<end){
            Node n=nodes[node];
            if(!Refine(i,n.sphere,n.error,bands)){node=n.escape;continue;}
            if(n.group==Invalid){node=n.firstChild;continue;}
            InterlockedOr(mergedDemand[DemandIndex(part,n.group/32u)],1u<<(n.group%32u));
            node=n.escape;
        }
    }
}
void ClassifyBlas(uint id,Instance i,uint bands){
    uint model=i.data.x;
    float4 sphere=asfloat(blasCache[model*2]);
    uint4 range=blasCache[model*2+1];
    if(i.data.y==0u){instanceBlas[id]=range.x|0x80000000u;return;}
    float4 w=worldSphere(i,sphere);
    float2 distances=max(float2(length(w.xyz-eyes[0].xyz),length(w.xyz-eyes[1].xyz))-w.w,.04);
    float p0=eyes[0].w/distances.x;
    float p1=eyes[1].w/distances.y;
    float scale=max(p0,p1)*maxScale(i);
    const float transmission=FogWeight(i,w,bands);
    uint chosen=range.x,desired=range.x+range.y-1,offset=counts.w*2;
    for(uint v=range.x;v<range.x+range.y;++v){
        uint4 variant=blasCache[offset+v];
        if(variant.y!=0)chosen=v;
        if(CutFits(asfloat(variant.x),scale,distances,maxScale(i),transmission)){desired=v;break;}
    }
    bool merged=desired==range.x+range.y-1&&range.z!=Invalid;
    if(merged){
        if(blasCache[offset+range.z].y!=0)chosen=range.z;
        RequestMerged(i,model,bands);
    }else{
        InterlockedMax(localDemand[model],desired+1);
        if(chosen!=desired&&range.z!=Invalid&&blasCache[offset+range.z].y!=0&&
           asfloat(blasCache[offset+range.z].x)<asfloat(blasCache[offset+chosen].x))chosen=range.z;
    }

    if(merged||(chosen!=desired&&range.z!=Invalid))InterlockedOr(localMergedModels,1u<<model);
    if(merged)InterlockedOr(localFlags,PartitionMergedDemand);
    instanceBlas[id]=chosen;
    InterlockedAdd(localRefs,blasCache[offset+chosen].w);
}
[numthreads(128,1,1)]
void Mg2Select(uint3 group:SV_GroupID,uint lane:SV_GroupIndex){
    const uint flatGroup=group.x+65528u*group.y;
    if(flatGroup>=dispatchShape[3])return;
    uint4 b=activeBlocks[flatGroup/2u];
    uint offset=(flatGroup%2u)*128u+lane;
    if(lane<ModelSlots)localDemand[lane]=0;
    if(lane==0){
        localRefs=0;localFlags=0;localMargin=asuint(3.0e38f);localMergedModels=0;
        if(b.w!=0u&&b.w!=(16u|(16u<<5u))){
            const Partition p=partitions[b.z];
            fogCenter=renderCenters[b.z]+(p.lo.xyz+p.hi.xyz)*.5f;
            fogExtent=dot(abs(fogAir.xyz),(p.hi.xyz-p.lo.xyz)*.5f);
        }else{fogCenter=0.f;fogExtent=0.f;}
    }
    GroupMemoryBarrierWithGroupSync();
    if(offset<b.y){uint id=b.x+offset;ClassifyBlas(id,instances[id],b.w);}
    GroupMemoryBarrierWithGroupSync();
    uint partitionId=b.z;
    if(lane<counts.w&&localDemand[lane]!=0)InterlockedMax(partitions[partitionId].demand[lane],localDemand[lane]);
    if(lane==0){
        InterlockedMin(partitions[partitionId].state.w,localMargin);
        InterlockedOr(partitions[partitionId].state.x,localFlags);
        InterlockedOr(partitions[partitionId].range.w,localMergedModels);
        uint previous;InterlockedAdd(partitions[partitionId].state.y,localRefs,previous);
        if(previous>0xffffffffu-localRefs)InterlockedOr(partitions[partitionId].state.z,1);
    }
}
[numthreads(128,1,1)]
void Mg2PartitionAggregate(uint3 tid:SV_DispatchThreadID){
    uint id=tid.x;if(id>=ptlas.z)return;
    Partition p=partitions[id];
    for(uint i=0;i<counts.w;++i)if(p.demand[i]!=0)InterlockedMax(speciesDemand[i],p.demand[i]);
    if((p.state.x&PartitionMergedDemand)!=0){

        for(uint word=0;word<DemandWords();++word){
            uint bits=mergedDemand[DemandIndex(id,word)];
            if(bits!=0)InterlockedOr(groupDemand[counts.z+word],bits);
        }
    }
    uint previous;InterlockedAdd(status[0],p.state.y,previous);
    if(previous>0xffffffffu-p.state.y||p.state.z!=0)InterlockedOr(status[1],1);
}
[numthreads(128,1,1)]
void Mg2ResolveMergedDemand(uint3 tid:SV_DispatchThreadID){
    uint g=tid.x;if(g>=counts.z)return;
    if((groupDemand[counts.z+g/32u]&(1u<<(g%32u)))!=0)
        InterlockedMax(groupDemand[g],1u);
}
