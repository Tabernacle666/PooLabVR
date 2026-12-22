#include "common.hlsli"
#define OASIS_SOLAR_COMPUTE 1
#include "solar_visibility.hlsli"

// The depth pass publishes the actual interpolated raster normal and owner.
// Reconstruct position from the matching depth, never normals from neighbours.
float4 SolarReceiverHomogeneous(uint2 pixel,float depth,uint view){
    const float2 uv=(float2(pixel)+.5f)/float2(Width,Height);
    return mul(float4(uv*float2(2,-2)+float2(-1,1),depth,1),eyeInverse[view]);
}
// Evaluate the same adjacent-pixel footprint using homogeneous differences.
// Avoid two complete unprojections and subtraction of large world positions.
float SolarReceiverFootprint(uint2 pixel,uint view,float4 h,float3 p){
    const float sx=pixel.x+1u<Width?1.f:(pixel.x>0u?-1.f:0.f);
    const float sy=pixel.y+1u<Height?1.f:(pixel.y>0u?-1.f:0.f);
    const float4 dx=eyeInverse[view][0]*(2.f*sx/float(Width));
    const float4 dy=eyeInverse[view][1]*(-2.f*sy/float(Height));
    const float3 xDelta=(dx.xyz-p*dx.w)/(h.w+dx.w);
    const float3 yDelta=(dy.xyz-p*dy.w)/(h.w+dy.w);
    if(!all(isfinite(xDelta))||!all(isfinite(yDelta)))return -1.f;
    return max(0.00291262136f,sqrt(max(dot(xDelta,xDelta),dot(yDelta,yDelta))));
}
struct SolarReceiver {float3 p,n,tracePoint;float depth,footprint;float value,hit;uint receiver;bool valid;};

// H3: one compact tile list per eye. The first four words per eye are
// count, indirect dispatch X, Y, Z. Entries after the fixed header are
// screen tile ordinals, partitioned by eye and current render extent.
static const uint SolarTileHeaderWords=MaxViews*4u;
uint2 SolarTileGrid(){return (uint2(Width,Height)+7u)/8u;}
#ifndef OASIS_SOLAR_RAYGEN
[numthreads(4,1,1)]
void SolarTileResetMain(uint3 id:SV_DispatchThreadID){
    RWStructuredBuffer<uint> work=ResourceDescriptorHeap[solarCacheInfo.x];
    if(id.x<MaxViews){
        const uint base=id.x*4u;
        work[base]=0u;work[base+1u]=0u;work[base+2u]=1u;work[base+3u]=1u;
    }
}
groupshared uint solarTileAdmitted;
[numthreads(8,8,1)]
void SolarTileCompactMain(uint3 id:SV_DispatchThreadID,uint3 group:SV_GroupID,uint lane:SV_GroupIndex){
    if(lane==0u)solarTileAdmitted=0u;
    GroupMemoryBarrierWithGroupSync();
    const bool inside=all(id.xy<uint2(Width,Height))&&id.z<ViewCount;
    Texture2DArray<uint2> receivers=ResourceDescriptorHeap[DomainResource(ResourceDomainLighting,LightingSolarReceivers)];
    uint packed=0u;
    if(inside)packed=receivers.Load(int4(id.xy,id.z,0)).x;
    const bool anyReceiver=WaveActiveAnyTrue((packed&0x80000000u)!=0u);
    if(WaveIsFirstLane()&&anyReceiver)InterlockedOr(solarTileAdmitted,1u);
    GroupMemoryBarrierWithGroupSync();
    if(solarTileAdmitted!=0u){
        if(lane==0u){
            const uint2 grid=SolarTileGrid();
            const uint capacity=grid.x*grid.y;
            RWStructuredBuffer<uint> work=ResourceDescriptorHeap[solarCacheInfo.x];
            uint slot;InterlockedAdd(work[group.z*4u],1u,slot);
            if(slot<capacity)
                work[SolarTileHeaderWords+group.z*capacity+slot]=group.y*grid.x+group.x;
        }
    }else if(inside){
        // Inactive tiles still invalidate their previous history.
        RWTexture2DArray<float4> output=ResourceDescriptorHeap[DomainResource(ResourceDomainLighting,LightingSolarVisibilityUAV)];
        output[id]=0.f;
        if(packed==1u)OpticalCount(OpticalSampleIndex(float2(id.xy)+.5f,id.z),36u);
    }
}
[numthreads(4,1,1)]
void SolarTileFinalizeMain(uint3 id:SV_DispatchThreadID){
    if(id.x>=ViewCount)return;
    RWStructuredBuffer<uint> work=ResourceDescriptorHeap[solarCacheInfo.x];
    const uint base=id.x*4u;
    const uint2 grid=SolarTileGrid();
    const uint count=min(work[base],grid.x*grid.y);
    const uint rows=max(1u,(count+65534u)/65535u);
    work[base]=count;
    work[base+1u]=(count+rows-1u)/rows;
    work[base+2u]=rows;
    work[base+3u]=1u;
}
#endif
bool SolarActiveTile(uint3 group,uint view,out uint2 tile){
    tile=0u;
    StructuredBuffer<uint> work=ResourceDescriptorHeap[solarCacheInfo.y];
    const uint base=view*4u;
    const uint index=group.x+group.y*work[base+1u];
    if(index>=work[base])return false;
    const uint2 grid=SolarTileGrid();
    const uint ordinal=work[SolarTileHeaderWords+view*grid.x*grid.y+index];
    tile=uint2(ordinal%grid.x,ordinal/grid.x);
    return true;
}
bool SolarLightAdmits(float3 p,float3 n){
    if(globalSun.colorPower.w<=0.f||all(globalSun.colorPower.rgb==0.f)||
       (uint(globalSun.parameters.z)&1u)==0u)return false;
    const bool directional=(uint(globalSun.parameters.z)&2u)!=0u;
    const float3 delta=directional?-globalSun.directionOuter.xyz:globalSun.positionRadius.xyz-p;
    if(dot(n,delta)<=0.f)return false;
    if(!directional){
        const float distance2=dot(delta,delta);
        if(distance2>=globalSun.positionRadius.w*globalSun.positionRadius.w)return false;
        if(globalSun.directionOuter.w>-1.f&&
           dot(-delta/max(sqrt(distance2),0.0291262136f),globalSun.directionOuter.xyz)<=globalSun.directionOuter.w)
            return false;
    }
    return true;
}
SolarReceiver SolarReadReceiver(Texture2DArray<float> depth,uint2 pixel,uint view,uint sample){
    SolarReceiver r=(SolarReceiver)0;r.value=-1.f;
    Texture2DArray<uint2> receivers=ResourceDescriptorHeap[DomainResource(ResourceDomainLighting,LightingSolarReceivers)];
    const uint2 packed=receivers.Load(int4(pixel,view,0));
    if((packed.x&0x80000000u)==0u){
        if(packed.x==1u)OpticalCount(sample,36u);
        return r;
    }
    r.depth=depth.Load(int4(pixel,view,0));
    if(r.depth<=0.f||!isfinite(r.depth))return r;
    const float4 h=SolarReceiverHomogeneous(pixel,r.depth,view);
    const float3 localEye=h.xyz/h.w;
    const float3 fromEye=eyeLow[view].w!=0.f?localEye:localEye-eye[view].xyz;
    r.tracePoint=TracePoint(fromEye,view);
    r.p=eyeLow[view].w!=0.f?eye[view].xyz+(eyeLow[view].xyz+fromEye):localEye;
    r.n=SolarUnpackReceiverNormal(packed.x);
    if((packed.x&0x40000000u)!=0u&&dot(r.n,SolarDirection(r.p))<0.f)r.n=-r.n;
    r.receiver=packed.y;
    if(!all(isfinite(r.p))||!SolarLightAdmits(r.p,r.n)){
        OpticalCount(sample,37u);return r;
    }
    r.footprint=SolarReceiverFootprint(pixel,view,h,localEye);
    r.valid=r.footprint>0.f&&isfinite(r.footprint);
    if(r.valid)OpticalCount(sample,35u);
    return r;
}
bool SolarCompatible(SolarReceiver a,SolarReceiver b){
    if(!a.valid||!b.valid||a.receiver!=b.receiver||dot(a.n,b.n)<.999f)return false;
    const float footprint=max(a.footprint,b.footprint);
    // A single rig material can span several different panels. Compare
    // precise ray-space positions before sharing a visibility witness.
    const float3 delta=SolarRig(a.receiver)?a.tracePoint-b.tracePoint:a.p-b.p;
    const float tolerance=SolarRig(a.receiver)?min(.002f,.37f*footprint):2.f*SolarBias(a.receiver,footprint);
    const float limit=3.f*footprint+tolerance;
    return dot(delta,delta)<=limit*limit&&
        abs(dot(delta,a.n))<=tolerance+.05f*footprint&&
        dot(SolarDirection(a.p),SolarDirection(b.p))>.99999f;
}
// A shared light-space table, independent of the projected screen coordinates.
// Quantized cells are candidate lookup only: both current-frame witnesses
// must pass world-position, depth-layer, normal and solar-direction checks.
static const uint SolarSpatialSlots=1u<<20;
uint SolarSpatialHash(float3 p,float footprint,uint receiver){
    const float3 light=SolarDirection(p);
    const float3 axis=abs(light.y)<.9f?float3(0,1,0):float3(1,0,0);
    const float3 x=normalize(cross(axis,light)),y=cross(light,x);
    const float baseCell=0.113774272f; // metres
    const float level=clamp(ceil(log2(max(footprint*4.f/baseCell,1.f))),0.f,12.f);
    const float cell=baseCell*exp2(level);
    const int3 coord=int3(floor(float3(dot(p,x),dot(p,y),dot(p,light))/cell));
    return (OpticalHash(asuint(coord))^OpticalHash(uint3(uint(level),receiver,0)))&(SolarSpatialSlots-1u);
}
SolarReceiver SolarStored(RWTexture2DArray<float4> output,uint2 pixel){
    SolarReceiver r=(SolarReceiver)0;
    const float4 value=output[uint3(pixel,0u)];
    if(value.x<=0.f)return r;
    Texture2DArray<uint2> receivers=ResourceDescriptorHeap[DomainResource(ResourceDomainLighting,LightingSolarReceivers)];
    const uint2 packed=receivers.Load(int4(pixel,0u,0));
    if((packed.x&0x80000000u)==0u)return r;
    r.receiver=packed.y;
    const float4 h=SolarReceiverHomogeneous(pixel,value.x,0u);
    const float3 localEye=h.xyz/h.w;
    const float3 fromEye=eyeLow[0u].w!=0.f?localEye:localEye-eye[0u].xyz;
    r.tracePoint=TracePoint(fromEye,0u);
    r.p=eyeLow[0u].w!=0.f?eye[0u].xyz+(eyeLow[0u].xyz+fromEye):localEye;
    r.n=SolarUnpackReceiverNormal(packed.x);
    if((packed.x&0x40000000u)!=0u&&dot(r.n,SolarDirection(r.p))<0.f)r.n=-r.n;
    r.footprint=SolarReceiverFootprint(pixel,0u,h,localEye);
    r.hit=max(0.f,-value.w);r.value=max(0.f,value.w);
    r.valid=all(isfinite(r.p))&&r.footprint>0.f&&isfinite(r.footprint);
    return r;
}
#ifndef OASIS_SOLAR_RAYGEN
[numthreads(256,1,1)]
void SolarSpatialClearMain(uint3 id:SV_DispatchThreadID){
    RWByteAddressBuffer table=ResourceDescriptorHeap[DomainResource(ResourceDomainLighting,LightingSolarSpatialUAV)];
    if(id.x<SolarSpatialSlots)table.Store(id.x*4u,0xffffffffu);
}
[numthreads(8,8,1)]
void SolarSpatialBuildMain(uint3 id:SV_DispatchThreadID){
    const uint2 pixel=id.xy*2u;
    if(any(pixel+1u>=uint2(Width,Height)))return;
    RWTexture2DArray<float4> output=ResourceDescriptorHeap[DomainResource(ResourceDomainLighting,LightingSolarVisibilityUAV)];
    SolarReceiver a=SolarStored(output,pixel),b=SolarStored(output,pixel+1u);
    if(!SolarCompatible(a,b)||a.value!=b.value||(a.value!=0.f&&a.value!=1.f))return;
    const uint hash=SolarSpatialHash(a.p,a.footprint,a.receiver);
    RWByteAddressBuffer table=ResourceDescriptorHeap[DomainResource(ResourceDomainLighting,LightingSolarSpatialUAV)];
    uint old;table.InterlockedMin(hash*4u,pixel.y*Width+pixel.x,old);
}
#endif
bool SolarSpatialWitness(RWTexture2DArray<float4> output,SolarReceiver r,uint2 pixel,out float value){
    value=-1.f;
    if(any(pixel+1u>=uint2(Width,Height)))return false;
    SolarReceiver a=SolarStored(output,pixel),b=SolarStored(output,pixel+1u);
    if(a.value!=b.value||(a.value!=0.f&&a.value!=1.f)||
       !SolarCompatible(r,a)||!SolarCompatible(r,b))return false;
    value=a.value;return true;
}
bool SolarSpatialLookup(RWTexture2DArray<float4> output,SolarReceiver r,out float value){
    value=-1.f;
    RWByteAddressBuffer table=ResourceDescriptorHeap[DomainResource(ResourceDomainLighting,LightingSolarSpatialUAV)];
    const uint index=table.Load(SolarSpatialHash(r.p,r.footprint,r.receiver)*4u);
    if(index!=0xffffffffu&&index<Width*Height&&
       SolarSpatialWitness(output,r,uint2(index%Width,index/Width),value))return true;
    // Hash collisions or a footprint-bin transition must not prevent a
    // geometrically matching pair from being found in the reference eye.
    const float4 projected=mul(float4(r.p,1.f),vp[0]);
    if(projected.w<=0.f||!all(isfinite(projected)))return false;
    const float2 screen=(projected.xy/projected.w*float2(.5f,-.5f)+.5f)*float2(Width,Height);
    if(any(screen<0.f)||any(screen>=float2(Width,Height)))return false;
    return SolarSpatialWitness(output,r,(uint2(screen)>>1u)*2u,value);
}
float3 SolarPreviousWorld(uint2 pixel,float depth,uint view){
    const float2 uv=(float2(pixel)+.5f)/float2(solarHistoryInfo.xy);
    const float4 p=mul(float4(uv*float2(2,-2)+float2(-1,1),depth,1),solarPreviousInverseVP[view]);
    return p.xyz/p.w;
}
// A prior blocked ray is only a search hint. Confirm a present-frame
// opaque hit in a short interval around the old blocker. No stale occluder
// can darken the scene after motion, destruction or an LOD transition.
// Clear rays still traverse the entire interval; no stale light leaks.
bool SolarTemporalHint(SolarReceiver r,uint view,out float3 delta,out float previousT){
    delta=0.f;previousT=0.f;
    // The history only stores absolute world positions. Moving vehicle
    // panels have no valid previous transform here. Skip the speculative
    // short-interval query and its second traversal on a miss.
    if(solarHistoryInfo.z==0u||SolarRig(r.receiver))return false;
    const uint phase=OpticalHash(asuint(int3(floor(r.p/max(r.footprint,0.116504854f)))))&3u;
    if(phase==(solarHistoryInfo.w&3u))return false; // periodic independent refresh
    const float4 projected=mul(float4(r.p,1),solarPreviousVP[view]);
    if(projected.w<=0.f||!all(isfinite(projected)))return false;
    const float2 screen=(projected.xy/projected.w*float2(.5f,-.5f)+.5f)*float2(solarHistoryInfo.xy);
    if(any(screen<0.f)||any(screen>=float2(solarHistoryInfo.xy)))return false;
    const uint2 pixel=uint2(screen);
    Texture2DArray<float4> previous=ResourceDescriptorHeap[DomainResource(ResourceDomainLighting,LightingSolarPrevious)];
    const float4 old=previous.Load(int4(pixel,view,0));
    if(old.x<=0.f||old.w>=0.f)return false;
    const float3 p=SolarPreviousWorld(pixel,old.x,view),n=SolarDecodeNormal(old.yz);
    delta=p-r.p;
    if(!all(isfinite(p))||dot(n,r.n)<.98f||length(delta)>2.f*r.footprint+0.116504854f)return false;
    previousT=-old.w;return true;
}
float SolarTraceReceiver(inout SolarReceiver r,uint view,uint sample){
    // Validate the history before building the shared ray. Both the short
    // interval and its full fallback use exactly the same origin/direction/limit.
    float3 delta;float previousT;
    const bool hasHint=SolarTemporalHint(r,view,delta,previousT);
#ifdef OASIS_SOLAR_RAYGEN
    // Reorder only the independent residual RayGen lanes, before traversal.
    // Hint separates the short-history search from full-interval searches.
    // The hint never changes ray limits or visibility. No live RayQuery
    // object crosses the reorder point, and compute shaders see no intrinsic.
    if(param2==2u)dx::MaybeReorderThread(hasHint?1u:0u,1u);
#endif
    const float bias=SolarBias(r.receiver,r.footprint);
    RayDesc ray;ray.Origin=r.p+r.n*bias;ray.Direction=SolarDirection(r.p);
    ray.TMin=bias;ray.TMax=SolarTraceLimit(ray.Origin,ray.Direction);
    ray.Origin=r.tracePoint+r.n*bias;
    if(hasHint){
        const float oldT=previousT+dot(delta,ray.Direction);
        const float margin=max(0.349514563f,4.f*r.footprint);
        RayDesc local=ray;
        local.TMin=max(ray.TMin,oldT-margin);
        local.TMax=min(ray.TMax,oldT+margin);
        if(!(local.TMax<=local.TMin)){
            float hit;
            OpticalCount(sample,32u);
            const float value=TraceSolarHit(local,sample,hit);
            if(value==0.f&&hit>0.f){OpticalCount(sample,33u);r.hit=hit;return 0.f;}
            OpticalCount(sample,34u);
        }
    }
    OpticalCount(sample,30u);return TraceSolarHit(ray,sample,r.hit);
}
// One pixel per lane. Two diagonal witnesses per 2x2 tile are evaluated
// first, then shared across the group. Keep the wave's ray state small and
// avoid serializing four independent ray queries inside each thread.
#ifndef OASIS_SOLAR_RAYGEN
groupshared float4 solarGroupPosition[64];
groupshared float4 solarGroupNormal[64];
groupshared uint solarGroupOwner[64];
SolarReceiver SolarGroupReceiver(uint lane){
    SolarReceiver r=(SolarReceiver)0;
    const float4 p=solarGroupPosition[lane],n=solarGroupNormal[lane];
    r.receiver=solarGroupOwner[lane];
    r.tracePoint=p.xyz;
    r.p=SolarRig(r.receiver)?p.xyz+traceBase.xyz:p.xyz;
    r.footprint=p.w;r.n=n.xyz;r.value=n.w;
    r.valid=r.value>=0.f;return r;
}
[numthreads(8,8,1)]
void SolarSamplesMain(uint3 group:SV_GroupID,uint3 thread:SV_GroupThreadID,uint lane:SV_GroupIndex){
    const uint view=passIndex;
    uint2 tile;
    if(view>=ViewCount||!SolarActiveTile(group,view,tile))return;
    const uint3 id=uint3(tile*8u+thread.xy,view);
    const bool inside=all(id.xy<uint2(Width,Height))&&id.z<ViewCount;
    RWTexture2DArray<float4> output=ResourceDescriptorHeap[DomainResource(ResourceDomainLighting,LightingSolarVisibilityUAV)];
    Texture2DArray<float> depth=ResourceDescriptorHeap[DepthMS];
    SolarReceiver r=(SolarReceiver)0;r.value=-1.f;
    const uint sample=OpticalSampleIndex(float2(id.xy)+.5f,id.z);
    if(inside)r=SolarReadReceiver(depth,id.xy,id.z,sample);
    const bool low=reflectionSettings.w==3.f;
    const uint first4=(lane&~27u)+9u;
    const bool anchor=low?lane==first4:(id.x&1u)==(id.y&1u);
    // Left eye has completed, including any residual ray generation.
    // Reproject in metres relative to the eye, never via a rounded ECEF
    // point. Require two opaque, coplanar witnesses on this exact rig part.
    [branch]if(view==1u&&anchor&&r.valid&&SolarRig(r.receiver)&&eyeLow[0].w!=0.f){
        precise float3 left=(traceBase.xyz-eye[0].xyz)+(r.tracePoint-eyeLow[0].xyz);
        const float4 projected=mul(float4(left,0.f),vp[0]);
        if(projected.w>0.f){
            const float2 xy=(projected.xy/projected.w*float2(.5f,-.5f)+.5f)*float2(Width,Height);
            if(all(xy>=0.f)&&all(xy<float2(Width,Height))){
                float sampleValue;
                if(SolarSpatialWitness(output,r,(uint2(xy)>>1u)*2u,sampleValue))r.value=sampleValue;
            }
        }
    }
    // Non-anchors share only after the ordinary in-eye surface checks.
    if(r.valid&&anchor&&r.value<0.f){
        OpticalCount(sample,25u);r.value=SolarTraceReceiver(r,id.z,sample);
    }
    solarGroupPosition[lane]=float4(SolarRig(r.receiver)?r.tracePoint:r.p,r.footprint);
    solarGroupNormal[lane]=float4(r.n,r.valid?r.value:-1.f);
    solarGroupOwner[lane]=r.receiver;
    GroupMemoryBarrierWithGroupSync();
    if(r.valid&&r.value<0.f){
        const uint first=lane&~9u;
        SolarReceiver a=SolarGroupReceiver(low?first4:first);
        SolarReceiver b=SolarGroupReceiver(first+9u);
        bool canReuseShadow=false;
        if(low){
            const float width=max(r.footprint,a.footprint);
            const float3 delta=SolarRig(r.receiver)?r.tracePoint-a.tracePoint:r.p-a.p;
            canReuseShadow=a.valid&&a.receiver==r.receiver&&(a.value==0.f||a.value==1.f)&&
                dot(r.n,a.n)>.999f&&length(delta)<=4.f*width&&
                abs(dot(delta,r.n))<=(SolarRig(r.receiver)?min(.002f,.42f*width):2.f*SolarBias(r.receiver,width)+.05f*width)&&
                max(r.footprint,a.footprint)<=2.f*min(r.footprint,a.footprint)&&
                dot(SolarDirection(r.p),SolarDirection(a.p))>.99999f;
        }else canReuseShadow=a.value==b.value&&(a.value==0.f||a.value==1.f)&&
            SolarCompatible(r,a)&&SolarCompatible(r,b);
        if(canReuseShadow){r.value=a.value;OpticalCount(sample,26u);}
        else if(param2==0u)r.value=SolarTraceReceiver(r,id.z,sample);
        // Defer only the unresolved non-anchor ray after existing witnesses.
    }
    if(inside)output[uint3(id.xy,id.z)]=r.valid?
        (r.value<0.f?float4(-r.depth,0.f,0.f,0.f):
         float4(r.depth,SolarEncodeNormal(r.n),r.value==0.f&&r.hit>0.f?-r.hit:r.value)):0.f;
}
#endif
