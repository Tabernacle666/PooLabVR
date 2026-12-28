// Vulkan forest_ray.frag, pinned donor 7e27b9e3.
// Share the primary hit between HDR colour and reverse-Z depth.
// The solar receiver variant adds the existing exclusion marker.
#define NV_SHADER_EXTN_SLOT u7
#define NV_SHADER_EXTN_REGISTER_SPACE space15
#include "nvHLSLExtns.h"
static const uint Invalid=0xffffffffu;
struct Geometry {uint4 a,b;float4 sphere,color;float alphaCutoff;uint alphaMask;uint2 pad;};
struct Group {float4 sphere;float error;uint firstCluster,clusterCount,depth;};
struct Cluster {float4 sphere;uint refinedGroup,firstVertex,vertexCount,firstIndex;uint indexCount,group;uint2 pad;};
struct Vertex {float3 position,normal;float2 uv;};
#include "forest_pose.hlsli"
#include "forest_fog.hlsli"
#include "../src/core/MeadowWind.h"
// Legacy Surface ABI, 336 bytes (GraphicsInternal.h).
struct TextureMapping {float4 offsetScale,rotationSet;};
struct Surface {
    float4 colorRoughness,emissionMetallic;uint albedo,normal,metalRough,emissive;
    float4 parameters;uint4 extra;float4 opacity;TextureMapping mapping[5];
    float4 procedural,tintGamma;uint roughnessOverride;float roughnessBias,metallicBias,overrideUv;
    float4 opticalPolicy,opticalLayers;
};
cbuffer ForestRayFrame:register(b0){
    row_major float4x4 vp[2],inverseVP[2];
    float4 eyes[2]; // xyz world position, w projection scale (pixels)
    uint4 dimensions; // width,height,views,serial
    float4 params; // error px, light path through vegetation, far Z, near Z (scene units)
    float4 sunPosition; // xyz world position, w light enabled
    float4 illumination; // x lunar visibility, w ambient
    float4 flora,traceOrigin;
    float4 fogAir,fogOptics; // radial up/height; strength, altitude
    // The five SPOM slots are present in ForestRayFrame on both paths.
    uint4 spomNormal,spomHeight,spomHero;
    float4 spomBlend;
    float4 spomMaterial;
    float4 herdX,herdZ,herdClock;
};
RaytracingAccelerationStructure forest:register(t0);
StructuredBuffer<Geometry> geos:register(t1);
StructuredBuffer<Group> groups:register(t2);
StructuredBuffer<Cluster> clusters:register(t3);
StructuredBuffer<uint4> resident:register(t4);
StructuredBuffer<Vertex> vertices:register(t5);
StructuredBuffer<uint> indices:register(t6);
StructuredBuffer<Instance> instances:register(t7);
StructuredBuffer<uint> groupGeometry:register(t8);
StructuredBuffer<Surface> materials:register(t9);
StructuredBuffer<float3> renderCenters:register(t10);
RWStructuredBuffer<uint> hitSamples:register(u0);
RaytracingAccelerationStructure mobileScene:register(t11);
StructuredBuffer<Geometry> mobileGeos:register(t12);
StructuredBuffer<Group> mobileGroups:register(t13);
StructuredBuffer<Cluster> mobileClusters:register(t14);
StructuredBuffer<uint4> mobileResident:register(t15);
StructuredBuffer<Vertex> mobileVertices:register(t16);
StructuredBuffer<uint> mobileIndices:register(t17);
StructuredBuffer<Instance> mobileInstances:register(t18);
StructuredBuffer<uint> mobileOwners:register(t19);
StructuredBuffer<float3> mobileCenters:register(t20);
RWStructuredBuffer<uint> mobileHits:register(u1);
cbuffer SecondaryFrame:register(b1){float4 mobileOrigin;};
struct VOut {
    float4 position:SV_Position;
    noperspective float3 ray:TEXCOORD0;
    nointerpolation uint eye:TEXCOORD1;
};
VOut ForestRayVS(uint id:SV_VertexID,uint eye:SV_ViewID){
    VOut o;float2 uv=float2((id<<1)&2,id&2);
    float2 ndc=uv*float2(2,-2)+float2(-1,1);
    o.position=float4(ndc,0,1);o.eye=eye;
    // Solve clip X=ndc.x, clip Y=ndc.y, clip W=1 for a world direction.
    // The translation-free VP columns preserve off-axis stereo and jitter.
    // Never subtract a near-plane world point from an eye thousands of metres away.
    float3 x=float3(vp[eye][0][0],vp[eye][1][0],vp[eye][2][0]);
    float3 y=float3(vp[eye][0][1],vp[eye][1][1],vp[eye][2][1]);
    float3 w=float3(vp[eye][0][3],vp[eye][1][3],vp[eye][2][3]);
    float3 a=cross(y,w),b=cross(w,x),c=cross(x,y);
    o.ray=(ndc.x*a+ndc.y*b+c)/dot(x,a);
    return o;
}
float MaxInstanceScale(Instance i){float3 s=ForestScale(i);return max(s.x,s.y);}
float2 MappedUV(TextureMapping m,float2 uv){
    uv*=m.offsetScale.zw;
    return float2(m.rotationSet.x*uv.x-m.rotationSet.y*uv.y,m.rotationSet.y*uv.x+m.rotationSet.x*uv.y)+m.offsetScale.xy;
}
#ifdef OASIS_FOREST_SPOM
// A height field is traversed only on the committed opaque bark hit.
// Preserve the metric UV differential, including the mirrored bark charts
// and axial shear, but transport it from the facet to the interpolated
// wood normal. On a cylindrical ring this removes the facet-wise rotation
// of the parallax frame without changing the actual intersection geometry.
float3 BarkTransport(float3 v,float3 k,float inverseOnePlusCos){
    const float3 first=cross(k,v);
    return v+first+cross(k,first)*inverseOnePlusCos;
}
// No dedicated moss mask exists in the scan. A conservative, continuous
// classifier uses its original linear RGB: green/yellow-green chroma and
// low blue, excluding neutral lichen and most reddish/brown wood.
// This is a derived coverage estimate, not a measured moss segmentation.
float BarkMossCoverage(float3 rgb){
    const float scale=max(max(rgb.r,rgb.g),max(rgb.b,.015));
    const float green=(rgb.g-.78*rgb.r)/scale;
    const float yellowGreen=(rgb.g-rgb.b)/scale;
    return smoothstep(.015,.22,green)*smoothstep(.24,.60,yellowGreen);
}
float BarkMossDepthValue(Texture2D<float> height,Texture2D<float4> pigment,SamplerState sampler,
    TextureMapping mapping,float2 uv,float heightLod,float colorLod,float depth,float extra){
    const float2 mapped=MappedUV(mapping,uv);
    const float cover=BarkMossCoverage(pigment.SampleLevel(sampler,mapped,colorLod).rgb);
    return depth+height.SampleLevel(sampler,mapped,heightLod)-1.0+extra*cover;
}
float2 BarkSpomUV(Surface m,Instance inst,float2 uv,float3 e1,float3 e2,
    float2 u1,float2 u2,float3 crossN,float area2,float uvScale,
    float3 localSmoothNormal,float3 direction,float t,uint eye,float footprint,float gradient,out float mossOptical){
    mossOptical=0.0;
    if(area2<=1e-18||inst.transform.z<=1e-6)return uv;
    uint map=Invalid;float amplitude=0;bool mature=false;
    [unroll]for(uint j=0;j<3u;++j){
        if(m.normal==spomNormal[j]&&spomNormal[j]!=Invalid&&spomHeight[j]!=Invalid){
            map=spomHeight[j];amplitude=j==0u?.045:j==1u?.035:.022;mature=j==0u;
        }
    }
    if(map==Invalid)return uv;
    const float3 hit=eyes[eye].xyz+direction*t;
    const float3 stereoCenter=(eyes[0].xyz+eyes[1].xyz)*.5;
    float weight=1.0-smoothstep(2.0,6.0,length(hit-stereoCenter));
    [unroll]for(uint j=0;j<4u;++j)
        if(spomHero[j]!=0u&&spomHero[j]==inst.data.y)
            weight=max(weight,smoothstep(0.0,1.0,spomBlend[j]));
    const float3 localDir=ForestInverseRotate(inst,direction);
    // Both eyes reconstruct the same local surface frame from the same
    // vertex normals. Only their incident rays differ.
    float3 gn=crossN*rsqrt(area2);
    const float n2=dot(localSmoothNormal,localSmoothNormal);
    if(n2<=1e-12)return uv;
    const float3 sn=localSmoothNormal*rsqrt(n2);
    if(dot(gn,sn)<0.0)gn=-gn;
    const float3 k=cross(gn,sn);
    const float inv=rcp(1.0+saturate(dot(gn,sn)));
    const float facing=abs(dot(sn,localDir));
    // A height-field cannot change the silhouette. Fade its displacement
    // smoothly at grazing incidence instead of letting UVs explode.
    weight*=smoothstep(.06,.22,facing);
    if(weight<=0.0)return uv;
    const float3 gu=BarkTransport((cross(e2,crossN)*u1.x+cross(crossN,e1)*u2.x)/area2,k,inv);
    const float3 gv=BarkTransport((cross(e2,crossN)*u1.y+cross(crossN,e1)*u2.y)/area2,k,inv);
    const float2 shift=float2(dot(gu,localDir),dot(gv,localDir))*
        (uvScale/inst.transform.z)*(amplitude*weight/max(facing,.12));
    Texture2D<float> height=ResourceDescriptorHeap[NonUniformResourceIndex(map)];
    SamplerState sampler=SamplerDescriptorHeap[NonUniformResourceIndex(uint(m.mapping[0].rotationSet.w))];
    uint w,h,levels;height.GetDimensions(0,w,h,levels);
    // Undo the flat-facet incidence factor used by the ordinary path and
    // evaluate the height mip in the transported frame as well.
    const float smoothFootprint=footprint*max(abs(dot(gn,localDir)),.15)/max(facing,.15);
    const float lod=clamp(log2(max(smoothFootprint*gradient*uvScale*max(w,h)*
        max(abs(m.mapping[0].offsetScale.z),abs(m.mapping[0].offsetScale.w)),1.0)),0.0,float(levels-1));
    // White denotes high points. March from the reference surface inward;
    // interpolate the crossing instead of snapping to a discrete layer.
    const uint steps=32u;
    if(mature&&spomMaterial.x>0.0&&m.albedo!=Invalid){
        // Signed depth: start just outside the original reference plane.
        // Moss can rise by the requested millimetres; bare bark keeps its
        // original height field and the same 32 inward layer positions.
        // The extra height follows the existing proximity/angle fade.
        const float extra=spomMaterial.x/amplitude;
        Texture2D<float4> pigment=ResourceDescriptorHeap[NonUniformResourceIndex(m.albedo)];
        uint cw,ch,cl;pigment.GetDimensions(0,cw,ch,cl);
        const float colorLod=clamp(log2(max(smoothFootprint*gradient*uvScale*max(cw,ch)*
            max(abs(m.mapping[0].offsetScale.z),abs(m.mapping[0].offsetScale.w)),1.0)),0.0,float(cl-1));
        mossOptical=weight*saturate(spomMaterial.x/.0035);
        float previous=-extra;
        float previousF=BarkMossDepthValue(height,pigment,sampler,m.mapping[0],
            uv+shift*previous,lod,colorLod,previous,extra);
        if(previousF>=0.0)return uv+shift*previous;
        const uint outerSteps=max(1u,(uint)ceil(extra*float(steps)));
        [loop]for(uint j=1u;j<=outerSteps+steps;++j){
            const float depth=j<=outerSteps?lerp(-extra,0.0,float(j)/float(outerSteps)):
                float(j-outerSteps)/float(steps);
            const float value=BarkMossDepthValue(height,pigment,sampler,m.mapping[0],
                uv+shift*depth,lod,colorLod,depth,extra);
            if(value>=0.0){
                const float a=saturate(-previousF/max(value-previousF,1e-6));
                return uv+shift*lerp(previous,depth,a);
            }
            previous=depth;previousF=value;
        }
        return uv+shift;
    }
    float previous=0.0;
    float previousF=height.SampleLevel(sampler,MappedUV(m.mapping[0],uv),lod)-1.0;
    if(previousF>=0.0)return uv;
    [loop]for(uint j=1u;j<=steps;++j){
        const float depth=float(j)/float(steps);
        const float2 at=uv+shift*depth;
        const float value=depth+height.SampleLevel(sampler,MappedUV(m.mapping[0],at),lod)-1.0;
        if(value>=0.0){
            const float a=saturate(-previousF/max(value-previousF,1e-6));
            return uv+shift*lerp(previous,depth,a);
        }
        previous=depth;previousF=value;
    }
    return uv+shift;
}
#endif
struct HitSurface {float4 texel;float3 normal;uint geo;float roughness;float transmission;float f0;};
HitSurface SampleSurface(StructuredBuffer<Cluster> srcClusters,StructuredBuffer<uint4> srcResident,
    StructuredBuffer<uint> srcGroupGeometry,StructuredBuffer<Geometry> srcGeos,StructuredBuffer<Vertex> srcVertices,
    StructuredBuffer<uint> srcIndices,StructuredBuffer<Instance> srcInstances,
    uint clusterId,uint tri,uint instanceId,float2 bary,float t,float3 direction,uint eye,bool shade){
    Cluster cluster=srcClusters[clusterId];uint4 storage=srcResident[cluster.group];
    uint geoId=srcGroupGeometry[cluster.group];Geometry geo=srcGeos[geoId];Surface m=materials[geo.a.y];
    uint first=storage.y+cluster.firstIndex-storage.w+tri*3u;
    uint base=storage.x+cluster.firstVertex-storage.z;
    Vertex a=srcVertices[base+srcIndices[first]],b=srcVertices[base+srcIndices[first+1]],c=srcVertices[base+srcIndices[first+2]];
    float3 weights=float3(1-bary.x-bary.y,bary);
    float2 uv=a.uv*weights.x+b.uv*weights.y+c.uv*weights.z;
    Instance i=srcInstances[instanceId];
    float uvScale=geo.alphaMask==0&&geo.pad.x==0?i.transform.z:1;
    uv*=uvScale;
    float3 normal=ForestNormal(i,(a.normal*weights.x+b.normal*weights.y+c.normal*weights.z)/ForestScale(i));
    float3 e1=b.position-a.position,e2=c.position-a.position;
    float2 u1=b.uv-a.uv,u2=c.uv-a.uv;
    float3 crossN=cross(e1,e2);float area2=dot(crossN,crossN),gradient=0;
    if(area2>1e-18){
        float3 gu=(cross(e2,crossN)*u1.x+cross(crossN,e1)*u2.x)/area2;
        float3 gv=(cross(e2,crossN)*u1.y+cross(crossN,e1)*u2.y)/area2;
        gradient=max(length(gu),length(gv));
    }
    float footprint=t/max(eyes[eye].w*i.transform.z,1e-5);
    footprint/=max(abs(dot(ForestGrass(i)?ForestNormal(i,crossN/ForestScale(i)):ForestRotate(i,crossN*rsqrt(max(area2,1e-18))),direction)),.15);
    const bool foliage=geo.b.w!=0;
    const bool living=foliage||geo.pad.x!=0;
    if(living&&dot(normal,direction)>0)normal=-normal;
#ifdef OASIS_FOREST_SPOM
    float mossOptical=0.0;
    if(shade&&!living&&geo.alphaMask==0&&m.extra.w==15u)
        uv=BarkSpomUV(m,i,uv,e1,e2,u1,u2,crossN,area2,uvScale,
            a.normal*weights.x+b.normal*weights.y+c.normal*weights.z,
            direction,t,eye,footprint,gradient,mossOptical);
#endif
    float roughness=clamp(m.colorRoughness.w,.04,1);
    float4 texel=float4(m.colorRoughness.rgb,m.opacity.x);
    if(m.albedo!=Invalid){
        Texture2D<float4> image=ResourceDescriptorHeap[NonUniformResourceIndex(m.albedo)];
        SamplerState sampling=SamplerDescriptorHeap[NonUniformResourceIndex(uint(m.mapping[0].rotationSet.w))];
        uint w,h,levels;image.GetDimensions(0,w,h,levels);
        float2 mapped=MappedUV(m.mapping[0],uv);
        float lod=clamp(log2(max(footprint*gradient*uvScale*max(w,h)*max(abs(m.mapping[0].offsetScale.z),abs(m.mapping[0].offsetScale.w)),1.0)),0.0,float(levels-1));
        if(geo.alphaMask!=0){
            // Preserve the accepted cutout/visibility contract while filtering
            // photographic RGB independently at its actual pixel footprint.
            const float2 border=.5/float2(w,h);
            mapped=clamp(mapped,border,1-border);
            const float4 coverage=image.SampleLevel(sampling,mapped,0);
            if(shade){
                texel.rgb*=image.SampleLevel(sampling,mapped,lod).rgb;
                texel.a*=coverage.a;
            }else texel*=coverage;
        }else texel*=image.SampleLevel(sampling,mapped,lod);
    }
    if(shade&&m.normal!=Invalid){
        Texture2D<float4> image=ResourceDescriptorHeap[NonUniformResourceIndex(m.normal)];
        SamplerState sampling=SamplerDescriptorHeap[NonUniformResourceIndex(uint(m.mapping[1].rotationSet.w))];
        uint w,h,levels;image.GetDimensions(0,w,h,levels);
        const float2 p0=MappedUV(m.mapping[1],a.uv*uvScale);
        const float2 du=MappedUV(m.mapping[1],b.uv*uvScale)-p0;
        const float2 dv=MappedUV(m.mapping[1],c.uv*uvScale)-p0;
        const float det=du.x*dv.y-du.y*dv.x;
        const float lod=clamp(log2(max(footprint*gradient*uvScale*max(w,h)*
            max(abs(m.mapping[1].offsetScale.z),abs(m.mapping[1].offsetScale.w)),1.0)),0.0,float(levels-1));
        if(abs(det)>1e-10){
            const float signDet=det<0?-1:1;
            const float3 t=ForestRotate(i,(e1*dv.y-e2*du.y)*signDet);
            const float3 bdir=ForestRotate(i,(e2*du.x-e1*dv.x)*signDet);
            const float3 tangent=t-normal*dot(t,normal);
            if(dot(tangent,tangent)>1e-12&&dot(bdir,bdir)>1e-12){
                const float3 T=normalize(tangent);
                const float3 B=normalize(cross(normal,T))*((dot(cross(normal,T),bdir)<0)?-1:1);
                const float2 xy=(image.SampleLevel(sampling,MappedUV(m.mapping[1],uv),lod).xy*2-1)*m.parameters.x;
                normal=normalize(T*xy.x+B*xy.y+normal*sqrt(max(0.0,1-dot(xy,xy))));
            }
        }
    }
    if(shade&&m.roughnessOverride!=Invalid){
        Texture2D<float4> image=ResourceDescriptorHeap[NonUniformResourceIndex(m.roughnessOverride)];
        SamplerState sampling=SamplerDescriptorHeap[NonUniformResourceIndex(uint(m.mapping[0].rotationSet.w))];
        uint w,h,levels;image.GetDimensions(0,w,h,levels);
        const float lod=clamp(log2(max(footprint*gradient*uvScale*max(w,h)*max(abs(m.overrideUv),1e-4),1.0)),0.0,float(levels-1));
        roughness=clamp(image.SampleLevel(sampling,uv*m.overrideUv,lod).r+m.roughnessBias,.04,1);
    }else roughness=clamp(roughness+m.roughnessBias,.04,1);
    // Photographic bark: dark recessed grain retains moisture, exposed
    // bright ridges are drier. Keep the scanned roughness as the base.
    if(shade&&!living&&m.extra.w==15u){
        float luminance=dot(texel.rgb,float3(.2126,.7152,.0722));
        float valley=1.0-smoothstep(.045,.18,luminance);
#ifdef OASIS_FOREST_SPOM
        const float scannedRoughness=roughness;
        const float moss=mossOptical>0.0?mossOptical*BarkMossCoverage(texel.rgb):0.0;
#endif
        roughness=lerp(max(roughness,.82),min(roughness,.38),valley);
#ifdef OASIS_FOREST_SPOM
        // Preserve the scan's own optical response on the classified moss,
        // rather than applying the generic wet wood luminance heuristic.
        roughness=lerp(roughness,scannedRoughness,moss);
        texel.rgb*=lerp(lerp(1.06,.78,valley),1.0,moss);
#else
        texel.rgb*=lerp(1.06,.78,valley);
#endif
    }
    texel.rgb*=m.tintGamma.rgb;
    if(m.tintGamma.w!=1)texel.rgb=pow(max(texel.rgb,0),rcp(m.tintGamma.w));
    // The formerly empty cells carry a separate stable botanical ID range.
    // Darker, waxy short grass: appearance only, no additional ray or terrain pass.
    const bool lowGrass=ForestGrass(i)&&(i.data.w&0x80000000u)!=0u;
    if(shade&&ForestGrass(i)&&fogOptics.w< -1.5f&&(i.data.w&31u)==21u){
        const float luma=dot(texel.rgb,float3(.23,.66,.11));
        const float dry=float((i.data.w>>5u)&255u)/255.f;
        const float h=dot(weights,float3(a.position.y,b.position.y,c.position.y));
        const float ripe=saturate(.83f*h+.22f);
        const float3 straw=lerp(float3(.24,.15,.047),float3(.78,.54,.19),ripe)*clamp(luma*3.1f,.31,1.36);
        texel.rgb=lerp(texel.rgb,straw,dry);
        roughness=lerp(roughness,.78f,dry);
    }else if(shade&&ForestGrass(i)&&fogOptics.w>=0.f){
        uint rgb=0;
        switch(i.data.w&31u){
#define COVER(id,name,color,bed) case id: rgb=color; break;
#include "../src/core/EarthCover.inc"
#undef COVER
        }
        const float3 tint=float3(rgb>>16,(rgb>>8)&255u,rgb&255u)/255.f;
        const float3 local=a.position*weights.x+b.position*weights.y+c.position*weights.z;
        const float3 stem=ForestAnchor(i)+ForestRotate(i,local*ForestScale(i));
        const float gust=sin(dot(stem,float3(.57f,.21f,.31f))-2.f*fogOptics.z);
        const float grain=clamp(3.f*dot(texel.rgb,float3(.25,.65,.10)),.42,1.34);
        texel.rgb=lerp(tint*tint,float3(.41,.29,.14),fogOptics.w)*grain*(1.f+.085f*gust);
    }else if(lowGrass&&shade){texel.rgb*=float3(.64,.78,.59);roughness=min(roughness,.34);}
    HitSurface result;result.texel=texel;result.normal=normal;result.geo=geoId;
    result.roughness=roughness;result.transmission=living&&i.data.y!=ForestMobileId?clamp(max(m.opticalLayers.w,foliage?.15:.09),0,.35):0;
    result.f0=lowGrass?.065:clamp(m.opticalPolicy.y,.02,.08);return result;
}
HitSurface ReadSurface(uint clusterId,uint tri,uint instanceId,float2 bary,float t,float3 direction,uint eye,bool shade){
    return SampleSurface(clusters,resident,groupGeometry,geos,vertices,indices,instances,
        clusterId,tri,instanceId,bary,t,direction,eye,shade);
}
// Trace only the direct term. Use the same resident cluster geometry and
// opacity test as the primary hit, including the backs of thin leaves.
float BotanicalVisibility(float3 pointA,float3 L,float distance,float footprintT,uint eye){
    RayDesc shadow;
    shadow.Origin=traceOrigin.xyz+pointA;shadow.Direction=L;
    const float3 extent=abs(shadow.Origin);
    const float magnitude=max(extent.x,max(extent.y,extent.z));
    shadow.TMin=max(.0005f,magnitude*2.3841858e-7f);
    shadow.TMax=min(distance,params.y);
    // Mobile donors are opaque. Keep the botanical alpha test in its own query.
    if(mobileOrigin.w!=0.f){
        RayDesc other=shadow;
        other.Origin=mobileOrigin.xyz+pointA;
        other.TMax=distance;
        const float3 e=abs(other.Origin);
        other.TMin=max(.0005f,max(e.x,max(e.y,e.z))*2.3841858e-7f);
        if(other.TMax>other.TMin){
            RayQuery<RAY_FLAG_ACCEPT_FIRST_HIT_AND_END_SEARCH> occluder;
            occluder.TraceRayInline(mobileScene,RAY_FLAG_NONE,0xff,other);
            while(occluder.Proceed()){}
            if(occluder.CommittedStatus()==COMMITTED_TRIANGLE_HIT)return 0.f;
        }
    }
    if(shadow.TMax<=shadow.TMin)return 1.f;
    RayQuery<RAY_FLAG_NONE> q;
    q.TraceRayInline(forest,RAY_FLAG_ACCEPT_FIRST_HIT_AND_END_SEARCH,ForestShadowMask,shadow);
    while(q.Proceed()){
        if(q.CandidateType()!=CANDIDATE_NON_OPAQUE_TRIANGLE)continue;
        const uint id=NvRtGetCandidateClusterID(q);
        HitSurface leaf=ReadSurface(id,q.CandidatePrimitiveIndex(),q.CandidateInstanceID(),
            q.CandidateTriangleBarycentrics(),footprintT+q.CandidateTriangleRayT(),L,eye,false);
        if(geos[leaf.geo].alphaMask==0||leaf.texel.a>=geos[leaf.geo].alphaCutoff)
            q.CommitNonOpaqueTriangleHit();
    }
    return q.CommittedStatus()==COMMITTED_TRIANGLE_HIT?0.f:1.f;
}
struct Primary {float depth;float3 color;uint2 receiver;};
Primary TracePrimary(VOut i){
    Primary result;result.depth=0;result.color=0;result.receiver=0;
    const uint eye=i.eye;
    float3 origin=eyes[eye].xyz;
    float rayLength=length(i.ray);
    float viewZ=rcp(rayLength);
    float3 direction=i.ray*viewZ;
    RayDesc ray;ray.Origin=traceOrigin.xyz+origin;ray.Direction=direction;
    ray.TMin=params.w*rayLength;ray.TMax=params.z*rayLength;
    // Stop before the invisible forest; rejected hits cannot feed the
    // existing MG2 hit eligibility and CLAS residency path.
    ray.TMax=ForestFogTraceEnd(fogAir,direction,fogOptics.y,fogOptics.x,ray.TMax);
    if(ray.TMax<=ray.TMin)return result;
    RayQuery<RAY_FLAG_NONE> q;
    q.TraceRayInline(forest,RAY_FLAG_NONE,0xff,ray);
    while(q.Proceed()){
        if(q.CandidateType()!=CANDIDATE_NON_OPAQUE_TRIANGLE)continue;
        uint id=NvRtGetCandidateClusterID(q);
        HitSurface h=ReadSurface(id,q.CandidatePrimitiveIndex(),q.CandidateInstanceID(),
            q.CandidateTriangleBarycentrics(),q.CandidateTriangleRayT(),direction,eye,false);
        if(geos[h.geo].alphaMask==0||h.texel.a>=geos[h.geo].alphaCutoff)q.CommitNonOpaqueTriangleHit();
    }
    bool found=q.CommittedStatus()==COMMITTED_TRIANGLE_HIT;
    float t=ray.TMax;
    uint id=0,instanceId=0,tri=0;
    float2 bary=0;
    if(found){
        t=q.CommittedRayT();id=NvRtGetCommittedClusterID(q);instanceId=q.CommittedInstanceID();
        tri=q.CommittedPrimitiveIndex();bary=q.CommittedTriangleBarycentrics();
    }
    bool moving=false;
    if(mobileOrigin.w!=0.f&&t>ray.TMin){
        RayDesc other=ray;
        other.Origin=mobileOrigin.xyz+origin;
        other.TMax=t;
        RayQuery<RAY_FLAG_NONE> herd;
        herd.TraceRayInline(mobileScene,RAY_FLAG_NONE,0xff,other);
        while(herd.Proceed()){}
        if(herd.CommittedStatus()==COMMITTED_TRIANGLE_HIT){
            moving=true;
            t=herd.CommittedRayT();id=NvRtGetCommittedClusterID(herd);instanceId=herd.CommittedInstanceID();
            tri=herd.CommittedPrimitiveIndex();bary=herd.CommittedTriangleBarycentrics();
        }
    }
    if(!found&&!moving)return result;
    Cluster cluster;Instance inst;Group group;float3 translation;
    HitSurface h;
    [branch]if(moving){
        cluster=mobileClusters[id];inst=mobileInstances[instanceId];group=mobileGroups[cluster.group];
        translation=mobileCenters[ForestPartitionId(inst)];
        h=SampleSurface(mobileClusters,mobileResident,mobileOwners,mobileGeos,mobileVertices,mobileIndices,
            mobileInstances,id,tri,instanceId,bary,t,direction,eye,true);
    }else{
        cluster=clusters[id];inst=instances[instanceId];group=groups[cluster.group];
        translation=renderCenters[ForestPartitionId(inst)];
        h=ReadSurface(id,tri,instanceId,bary,t,direction,eye,true);
    }
    uint g=cluster.pad.x!=0?cluster.pad.x-1:cluster.group;
    float3 center=ForestRotate(inst,group.sphere.xyz*ForestScale(inst))+ForestAnchor(inst)+translation;
    float cone=params.x*max(length(center-origin)-group.sphere.w*MaxInstanceScale(inst),.04)/max(eyes[eye].w*MaxInstanceScale(inst),1e-6);
    const float transmission=inst.data.y==ForestMobileId?1.f:ForestFogTransmission(fogAir,fogOptics.y,fogOptics.x,direction,t);
    const uint sampleBits=asuint(max(cone/max(transmission,1.f/16.f),0.f));
    if(moving)InterlockedMin(mobileHits[g],sampleBits);
    else InterlockedMin(hitSamples[g],sampleBits);
    const float3 toLight=sunPosition.xyz-(origin+direction*t);
    const float3 L=normalize(toLight);
    const float3 V=-direction;
    float3 N=h.normal;
    [branch]if(ForestGrass(inst)&&herdClock.y!=0.f){
        // PTLAS moves the actual silhouette. Sample the same field at the
        // hit for continuous light response within and between footprints.
        const float3 pos=origin+direction*t;
        const float x=dot(pos,herdX.xyz)+herdX.w,z=dot(pos,herdZ.xyz)+herdZ.w;
        const float3 up=ForestRotate(inst,float3(0,1,0));
        const float3 axis=MeadowAxis(up,herdX.xyz,herdZ.xyz,MeadowAt(x,z,herdClock.w,ForestScale(inst).y));
        // Inverse transpose of I + (axis-up)*up^T; the normal already
        // includes the ground and the authored blade pose.
        N=normalize(N+up*((dot(N,up)-dot(N,axis))/dot(axis,up)));
        if(dot(N,direction)>0.f)N=-N;
    }
    const float nl=dot(N,L),nv=saturate(dot(N,V));
    const float daylight=saturate(sunPosition.w);
    const float lunar=saturate(illumination.x);
    const float3 ambient=daylight*float3(.38,.40,.41)+max(0.f,illumination.w-daylight)*float3(.17,.24,.40);
    const float3 direct=daylight*float3(.65,.63,.58)+lunar*float3(.0015,.0024,.004);
    const float diffuse=max(nl,0.0)+h.transmission*max(-nl,0.0);
    const float3 H=L+V;
    const float h2=dot(H,H);
    float specular=0;
    if(nl>0&&nv>0&&h2>1e-8){
        const float3 halfVector=H*rsqrt(h2);
        const float nh=saturate(dot(N,halfVector)),vh=saturate(dot(V,halfVector));
        const float a=max(.05,h.roughness*h.roughness),a2=a*a;
        const float denom=nh*nh*(a2-1)+1;
        const float D=a2/max(3.14159265*denom*denom,1e-6);
        const float k=(h.roughness+1)*(h.roughness+1)*.125;
        const float G=(nl/(nl*(1-k)+k))*(nv/(nv*(1-k)+k));
        const float F=h.f0+(1-h.f0)*pow(1-vh,5);
        specular=min(1.0,D*G*F/max(4*nv,1e-4));
    }
    float visibility=1.f;
    // Skip both shadow queries for grass while keeping its direct lighting.
    [branch]if(!ForestGrass(inst)&&(params.y>0.f||mobileOrigin.w!=0.f)&&(diffuse>0.f||specular>0.f))
        visibility=BotanicalVisibility(origin+direction*t,L,length(toLight),t,eye);
    float3 color=h.texel.rgb*ambient+visibility*direct*(h.texel.rgb*diffuse+specular);
    // Same finite reverse-Z projection as XR.cpp, evaluated in view space.
    // RayT is a distance; viewZ converts it to the camera's forward depth.
    float z=t*viewZ;
    result.depth=saturate(params.w*(params.z-z)/(z*(params.z-params.w)));
    // Forest direct visibility was resolved against its own PTLAS above.
    // Mark excluded; do not misreport this receiver as an ordinary mesh.
    result.receiver=uint2(1,0);
    result.color=color;
    return result;
}
struct ColorOut {float4 color:SV_Target0;float depth:SV_Depth;};
ColorOut ForestRayColorDepth(VOut i){
    Primary hit=TracePrimary(i);if(hit.depth<=0)discard;
    ColorOut o;o.color=float4(hit.color,1);o.depth=hit.depth;return o;
}
struct SolarColorOut {float4 color:SV_Target0;uint2 receiver:SV_Target1;float depth:SV_Depth;};
SolarColorOut ForestRaySolarColorDepth(VOut i){
    Primary hit=TracePrimary(i);if(hit.depth<=0)discard;
    SolarColorOut o;o.color=float4(hit.color,1);o.receiver=hit.receiver;o.depth=hit.depth;return o;
}
