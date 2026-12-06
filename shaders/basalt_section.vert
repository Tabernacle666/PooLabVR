#version 450
layout(location=0) in vec3 position;
layout(location=1) in vec3 normal;
layout(location=2) in vec4 color;
layout(location=3) in vec3 emission;
layout(location=4) in vec2 vertexUv;
layout(location=5) in int vertexLayer;
layout(push_constant) uniform Draw { mat4 mvp; mat4 model; } draw;
layout(location=0) out vec3 world;
layout(location=1) out vec3 n;
layout(location=2) out vec4 tint;
layout(location=3) out vec3 glow;
layout(location=4) out vec2 uv;
layout(location=5) flat out int layer;
layout(location=6) out vec3 localPosition;
layout(location=7) flat out int section;
void main(){
    gl_Position=draw.mvp*vec4(position,1.0);
    gl_Position.y=-gl_Position.y;
    world=(draw.model*vec4(position,1.0)).xyz;
    n=mat3(draw.model)*normal;
    tint=color;
    glow=emission;
    uv=vertexUv;layer=vertexLayer;
    localPosition=position;
    section=int(draw.model[0].w);
}
