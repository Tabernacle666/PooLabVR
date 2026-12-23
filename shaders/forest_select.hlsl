// Direct HLSL port of Vulkan forest_partition_setup.comp,
// forest_select.comp, forest_partition_aggregate.comp at 7e27b9e3.
// No CPU per-instance cut. Only invalidated partitions run selection.
// Cache the exact union of ordinary merged-group requests per partition.
static const uint Invalid=0xffffffffu;
static const uint PartitionDirty=1u,PartitionMergedDemand=2u,PartitionGrassDemand=4u;
static const uint FogBandShift=8u,FogBandMask=31u;
struct Geometry {uint4 a,b;float4 sphere,color;float alphaCutoff;uint alphaMask;uint2 pad;};
struct Node {float4 sphere;float error;uint group,firstChild,escape;};
#include "forest_pose.hlsli"
#include "forest_fog.hlsli"
static const uint ModelSlots=32;
static const uint TreeModels=OASIS_FOREST_TREE_MODELS;
static const uint GrassModel=OASIS_FOREST_GRASS_MODEL;
struct Partition {float4 lo,hi;uint4 range;uint demand[ModelSlots];uint4 state;float4 classifiedEyes[2];};
cbuffer ForestFrame : register(b0){
    row_major float4x4 vp[2];
    float4 eyes[2]; // world xyz, projection scale in pixels
    uint4 counts; // instances, geometries, groups, models
    float4 params; // pixel threshold, argument pages, initial build, force classification
    uint4 ptlas; // variant count, first grass group, partitions, serial
    float4 flora; // affected stride, source group count, fern and fruit densities
    uint4 changedFixedFrom[8]; // lowest changed variant+1 per model, zero if unchanged
    uint4 changedMergedModels; // x: changed models, y: groups with traversal nodes
    float4 fogAir,fogOptics; // same spherical extinction as primary rays
    float4 herdX,herdZ,herdClock;
};
StructuredBuffer<Geometry> geos : register(t0);
StructuredBuffer<Node> nodes : register(t1);
StructuredBuffer<Instance> instances : register(t2);
StructuredBuffer<uint4> blasCache : register(t3);
StructuredBuffer<uint> dispatchShape : register(t4);
StructuredBuffer<uint4> grassOverrides : register(t5);
StructuredBuffer<uint> grassAffected : register(t6);
RWStructuredBuffer<Partition> partitions : register(u0);
RWStructuredBuffer<uint4> activeBlocks : register(u1);
RWStructuredBuffer<uint> dispatchArgs : register(u2);
RWStructuredBuffer<uint> status : register(u3); // refs, overflow, partitions, instances
RWStructuredBuffer<uint> instanceBlas : register(u4);
RWStructuredBuffer<uint> groupDemand : register(u5);
RWStructuredBuffer<uint> speciesDemand : register(u6);
RWStructuredBuffer<uint> grassDemand : register(u7);
RWStructuredBuffer<uint> mergedDemand : register(u8); // group-word major, partition minor
// Only an edited partition has a row. Bitset followed by exact per-source
// group maxima. The normal Boolean union still handles unaffected branches.
RWStructuredBuffer<uint> grassMerged : register(u9);
uint GrassWords(){return asuint(flora.x)-1u;}
uint GrassBase(float slot){return (uint(slot)-1u)*(GrassWords()+asuint(flora.y));}
uint DemandWords(){return (changedMergedModels.y+31u)/32u;}
uint DemandIndex(uint partition,uint word){return word*ptlas.z+partition;}

StructuredBuffer<float3> renderCenters:register(t7);
float maxScale(Instance i){float3 s=ForestScale(i);return max(s.x,s.y);}
float3 worldPosition(Instance i,float3 p){
    return ForestRotate(i,p*ForestScale(i))+ForestAnchor(i)+renderCenters[ForestPartitionId(i)];
}
float4 worldSphere(Instance i,float4 sphere){return float4(worldPosition(i,sphere.xyz),sphere.w*maxScale(i));}
[numthreads(128,1,1)]
void ForestClear(uint3 id:SV_DispatchThreadID){
    uint i=id.x;
    if(i<counts.z)groupDemand[i]=0;
    if(i<DemandWords())groupDemand[counts.z+i]=0;
    if(i<counts.w)speciesDemand[i]=0;
    if(i==0&&params.z!=0)grassDemand[0]=ptlas.w;
    if(i<4)status[i]=0;
    if(i<4)dispatchArgs[i]=(i==1||i==2)?1:0;
}
[numthreads(128,1,1)]
void ForestPartitionSetup(uint3 tid:SV_DispatchThreadID){
    uint id=tid.x;if(id>=ptlas.z)return;
    Partition p=partitions[id];
    // NVAPI initializes every slot on a fresh build. A retired block must
    // clear its masks once before its fence can return it to the free list.
    const uint liveCount=uint(p.lo.w);
    if(params.z==0&&liveCount==0&&p.state.x==0)return;
    const uint slotCount=(params.z!=0||liveCount==0)?p.range.y:liveCount;
    // Sample a low and a high sightline in the partition once, rather
    // than requiring extinction of its entire bounding sphere. Ordinary
    // CLOD then uses the transmission band of each instance/group.
    uint lowBand=16u,highBand=16u;
    if(liveCount!=0&&fogOptics.x>0.f&&dot(fogAir.xyz,fogAir.xyz)>.5f){
        const float3 center=renderCenters[id]+(p.lo.xyz+p.hi.xyz)*.5f;
        const float3 extent=(p.hi.xyz-p.lo.xyz)*.5f;
        const float h=dot(abs(fogAir.xyz),extent);
        lowBand=ForestFogBand(fogAir,fogOptics.y,fogOptics.x,eyes[0],eyes[1],center-fogAir.xyz*h*.5f);
        highBand=ForestFogBand(fogAir,fogOptics.y,fogOptics.x,eyes[0],eyes[1],center+fogAir.xyz*h*.5f);
    }
    const uint fogBands=liveCount!=0?(lowBand|(highBand<<5u)):0u;
    const bool fogChanged=fogBands!=((p.state.x>>FogBandShift)&1023u);
    bool publicationChanged=(p.range.w&changedMergedModels.x)!=0;
    [unroll] for(uint m=0;m<ModelSlots;++m){
        uint changed=changedFixedFrom[m/4u][m%4u];
        if(changed!=0&&(p.demand[m]>=changed||(p.range.w&(1u<<m))!=0))publicationChanged=true;
    }
    // Compare against the last classification, so many small steps accumulate.
    // Eye positions must be relative to the partition, not the moving XR origin.
    bool moved=false;
    [unroll] for(uint k=0;k<2;++k){
        float4 last=p.classifiedEyes[k];
        float3 delta=(eyes[k].xyz-renderCenters[id])-last.xyz;
        moved=moved||eyes[k].w!=last.w||length(delta)>=asfloat(p.state.w);
    }
    // Optical band transitions invalidate only the affected partition;
    // the usual geometric movement margin remains in force.
    bool classify=params.z!=0||params.w!=0||(p.state.x&PartitionDirty)!=0||
        moved||publicationChanged||fogChanged;
    if(!classify){
        // Wind changes transforms, not the result of the previous MG2 cut.
        // Send grass blocks to PTLAS without touching demand, CLOD or BLAS.
        const bool grass=p.demand[GrassModel]!=0u||(p.range.w&(1u<<GrassModel))!=0u||
                         (p.state.x&PartitionGrassDemand)!=0u;
        if(herdClock.z!=0.f&&grass&&liveCount!=0u){
            const uint spans=(slotCount+255u)/256u;
            uint firstWind;InterlockedAdd(dispatchArgs[0],spans*2u,firstWind);
            for(uint w=0u;w<spans;++w){
                uint start=w*256u;
                activeBlocks[firstWind/2u+w]=uint4(p.range.x+start,min(256u,slotCount-start),id,Invalid);
            }
        }
        return;
    }
    partitions[id].range.z=ptlas.w;
    partitions[id].range.w=0;
    [unroll] for(uint m=0;m<ModelSlots;++m)partitions[id].demand[m]=0;
    partitions[id].state=uint4(fogBands<<FogBandShift,0,0,asuint(3.0e38f));
    [unroll] for(uint j=0;j<2;++j)
        partitions[id].classifiedEyes[j]=float4(eyes[j].xyz-renderCenters[id],eyes[j].w);
    // Clear on every replacement, including a recycled partition ID.
    // ForestSelect follows a UAV barrier and ORs the new exact union.
    for(uint word=0;word<DemandWords();++word)mergedDemand[DemandIndex(id,word)]=0;
    if(p.hi.w>0.f){
        const uint base=GrassBase(p.hi.w);
        if((p.state.x&PartitionDirty)!=0){
            // New or recycled binding. There is no valid previous bitset.
            for(uint k=0;k<GrassWords()+asuint(flora.y);++k)grassMerged[base+k]=0;
        }else if((p.state.x&PartitionGrassDemand)!=0){
            for(uint word=0;word<GrassWords();++word){
                uint bits=grassMerged[base+word];
                if(bits==0)continue;
                grassMerged[base+word]=0;
                while(bits!=0){
                    grassMerged[base+GrassWords()+word*32u+firstbitlow(bits)]=0;
                    bits&=bits-1u;
                }
            }
        }
    }
    uint blocks=(slotCount+255u)/256u,first;
    InterlockedAdd(dispatchArgs[0],blocks*2u,first);first/=2u;
    for(uint i=0;i<blocks;++i){
        uint start=i*256u;activeBlocks[first+i]=uint4(p.range.x+start,min(256u,slotCount-start),id,fogBands);
    }
    InterlockedAdd(status[2],1);InterlockedAdd(status[3],slotCount);
}
// Indirect dispatch can cross DX12's per-dimension group limit at high density.
// Keep the full 1D group count separately; flatten the 2D dispatch in consumers.
[numthreads(1,1,1)]
void ForestDispatchShape(){
    uint total=dispatchArgs[0];
    const uint width=65528u; // multiple of two groups per partition block
    dispatchArgs[3]=total;
    dispatchArgs[0]=min(total,width);
    dispatchArgs[1]=max(1u,(total+width-1u)/width);
    dispatchArgs[2]=1u;
}
groupshared uint localDemand[ModelSlots];
groupshared uint localRefs,localFlags,localMargin,localMergedModels;
groupshared float3 fogCenter;
groupshared float fogExtent;
// Distance to a sphere is 1-Lipschitz. Until either eye moves by this
// margin the stereo decision cannot change, even while approaching obliquely.
void TrackMargin(float error,float2 distances,float modelScale,float transmission){
    if(error>0.0){
        float2 slack=distances-(error*modelScale*transmission/params.x)*float2(eyes[0].w,eyes[1].w);
        float margin=abs(min(slack.x,slack.y));
        // The clamped distance is also 1-Lipschitz. Keep the existing
        // stereo threshold and conservative float tolerance.
        float tolerance=1.0e-6*max(1.0,max(distances.x,distances.y));
        InterlockedMin(localMargin,asuint(max(0.0,margin-tolerance)));
    }
}
bool CutFits(float error,float scale,float2 distances,float modelScale,float transmission){
    TrackMargin(error,distances,modelScale,transmission);
    return error*scale*transmission<=params.x;
}
// The two representative levels split the optical load of the grass,
// trunks and crowns. Round toward greater visibility for each sphere.
// Edited grass stays on the native geometric demand path.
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
    // Every tested DAG branch contributes a validity margin, including
    // a rejected branch. Until this margin expires its traversal is identical.
    const float transmission=FogWeight(i,w,bands);
    TrackMargin(error,distances,modelScale,transmission);
    float a=e*eyes[0].w*transmission/distances.x;
    float b=e*eyes[1].w*transmission/distances.y;
    return max(a,b)>params.x;
}
bool GrassGroupAffected(uint g,uint affectedBase){
    if(affectedBase==Invalid||g<ptlas.y)return false;
    uint k=g-ptlas.y;
    if(k>=asuint(flora.y))return false;
    return (grassAffected[affectedBase+1u+k/32u]&(1u<<(k%32u)))!=0u;
}
void RequestMerged(Instance i,uint model,float poseEnvelope,uint affectedBase,uint bands){
    const uint part=ForestPartitionId(i);
    uint base=0;
    if(affectedBase!=Invalid)base=GrassBase(partitions[part].hi.w);
    // Catalogue geometry is grouped by model. A new species must not
    // increase the traversal cost of every unrelated plant.
    const uint first=blasCache[model*2u+1u].w;
    const uint endGeometry=model+1u<counts.w?blasCache[(model+1u)*2u+1u].w:counts.y;
    for(uint g=first;g<endGeometry;++g){
        Geometry geo=geos[g];
        uint node=geo.b.x,end=node+geo.b.z;
        while(node<end){
            Node n=nodes[node];
            // Triangle inequality: if each original/deformed surface point
            // moves at most D, the source approximation error increases by
            // no more than 2D. Only affected DAG branches need this bound.
            bool affected=n.group==Invalid?affectedBase!=Invalid:GrassGroupAffected(n.group,affectedBase);
            float extra=affected?2.0*poseEnvelope:0.0;
            if(affected)n.sphere.w+=poseEnvelope;
            if(!Refine(i,n.sphere,n.error+extra,bands)){node=n.escape;continue;}
            if(n.group==Invalid){node=n.firstChild;continue;}
            // Positive float bit patterns are ordered. Low bit remains the
            // normal demand flag consumed by the existing feedback path.
            if(!affected){
                InterlockedOr(mergedDemand[DemandIndex(part,n.group/32u)],1u<<(n.group%32u));
            }else{
                const uint k=n.group-ptlas.y;
                InterlockedOr(grassMerged[base+k/32u],1u<<(k%32u));
                InterlockedMax(grassMerged[base+GrassWords()+k],asuint(extra)|1u);
            }
            node=n.escape;
        }
    }
}
void ClassifyBlas(uint id,Instance i,uint bands){
    uint model=i.data.x;
    float4 sphere=asfloat(blasCache[model*2]);
    uint4 range=blasCache[model*2+1];
    if(i.data.y==0u){instanceBlas[id]=range.x|0x80000000u;return;}
    // All botanical instances are independent of viewer distance.
    // Fern/fruit density remains an explicit population control; projected
    // error alone determines the CLOD cut of the admitted vegetation.
    if(model>=TreeModels&&model<GrassModel){
        bool fern=model<TreeModels+3u;
        float density=fern?flora.z:flora.w;
        float random=float(i.data.w&0x00ffffffu)/16777215.0;
        if(density<=0||(density<1&&random>=density)){
            // Persistent coarse BLAS; zero instance mask, not a fake empty cut.
            instanceBlas[id]=range.x|0x80000000u;return;
        }
    }
    uint4 state=0;if(model==GrassModel)state=grassOverrides[id];
    const bool edited=state.z!=0u;
    uint affectedBase=Invalid;float poseEnvelope=0.0;
    if(edited){affectedBase=(state.z-1u)*asuint(flora.x);poseEnvelope=asfloat(grassAffected[affectedBase]);sphere.w+=poseEnvelope;}
    float4 w=worldSphere(i,sphere);
    float2 distances=max(float2(length(w.xyz-eyes[0].xyz),length(w.xyz-eyes[1].xyz))-w.w,.04);
    float p0=eyes[0].w/distances.x;
    float p1=eyes[1].w/distances.y;
    float scale=max(p0,p1)*maxScale(i);
    const float transmission=edited?1.f:FogWeight(i,w,bands);
    uint chosen=range.x,desired=range.x+range.y-1,offset=counts.w*2;
    if(model==GrassModel){
        if(edited){
            // Conservative pose-aware error for the discrete cut; merged
            // refinement below localizes the correction to affected groups.
            for(uint v=range.x;v<range.x+range.y;++v){
                float e=asfloat(blasCache[offset+v].x);
                if(e>0.0)e+=2.0*poseEnvelope;
                if(CutFits(e,scale,distances,maxScale(i),1.f)){desired=v;break;}
            }
            if(desired==range.x+range.y-1&&range.z!=Invalid){
                desired=range.z;
                RequestMerged(i,model,poseEnvelope,affectedBase,16u|(16u<<5u));
                InterlockedOr(localFlags,PartitionMergedDemand|PartitionGrassDemand);
            }else InterlockedMax(localDemand[model],desired+1);
            if(params.z!=0||grassDemand[state.z]!=desired){
                grassDemand[state.z]=desired;
                InterlockedMax(grassDemand[0],ptlas.w);
            }
            instanceBlas[id]=range.x;
            InterlockedAdd(localRefs,state.w);
            return;
        }
    }
    for(uint v=range.x;v<range.x+range.y;++v){
        uint4 variant=blasCache[offset+v];
        if(variant.y!=0)chosen=v;
        if(CutFits(asfloat(variant.x),scale,distances,maxScale(i),transmission)){desired=v;break;}
    }
    bool merged=desired==range.x+range.y-1&&range.z!=Invalid;
    if(merged){
        if(blasCache[offset+range.z].y!=0)chosen=range.z;
        RequestMerged(i,model,0.0,Invalid,bands);
    }else{
        InterlockedMax(localDemand[model],desired+1);
        if(chosen!=desired&&range.z!=Invalid&&blasCache[offset+range.z].y!=0&&
           asfloat(blasCache[offset+range.z].x)<asfloat(blasCache[offset+chosen].x))chosen=range.z;
    }
    // A fallback is still a valid cached assignment until a cut becomes
    // available or the geometric threshold changes. Record its dependencies.
    if(merged||(chosen!=desired&&range.z!=Invalid))InterlockedOr(localMergedModels,1u<<model);
    if(merged)InterlockedOr(localFlags,PartitionMergedDemand);
    instanceBlas[id]=chosen;
    InterlockedAdd(localRefs,blasCache[offset+chosen].w);
}
[numthreads(128,1,1)]
void ForestSelect(uint3 group:SV_GroupID,uint lane:SV_GroupIndex){
    const uint flatGroup=group.x+65528u*group.y;
    if(flatGroup>=dispatchShape[3])return;
    uint4 b=activeBlocks[flatGroup/2u];
    if(b.w==Invalid)return; // transform-only block, uniform across this group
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
void ForestPartitionAggregate(uint3 tid:SV_DispatchThreadID){
    uint id=tid.x;if(id>=ptlas.z)return;
    Partition p=partitions[id];
    for(uint i=0;i<counts.w;++i)if(p.demand[i]!=0)InterlockedMax(speciesDemand[i],p.demand[i]);
    if((p.state.x&PartitionMergedDemand)!=0){
        // Reduce 32 groups per atomic operation; no instance traversal.
        for(uint word=0;word<DemandWords();++word){
            uint bits=mergedDemand[DemandIndex(id,word)];
            if(bits!=0)InterlockedOr(groupDemand[counts.z+word],bits);
        }
    }
    if((p.state.x&PartitionGrassDemand)!=0){
        const uint base=GrassBase(p.hi.w);
        for(uint word=0;word<GrassWords();++word){
            uint bits=grassMerged[base+word];
            while(bits!=0){
                const uint k=word*32u+firstbitlow(bits);
                InterlockedMax(groupDemand[ptlas.y+k],grassMerged[base+GrassWords()+k]);
                bits&=bits-1u;
            }
        }
    }
    uint previous;InterlockedAdd(status[0],p.state.y,previous);
    if(previous>0xffffffffu-p.state.y||p.state.z!=0)InterlockedOr(status[1],1);
}
[numthreads(128,1,1)]
void ForestResolveMergedDemand(uint3 tid:SV_DispatchThreadID){
    uint g=tid.x;if(g>=changedMergedModels.y)return;
    if((groupDemand[counts.z+g/32u]&(1u<<(g%32u)))!=0)
        InterlockedMax(groupDemand[g],1u);
}
