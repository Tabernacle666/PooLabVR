// Vulkan forest_ray.frag, pinned donor 7e27b9e3.
// Trace once per eye/pixel. The later opaque pass reuses the same hit;
// no second traversal, no native tree raster proxy.
#define NV_SHADER_EXTN_SLOT u7
#define NV_SHADER_EXTN_REGISTER_SPACE space15
#include "nvHLSLExtns.h"
static const uint Invalid=0xffffffffu;
struct Geometry {uint4 a,b;float4 sphere,color;float alphaCutoff;uint alphaMask;uint2 pad;};
struct Group {float4 sphere;float error;uint firstCluster,clusterCount,depth;};
struct Cluster {float4 sphere;uint refinedGroup,firstVertex,vertexCount,firstIndex;uint indexCount,group;uint2 pad;};
struct Vertex {float3 position,normal;float2 uv;};
struct Instance {float4 transform;uint4 data;};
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
    float4 params; // error px, ground y, far Z, near Z (scene units)
    float4 sunPosition; // xyz world position, w light enabled
    float4 illumination; // rgb direct light,w ambient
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
RWStructuredBuffer<uint> hitSamples:register(u0);
RWStructuredBuffer<float4> hitColorDepth:register(u1);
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
uint PixelIndex(float2 p,uint eye){return (eye*dimensions.y+uint(p.y))*dimensions.x+uint(p.x);}
float3 RotateY(float3 p,float a){float c=cos(a),s=sin(a);return float3(c*p.x+s*p.z,p.y,-s*p.x+c*p.z);}
float3 WorldPoint(Instance i,float3 p){return RotateY(p*i.transform.z,i.transform.w)+float3(i.transform.x,params.y,i.transform.y);}
float2 MappedUV(TextureMapping m,float2 uv){
    uv*=m.offsetScale.zw;
    return float2(m.rotationSet.x*uv.x-m.rotationSet.y*uv.y,m.rotationSet.y*uv.x+m.rotationSet.x*uv.y)+m.offsetScale.xy;
}
struct HitSurface {float4 texel;float3 normal;uint geo;};
HitSurface ReadSurface(uint clusterId,uint tri,uint instanceId,float2 bary,float t,float3 direction,uint eye){
    Cluster cluster=clusters[clusterId];uint4 storage=resident[cluster.group];
    uint geoId=groupGeometry[cluster.group];Geometry geo=geos[geoId];Surface m=materials[geo.a.y];
    uint first=storage.y+cluster.firstIndex-storage.w+tri*3u;
    uint base=storage.x+cluster.firstVertex-storage.z;
    Vertex a=vertices[base+indices[first]],b=vertices[base+indices[first+1]],c=vertices[base+indices[first+2]];
    float3 weights=float3(1-bary.x-bary.y,bary);
    float2 uv=a.uv*weights.x+b.uv*weights.y+c.uv*weights.z;
    Instance i=instances[instanceId];
    float uvScale=geo.alphaMask==0?i.transform.z:1;
    uv*=uvScale;
    float3 normal=normalize(RotateY(a.normal*weights.x+b.normal*weights.y+c.normal*weights.z,i.transform.w));
    float3 e1=b.position-a.position,e2=c.position-a.position;
    float2 u1=b.uv-a.uv,u2=c.uv-a.uv;
    float3 crossN=cross(e1,e2);float area2=dot(crossN,crossN),gradient=0;
    if(area2>1e-18){
        float3 gu=(cross(e2,crossN)*u1.x+cross(crossN,e1)*u2.x)/area2;
        float3 gv=(cross(e2,crossN)*u1.y+cross(crossN,e1)*u2.y)/area2;
        gradient=max(length(gu),length(gv));
    }
    float footprint=t/max(eyes[eye].w*i.transform.z,1e-5);
    footprint/=max(abs(dot(RotateY(crossN*rsqrt(max(area2,1e-18)),i.transform.w),direction)),.15);
    float4 texel=float4(m.colorRoughness.rgb,m.opacity.x);
    if(m.albedo!=Invalid){
        Texture2D<float4> image=ResourceDescriptorHeap[NonUniformResourceIndex(m.albedo)];
        SamplerState sampling=SamplerDescriptorHeap[NonUniformResourceIndex(uint(m.mapping[0].rotationSet.w))];
        uint w,h,levels;image.GetDimensions(0,w,h,levels);
        float2 mapped=MappedUV(m.mapping[0],uv);
        float lod=clamp(log2(max(footprint*gradient*uvScale*max(w,h)*max(abs(m.mapping[0].offsetScale.z),abs(m.mapping[0].offsetScale.w)),1.0)),0.0,float(levels-1));
        if(geo.alphaMask!=0){
            float2 border=.5*exp2(ceil(lod))/float2(w,h);
            mapped=clamp(mapped,border,1-border);
        }
        texel*=image.SampleLevel(sampling,mapped,lod);
    }
    texel.rgb*=m.tintGamma.rgb;
    if(m.tintGamma.w!=1)texel.rgb=pow(max(texel.rgb,0),rcp(m.tintGamma.w));
    HitSurface result;result.texel=texel;result.normal=normal;result.geo=geoId;return result;
}
struct Primary {float depth;uint2 receiver;};
Primary TracePrimary(VOut i){
    Primary result;result.depth=0;result.receiver=0;
    const uint eye=i.eye;
    const uint slot=PixelIndex(i.position.xy,eye);
    hitColorDepth[slot]=0;
    float3 origin=eyes[eye].xyz;
    float rayLength=length(i.ray);
    float viewZ=rcp(rayLength);
    float3 direction=i.ray*viewZ;
    RayDesc ray;ray.Origin=origin;ray.Direction=direction;
    ray.TMin=params.w*rayLength;ray.TMax=params.z*rayLength;
    RayQuery<RAY_FLAG_NONE> q;
    q.TraceRayInline(forest,RAY_FLAG_NONE,0xff,ray);
    while(q.Proceed()){
        if(q.CandidateType()!=CANDIDATE_NON_OPAQUE_TRIANGLE)continue;
        uint id=NvRtGetCandidateClusterID(q);
        HitSurface h=ReadSurface(id,q.CandidatePrimitiveIndex(),q.CandidateInstanceID(),
            q.CandidateTriangleBarycentrics(),q.CandidateTriangleRayT(),direction,eye);
        if(geos[h.geo].alphaMask==0||h.texel.a>=geos[h.geo].alphaCutoff)q.CommitNonOpaqueTriangleHit();
    }
    if(q.CommittedStatus()!=COMMITTED_TRIANGLE_HIT)return result;
    float t=q.CommittedRayT();uint id=NvRtGetCommittedClusterID(q),instanceId=q.CommittedInstanceID();
    uint g=clusters[id].group;Instance inst=instances[instanceId];Group group=groups[g];
    float3 center=WorldPoint(inst,group.sphere.xyz);
    float cone=params.x*max(length(center-origin)-group.sphere.w*inst.transform.z,.04)/max(eyes[eye].w*inst.transform.z,1e-6);
    InterlockedMin(hitSamples[g],asuint(max(cone,0)));
    HitSurface h=ReadSurface(id,q.CommittedPrimitiveIndex(),instanceId,q.CommittedTriangleBarycentrics(),t,direction,eye);
    if(geos[h.geo].b.w!=0&&dot(h.normal,direction)>0)h.normal=-h.normal;
    // Identical lighting complexity to the measured Vulkan primary pass.
    // Legacy solar shadow receivers/casters are a separate C3 integration.
    float diffuse=max(dot(h.normal,normalize(float3(.4,.8,-.5))),0.0);
    float3 light= sunPosition.w!=0?float3(.4,.4,.4)+.6*diffuse:
        float3(.08,.12,.21)*(.7+.3*diffuse);
    float3 color=h.texel.rgb*light;
    // Same finite reverse-Z projection as XR.cpp, evaluated in view space.
    // RayT is a distance; viewZ converts it to the camera's forward depth.
    float z=t*viewZ;
    result.depth=saturate(params.w*(params.z-z)/(z*(params.z-params.w)));
    // C2 has the donor's direct illumination, not Legacy solar visibility.
    // Mark excluded; do not misreport this receiver as an ordinary mesh.
    result.receiver=uint2(1,0);
    hitColorDepth[slot]=float4(color,result.depth);
    return result;
}
float ForestRayDepth(VOut i):SV_Depth{
    Primary hit=TracePrimary(i);if(hit.depth<=0)discard;return hit.depth;
}
struct SolarDepthOut {uint2 receiver:SV_Target0;float depth:SV_Depth;};
SolarDepthOut ForestRaySolarDepth(VOut i){
    Primary hit=TracePrimary(i);if(hit.depth<=0)discard;
    SolarDepthOut o;o.receiver=hit.receiver;o.depth=hit.depth;return o;
}
struct ColorOut {float4 color:SV_Target0;float depth:SV_Depth;};
ColorOut ForestRayColor(VOut i){
    float4 hit=hitColorDepth[PixelIndex(i.position.xy,i.eye)];if(hit.w<=0)discard;
    ColorOut o;o.color=float4(hit.xyz,1);o.depth=hit.w;return o;
}
struct ReflectOut {float4 color:SV_Target0;float4 reflection:SV_Target1;float depth:SV_Depth;};
ReflectOut ForestRayColorReflect(VOut i){
    float4 hit=hitColorDepth[PixelIndex(i.position.xy,i.eye)];if(hit.w<=0)discard;
    ReflectOut o;o.color=float4(hit.xyz,1);o.reflection=0;o.depth=hit.w;return o;
}
