#version 460
#extension GL_GOOGLE_include_directive : require
#extension GL_EXT_ray_query : require
#extension GL_EXT_shader_explicit_arithmetic_types_int64 : require
#extension GL_NV_cluster_acceleration_structure : require
#include "forest_io.glsl"
#include "forest_hits.glsl"
#include "forest_section.glsl"
#define BASALT_BINDING 29
#define ENGRAVING_ACCESS readonly
#include "basalt_engrave.glsl"
#include "basalt_section_height.glsl"
layout(push_constant) uniform Eye {uint eye;} view;
layout(location=0) in vec3 nearVector;
layout(location=0) out vec4 outColor;
layout(constant_id=0) const uint night=0;
struct Surface {vec4 texel;vec3 normal;uint material;};
Surface surface(uint clusterId,uint triangleId,uint instanceId,vec2 bary,float t,vec3 rayDir){
    Cluster cluster=clusters[clusterId];
    uvec4 storage=residentGroups[cluster.group];
    uint geoId=groupGeometry[cluster.group];
    Geometry geo=geos[geoId];
    uint first=storage.y+(cluster.firstIndex-storage.w)+triangleId*3u;
    uint base=storage.x+(cluster.firstVertex-storage.z);
    Vertex a=vertices[base+indices[first]];
    Vertex b=vertices[base+indices[first+1u]];
    Vertex c=vertices[base+indices[first+2u]];
    vec3 weights=vec3(1.0-bary.x-bary.y,bary);
    vec2 uv=a.b.zw*weights.x+b.b.zw*weights.y+c.b.zw*weights.z;
    Instance instance=instances[instanceId];
    // Bark is authored in metres. Sprig UVs address the full alpha atlas.
    float uvScale=geo.alphaMask==0u?instance.transform.z:1.0;
    uv*=uvScale;
    float co=cos(instance.transform.w),si=sin(instance.transform.w);
    vec3 n=vec3(a.a.w,a.b.xy)*weights.x+vec3(b.a.w,b.b.xy)*weights.y+vec3(c.a.w,c.b.xy)*weights.z;
    n=normalize(rotateY(n,co,si));
    // Explicit ray-cone texture footprint, in object units. Candidate alpha
    // tests use the same mip as the committed hit, without implicit derivatives.
    vec3 e1=b.a.xyz-a.a.xyz,e2=c.a.xyz-a.a.xyz;
    vec2 u1=b.b.zw-a.b.zw,u2=c.b.zw-a.b.zw;
    vec3 crossN=cross(e1,e2);
    float area2=dot(crossN,crossN);
    float gradient=0.0;
    if(area2>1e-18){
        vec3 gu=(cross(e2,crossN)*u1.x+cross(crossN,e1)*u2.x)/area2;
        vec3 gv=(cross(e2,crossN)*u1.y+cross(crossN,e1)*u2.y)/area2;
        gradient=max(length(gu),length(gv));
    }
    float footprint=t/max(frame.eyes[view.eye].w*instance.transform.z,1e-5);
    vec3 faceNormal=rotateY(crossN*inversesqrt(max(area2,1e-18)),co,si);
    footprint/=max(abs(dot(faceNormal,rayDir)),0.15);
    float lod=clamp(log2(max(footprint*gradient*uvScale*float(textureSize(forestTexture,0).x),1.0)),0.0,float(textureQueryLevels(forestTexture)-1));
    if(geo.alphaMask!=0u){
        float border=0.5*exp2(ceil(lod))/float(textureSize(forestTexture,0).x);
        uv=clamp(uv,vec2(border),vec2(1.0-border));
    }
    Surface hit;
    hit.texel=textureLod(forestTexture,vec3(uv,float(geoId)),lod)*geo.color;
    hit.normal=n;hit.material=geoId;return hit;
}
void main(){
    vec3 origin=frame.eyes[view.eye].xyz;
    float nearDistance=length(nearVector);
    vec3 direction=nearVector/max(nearDistance,1e-6);
    // The reverse-Z projection determines the exact near-plane intersection.
    // The view-space Z of a unit ray equals the homogeneous clip W.
    float viewZ=(frame.vp[view.eye]*vec4(direction,0)).w;
    float farDistance=frame.params.z/max(viewZ,1e-6);
    rayQueryEXT rq;
    rayQueryInitializeEXT(rq,accelerationStructureEXT(uint64_t(frame.ptlas.x)|(uint64_t(frame.ptlas.y)<<32)),gl_RayFlagsNoneEXT,0xff,origin,nearDistance,direction,farDistance);
    while(rayQueryProceedEXT(rq)){
        if(rayQueryGetIntersectionTypeEXT(rq,false)==gl_RayQueryCandidateIntersectionTriangleEXT){
            uint clusterId=uint(rayQueryGetIntersectionClusterIdNV(rq,false));
            uint tri=uint(rayQueryGetIntersectionPrimitiveIndexEXT(rq,false));
            uint instanceId=uint(rayQueryGetIntersectionInstanceCustomIndexEXT(rq,false));
            if(section.source.z!=0u&&(instanceId==section.source.x||instanceId==frame.counts.x)){
                uint slot=(engraving.treeSlot.x-1u)%CutCapacity;
                vec3 local=(rayQueryGetIntersectionObjectRayOriginEXT(rq,false)+
                            rayQueryGetIntersectionObjectRayDirectionEXT(rq,false)*rayQueryGetIntersectionTEXT(rq,false))*
                            engraving.treeInfo.z;
                float side=instanceId==frame.counts.x?1.0:-1.0;
                if(side*(local.y-heightAt(slot,local.xz,engraving.treeCut.x))<0.0007)continue;
                instanceId=section.source.x;
            }
            Surface hit=surface(clusterId,tri,instanceId,rayQueryGetIntersectionBarycentricsEXT(rq,false),rayQueryGetIntersectionTEXT(rq,false),direction);
            Geometry geo=geos[hit.material];
            if(geo.alphaMask==0u||hit.texel.a>=geo.alphaCutoff)rayQueryConfirmIntersectionEXT(rq);
        }
    }
    if(rayQueryGetIntersectionTypeEXT(rq,true)!=gl_RayQueryCommittedIntersectionTriangleEXT)discard;
    float t=rayQueryGetIntersectionTEXT(rq,true);
    uint clusterId=uint(rayQueryGetIntersectionClusterIdNV(rq,true));
    uint instanceId=uint(rayQueryGetIntersectionInstanceCustomIndexEXT(rq,true));
    bool moved=instanceId==frame.counts.x;
    if(moved)instanceId=section.source.x;
    // NVIDIA: record only a committed hit, never a rejected alpha candidate.
    // Primary cone width at the group sphere equals the camera metric.
    uint groupId=clusters[clusterId].group;
    Instance inst=instances[instanceId];
    vec4 sphere=worldSphere(inst,hitGroups[groupId].sphere);
    float width=frame.params.x*max(length(sphere.xyz-origin)-sphere.w,0.04)/max(frame.eyes[view.eye].w*inst.transform.z,1e-6);
    if(!moved)atomicMin(hitSamples[groupId],floatBitsToUint(max(width,0.0)));
    Surface hit=surface(clusterId,uint(rayQueryGetIntersectionPrimitiveIndexEXT(rq,true)),
        instanceId,rayQueryGetIntersectionBarycentricsEXT(rq,true),t,direction);
    vec3 normal=hit.normal;
    if(moved)normal=normalize(mat3(rayQueryGetIntersectionObjectToWorldEXT(rq,true))*
                              turnY(normal,-engraving.treeInfo.w));
    if(geos[hit.material].b.w!=0u&&dot(normal,direction)>0.0)normal=-normal;
    float diffuse=max(dot(normal,normalize(vec3(.4,.8,-.5))),0.0);
    vec3 illumination=night!=0u?vec3(.08,.12,.21)*(.7+.3*diffuse):vec3(.4+.6*diffuse);
    outColor=vec4(hit.texel.rgb*illumination,1);
    vec4 clip=frame.vp[view.eye]*vec4(origin+direction*t,1);
    gl_FragDepth=clamp(clip.z/clip.w,0.0,1.0);
}
