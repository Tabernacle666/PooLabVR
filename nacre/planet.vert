#version 450
#extension GL_EXT_multiview : require
#extension GL_GOOGLE_include_directive : require
#include "../vulkan/view.glsl"
layout(location=0) out vec3 ray;
layout(location=1) out vec3 normal;
layout(location=2) out vec4 world;
layout(location=3) flat out vec4 paint;
#include "terrain.glsl"
layout(location=0) in vec3 position;
layout(location=1) in vec3 n;
layout(location=2) in vec4 color;
void main(){
    vec3 p=position;
    vec3 coord=frame()*(position+vec3(0,R,0));
    float distance=length(position);
    float track=distance<20.?imprint(position.xz):0.;
    float h=heightAt(coord)+track*board.row[6].z;
    float wave=0.;
    if(h<.16&&distance<120.){
        vec2 q=coord.xz+coord.y*vec2(.37,.64);
        vec3 phase=vec3(dot(q,vec2(19,39)),dot(q,vec2(-51,11)),dot(q,vec2(73,-84)))*.09817477
                   +board.row[5].x*vec3(1.,-1.3,1.8);
        wave=dot(sin(phase),vec3(.021,.014,.005))*board.row[5].y*(1.-smoothstep(18.,120.,distance));
    }
    p+=n*max(h,wave);
    world=vec4(p,track);normal=n*(2.+clamp(h-wave,-.8,1.));
    paint=vec4(-1);
    ray=p-cam.eyes[gl_ViewIndex].origin.xyz;
    gl_Position=projectPoint(p);
}
