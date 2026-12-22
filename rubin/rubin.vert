#version 450
#extension GL_EXT_multiview : require
#extension GL_GOOGLE_include_directive : require
#include "../vulkan/view.glsl"
layout(location=0) in vec3 pos;
layout(location=1) in vec3 n;
layout(location=2) in vec4 material;
layout(location=0) out vec3 ray;
layout(location=1) out vec3 normal;
layout(location=2) out vec2 uv;
layout(location=3) flat out vec2 id;
void main(){
    Eye e=cam.eyes[gl_ViewIndex];
    id=material.zw;normal=n;uv=material.xy;
    if(id.x==0.){
        gl_Position=vec4(pos.xy,0.0000001,1.);
        ray=e.forward.xyz+(pos.x-e.x.w)*e.x.xyz/dot(e.x.xyz,e.x.xyz)
                         +(pos.y-e.y.w)*e.y.xyz/dot(e.y.xyz,e.y.xyz);
    }else{
        ray=pos-e.origin.xyz;
        gl_Position=projectPoint(pos);
    }
}
