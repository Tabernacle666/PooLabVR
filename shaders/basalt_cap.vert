#version 450
#extension GL_GOOGLE_include_directive : require
#define BASALT_SET 1
#define ENGRAVING_ACCESS readonly
#include "basalt_engrave.glsl"
layout(push_constant) uniform Draw { mat4 mvp; mat4 model; } draw;
layout(location=0) out vec3 localPosition;
void main(){
    int section=int(draw.model[0].w);
    uint owner=uint(abs(section)-1);
    uint sequence=owner==2u?engraving.treeSlot.x:engraving.yardSlots[owner];
    uint slot=(sequence-1u)%CutCapacity;
    uint index=engraving.cuts[slot].indices[gl_VertexIndex];
    localPosition=engraving.cuts[slot].vertices[index].xyz;
    gl_Position=draw.mvp*vec4(localPosition+vec3(0,section>0?0.0007:-0.0007,0),1);
    gl_Position.y=-gl_Position.y;
}
