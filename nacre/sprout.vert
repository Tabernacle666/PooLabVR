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
    int off=354080+gl_InstanceIndex*8;
    vec4 pose=uintBitsToFloat(uvec4(board.pixels[off],board.pixels[off+1],board.pixels[off+2],board.pixels[off+3]));
    vec4 seed=uintBitsToFloat(uvec4(board.pixels[off+4],board.pixels[off+5],board.pixels[off+6],board.pixels[off+7]));
    mat2 turn=mat2(seed.x,seed.y,-seed.y,seed.x);
    vec3 p=position*pose.w;
    p.xz=turn*p.xz;
    normal=n;normal.xz=turn*normal.xz;
    float t=board.row[5].x;
    vec2 root=pose.xz+p.xz;
    float wind=sin(seed.z+dot(p.xz,vec2(.392699,.19635))+t*1.75)*board.row[16].w;
    if(color.x>=6.){
        vec3 radial=normalize(vec3(root.x,R,root.y));
        float soil=heightAt(frame()*radial*R);
        float track=imprint(root);
        float flatten=smoothstep(.004,.027,-track);
        p.y*=mix(1.,.055,flatten)*smoothstep(.04,.34,soil);
        p.x+=p.y*wind*.32;
        p.y+=soil-dot(root,root)/(2.*R)+track*board.row[6].z-.018;
    }else{
        p.x+=wind*.002*p.y*p.y;
        p.xz*=1.+.15*seed.w;
        p.y*=1.-.12*seed.w;
        p.y+=pose.y;
    }
    p.xz+=pose.xz;
    ray=p-cam.eyes[gl_ViewIndex].origin.xyz;
    world=vec4(p,position.y);
    paint=vec4(color.x,position.yz,-1.);
    gl_Position=projectPoint(p);
}
