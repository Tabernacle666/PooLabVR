#define NV_SHADER_EXTN_SLOT u7
#define NV_SHADER_EXTN_REGISTER_SPACE space15
#include "nvHLSLExtns.h"
static const uint Invalid=0xffffffffu;
struct Geometry {uint4 a,b;float4 sphere,color;float alphaCutoff;uint alphaMask;uint2 pad;};
struct Group {float4 sphere;float error;uint firstCluster,clusterCount,depth;};
struct Cluster {float4 sphere;uint refinedGroup,firstVertex,vertexCount,firstIndex;uint indexCount,group;uint2 pad;};
struct Vertex {float3 position,normal;float2 uv;};
#include "mg2_pose.hlsli"
#include "mg2_fog.hlsli"
cbuffer Mg2RayFrame:register(b0){
    row_major float4x4 vp[2];
    float4 eyes[2];
    uint4 dimensions;
    float4 params;
    float4 sunPosition;
    float4 illumination;
    float4 traceOrigin;
    float4 fogAir,fogOptics;
};
RaytracingAccelerationStructure mg2:register(t0);
StructuredBuffer<Geometry> geos:register(t1);
StructuredBuffer<Group> groups:register(t2);
StructuredBuffer<Cluster> clusters:register(t3);
StructuredBuffer<uint4> resident:register(t4);
StructuredBuffer<Vertex> vertices:register(t5);
StructuredBuffer<uint> indices:register(t6);
StructuredBuffer<Instance> instances:register(t7);
StructuredBuffer<uint> groupGeometry:register(t8);
StructuredBuffer<float3> renderCenters:register(t9);
RWStructuredBuffer<uint> hitSamples:register(u0);
struct VOut {
    float4 position:SV_Position;
    noperspective float3 ray:TEXCOORD0;
    nointerpolation uint eye:TEXCOORD1;
};
VOut Mg2RayVS(uint id:SV_VertexID,uint eye:SV_ViewID){
    VOut o;float2 uv=float2((id<<1)&2,id&2);
    float2 ndc=uv*float2(2,-2)+float2(-1,1);
    o.position=float4(ndc,0,1);o.eye=eye;
    float3 x=float3(vp[eye][0][0],vp[eye][1][0],vp[eye][2][0]);
    float3 y=float3(vp[eye][0][1],vp[eye][1][1],vp[eye][2][1]);
    float3 w=float3(vp[eye][0][3],vp[eye][1][3],vp[eye][2][3]);
    float3 a=cross(y,w),b=cross(w,x),c=cross(x,y);
    o.ray=(ndc.x*a+ndc.y*b+c)/dot(x,a);
    return o;
}
float MaxInstanceScale(Instance i){float3 s=Mg2Scale(i);return max(s.z,max(s.x,s.y));}
float3 WorldPoint(Instance i,float3 p){return Mg2Rotate(i,p*Mg2Scale(i))+Mg2Anchor(i)+renderCenters[Mg2PartitionId(i)];}
struct Primary { float4 color:SV_Target; float depth:SV_Depth; };
Primary Mg2RayPS(VOut i){
    Primary result;
    result.color=float4(.008,.013,.024,1);
    result.depth=0;
    const uint eye=i.eye;
    float3 origin=eyes[eye].xyz;
    float rayLength=length(i.ray);
    float viewZ=rcp(rayLength);
    float3 direction=i.ray*viewZ;
#ifdef TORQUE
    float3 cell=floor(direction*490.);
    float seed=frac(sin(dot(cell,float3(14.75,28.171,9.89)))*29431.75);
    float slit=abs(dot(direction,normalize(float3(-.38,1,.15))));
    float3 mist=lerp(float3(.033,.008,.095),float3(.003,.075,.135),.5+.5*sin(direction.x*9+direction.y*7));
    result.color.rgb=float3(.002,.004,.015)+mist*exp(-slit*6.)+float3(.63,.8,1)*smoothstep(.9988,1.,seed);
#endif
    RayDesc ray;
    ray.Origin=traceOrigin.xyz+origin;
    ray.Direction=direction;
    ray.TMin=params.w*rayLength;
    ray.TMax=Mg2FogTraceEnd(fogAir,direction,fogOptics.y,fogOptics.x,params.z*rayLength);
    if(ray.TMax<=ray.TMin)return result;
    RayQuery<RAY_FLAG_FORCE_OPAQUE> q;
    q.TraceRayInline(mg2,RAY_FLAG_NONE,0xff,ray);
    while(q.Proceed()){}
    if(q.CommittedStatus()!=COMMITTED_TRIANGLE_HIT)return result;
    float t=q.CommittedRayT();uint id=NvRtGetCommittedClusterID(q),instanceId=q.CommittedInstanceID();
#ifdef TORQUE
    if(sampling!=0)Observe(instanceId,id,q.CommittedPrimitiveIndex());
#endif
    Cluster cluster=clusters[id];uint g=cluster.pad.x!=0?cluster.pad.x-1:cluster.group;
    Instance inst=instances[instanceId];Group group=groups[cluster.group];
    float3 center=WorldPoint(inst,group.sphere.xyz);
    float cone=params.x*max(length(center-origin)-group.sphere.w*MaxInstanceScale(inst),.04)/max(eyes[eye].w*MaxInstanceScale(inst),1e-6);
    const float transmission=Mg2FogTransmission(fogAir,fogOptics.y,fogOptics.x,direction,t);
    const float visibleCone=cone/max(transmission,1.f/16.f);
    InterlockedMin(hitSamples[g],asuint(max(visibleCone,0.f)));
    uint4 storage=resident[cluster.group];
    uint first=storage.y+cluster.firstIndex-storage.w+q.CommittedPrimitiveIndex()*3u;
    uint base=storage.x+cluster.firstVertex-storage.z;
    float2 uv=q.CommittedTriangleBarycentrics();
    float3 n=vertices[base+indices[first]].normal*(1-uv.x-uv.y)
        +vertices[base+indices[first+1]].normal*uv.x
        +vertices[base+indices[first+2]].normal*uv.y;
    n=normalize(Mg2Rotate(inst,n));
    if(dot(n,direction)>0)n=-n;
    float3 p=origin+direction*t;
    float3 L=normalize(sunPosition.xyz-p);
    float diffuse=saturate(dot(n,L));
    if(diffuse>0&&params.y>0.01){
        RayDesc shadow;
        shadow.Origin=traceOrigin.xyz+p+n*.002;
        shadow.Direction=L;
        shadow.TMin=.001;
        shadow.TMax=min(length(sunPosition.xyz-p),params.y);
        RayQuery<RAY_FLAG_FORCE_OPAQUE|RAY_FLAG_ACCEPT_FIRST_HIT_AND_END_SEARCH> test;
        test.TraceRayInline(mg2,RAY_FLAG_NONE,0xff,shadow);
        while(test.Proceed()){}
        if(test.CommittedStatus()==COMMITTED_TRIANGLE_HIT)diffuse=0;
    }
    float3 color=geos[groupGeometry[cluster.group]].color.rgb*(illumination.w+sunPosition.w*diffuse);
#ifdef TORQUE
    float3 albedo=geos[groupGeometry[cluster.group]].color.rgb;
    float rim=pow(saturate(1+dot(n,direction)),3.);
    float spec=pow(saturate(dot(n,normalize(L-direction))),68.);
    float3 reflected=reflect(direction,n);
    float band=smoothstep(.86,.97,cos(reflected.y*12+reflected.z*3));
    color=albedo*(.105+diffuse*.65+rim*.8+band*.32)+spec*1.4+rim*float3(.06,.15,.23);
    if(inst.data.x<3u)color+=albedo*(inst.transform.z>.4?1.35:.56);
#endif
    result.color.rgb=lerp(result.color.rgb,color,transmission);
    float z=t*viewZ;
    result.depth=saturate(params.w*(params.z-z)/(z*(params.z-params.w)));
    return result;
}
