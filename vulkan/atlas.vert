#version 450
layout(push_constant) uniform Lens {vec4 params;} lens;
layout(location=0) out vec2 uv;
layout(location=1) flat out vec3 frame;
void main(){
    uv=vec2((gl_VertexIndex<<1)&2,gl_VertexIndex&2);
    gl_Position=vec4(uv*2.-1.,0.,1.);
    frame=lens.params.xyz;
}
