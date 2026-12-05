#version 460
#extension GL_GOOGLE_include_directive : require
#include "forest_io.glsl"
layout(push_constant) uniform Eye {uint eye;} view;
layout(location=0) out vec3 nearVector;
void main(){
    vec2 p=vec2((gl_VertexIndex==1)?3.0:-1.0,(gl_VertexIndex==2)?3.0:-1.0);
    gl_Position=vec4(p,0,1);
    // Reverse-Z near plane, with the same Y inversion as basic.vert.
    vec4 w=inverse(frame.vp[view.eye])*vec4(p.x,-p.y,1,1);
    nearVector=w.xyz/w.w-frame.eyes[view.eye].xyz;
}
