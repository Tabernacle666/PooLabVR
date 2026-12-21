#version 450
#extension GL_EXT_multiview : require
#extension GL_GOOGLE_include_directive : require
#include "../vulkan/view.glsl"
layout(location=0) out vec3 ray;
layout(location=1) out vec3 normal;
layout(location=2) out vec4 world;
layout(location=3) flat out vec4 paint;
void main(){
    Eye e=cam.eyes[gl_ViewIndex];
    vec2 corner=vec2((gl_VertexIndex<<1)&2,gl_VertexIndex&2)*2.-1.;
    gl_Position=vec4(corner,.000001,1.);
    ray=e.forward.xyz+(corner.x-e.x.w)*e.x.xyz/dot(e.x.xyz,e.x.xyz)
            +(corner.y-e.y.w)*e.y.xyz/dot(e.y.xyz,e.y.xyz);
    normal=vec3(0,1,0);world=vec4(0);paint=vec4(-2);
}
