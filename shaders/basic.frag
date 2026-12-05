#version 460
#extension GL_GOOGLE_include_directive : require
#extension GL_EXT_ray_query : require
#extension GL_EXT_shader_explicit_arithmetic_types_int64 : require
#extension GL_NV_cluster_acceleration_structure : require
#define FOREST_SET 1
#include "forest_io.glsl"
#include "world_light.glsl"
layout(early_fragment_tests) in;
layout(location=0) in vec3 world;
layout(location=1) in vec3 n;
layout(location=2) in vec4 tint;
layout(location=3) in vec3 glow;
layout(location=4) in vec2 material;
layout(location=0) out vec4 outColor;
layout(set=0,binding=0) uniform sampler2DArray surfaceAtlas;
layout(set=0,binding=1,std140) uniform World {vec4 light;vec4 viewer;vec4 lamp;vec4 bikeLamp;vec4 bikeAxis;vec4 fogLayer;vec4 fogTint;vec4 atcLamp;vec4 atcAxis;vec4 shuttleLamps[2];vec4 shuttleAxes[2];vec4 shuttleOptics;} scene;

bool foliageBlocks(uint clusterId,uint triangleId,vec2 bary){
    Cluster cluster=clusters[clusterId];
    uint geoId=groupGeometry[cluster.group];
    Geometry geo=geos[geoId];
    if(geo.alphaMask==0u)return true;
    uvec4 storage=residentGroups[cluster.group];
    uint first=storage.y+(cluster.firstIndex-storage.w)+triangleId*3u;
    uint base=storage.x+(cluster.firstVertex-storage.z);
    vec2 a=vertices[base+indices[first]].b.zw;
    vec2 b=vertices[base+indices[first+1u]].b.zw;
    vec2 c=vertices[base+indices[first+2u]].b.zw;
    vec2 uv=a+(b-a)*bary.x+(c-a)*bary.y;
    return textureLod(forestTexture,vec3(clamp(uv,vec2(.002),vec2(.998)),float(geoId)),0.0).a>=geo.alphaCutoff;
}

float directVisibility(vec3 normal,float viewerDistance){
    if(scene.light.z==0.0||scene.light.x==0.0||viewerDistance>=32.0||
       dot(normal,sunDirection)<=0.0)return 1.0;
    rayQueryEXT ray;
    uint64_t address=uint64_t(frame.ptlas.x)|(uint64_t(frame.ptlas.y)<<32);
    rayQueryInitializeEXT(ray,accelerationStructureEXT(address),gl_RayFlagsTerminateOnFirstHitEXT,
        0xff,world+normal*.045,.02,sunDirection,42.0);
    while(rayQueryProceedEXT(ray)){
        if(rayQueryGetIntersectionTypeEXT(ray,false)!=gl_RayQueryCandidateIntersectionTriangleEXT)continue;
        uint clusterId=uint(rayQueryGetIntersectionClusterIdNV(ray,false));
        uint tri=uint(rayQueryGetIntersectionPrimitiveIndexEXT(ray,false));
        if(foliageBlocks(clusterId,tri,rayQueryGetIntersectionBarycentricsEXT(ray,false)))
            rayQueryConfirmIntersectionEXT(ray);
    }
    return rayQueryGetIntersectionTypeEXT(ray,true)==gl_RayQueryCommittedIntersectionTriangleEXT
        ?smoothstep(22.0,32.0,viewerDistance):1.0;
}

void main(){
    bool ground=tint.a<0.0;
    vec3 color=tint.rgb;
    if(ground){
        float layer=float(textureSize(surfaceAtlas,0).z-1);
        color=texture(surfaceAtlas,vec3(world.xz*.25,layer)).rgb;
        color*=1.0+.17*sin(world.x*.024+world.z*.018)*sin(world.z*.031-world.x*.013);
    }
    vec2 light=scene.light.xy;
    vec3 normal=normalize(n);
    float distanceM=length(world-scene.viewer.xyz);
    float sun=max(dot(normal,sunDirection),0.0)*.60*light.x;
    if(ground)sun*=directVisibility(normal,distanceM);
    vec3 ambient=worldAmbient(light);
    vec3 pole=poleLight(world,normal,scene.lamp);
    vec3 beam=headlight(world,normal,scene.bikeLamp,scene.bikeAxis);
    vec3 atcBeam=headlight(world,normal,scene.atcLamp,scene.atcAxis);
    vec3 specular=vec3(0.0);
    if(material.x<.98&&distanceM<90.0){
        vec3 view=(scene.viewer.xyz-world)/max(distanceM,.001);
        float exponent=mix(100.0,4.0,material.x*material.x);
        vec3 tintSpec=mix(vec3(.04),color,material.y);
        if(sun>0.0)specular+=tintSpec*sun*pow(max(dot(normal,normalize(sunDirection+view)),0.0),exponent);
        if(pole.r>0.0)specular+=tintSpec*pole*pow(max(dot(normal,normalize(normalize(scene.lamp.xyz-world)+view)),0.0),exponent);
        if(beam.r>0.0)specular+=tintSpec*beam*pow(max(dot(normal,normalize(normalize(scene.bikeLamp.xyz-world)+view)),0.0),exponent);
    }
    vec3 shipBeam=shuttleLighting(world,normal,scene.shuttleLamps[0],scene.shuttleAxes[0],scene.shuttleOptics)
        +shuttleLighting(world,normal,scene.shuttleLamps[1],scene.shuttleAxes[1],scene.shuttleOptics);
    color=color*(ambient+sun+pole+beam+atcBeam+shipBeam)+specular;
    float fixture=tint.a>1.0?scene.light.w:1.0;
    outColor=vec4(sceneFog(color+glow*fixture,light,scene.viewer.xyz,world,distanceM,scene.fogLayer,scene.fogTint.rgb),ground?1.0:min(tint.a,1.0));
}
