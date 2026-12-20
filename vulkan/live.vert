#version 450
#extension GL_EXT_multiview : require
layout(location=0) in vec3 pos;
layout(location=1) in vec3 normal;
layout(location=2) in vec4 albedo;
layout(location=3) in vec4 transform;
layout(location=4) in uint tag;
layout(location=5) in vec3 pose;
#extension GL_GOOGLE_include_directive : require
#include "view.glsl"
layout(location=0) out vec4 pigment;
layout(location=1) out vec3 world;
layout(location=2) out vec3 surface;
layout(location=3) out vec3 toEye;
layout(location=4) flat out uint tint;
void main(){
    float sy=sin(transform.w), cy=cos(transform.w);
    float sp=sin(pose.y), cp=cos(pose.y), sr=sin(pose.z), cr=cos(pose.z);
    mat3 rot=mat3(cr*cy-sr*sp*sy, sr*cy+cr*sp*sy, -cp*sy,
                  -sr*cp, cr*cp, sp,
                  cr*sy+sr*sp*cy, sr*sy-cr*sp*cy, cp*cy);
    vec3 scale=vec3(transform.z);
    if ((tag & 0x80000000u)!=0u)
        scale.xy*=vec2((tag>>8)&2047u,(tag>>19)&2047u)/2047.;
    world=vec3(transform.x,pose.x,transform.y)+rot*(pos*scale);
    gl_Position=projectPoint(world);
    surface=rot*(normal/max(scale,vec3(1e-7)));
    toEye=cam.eyes[gl_ViewIndex].origin.xyz-world;
    pigment=albedo;
    tint=tag&255u;
}
