#version 450
#extension GL_GOOGLE_include_directive : require
#define BASALT_SET 1
#define ENGRAVING_ACCESS readonly
#include "basalt_engrave.glsl"
#include "basic_surface.glsl"

layout(location=6) in vec3 localPosition;
layout(location=7) flat in int section;
#include "basalt_section_height.glsl"

void main(){
    uint owner=uint(abs(section)-1);
    uint slot=(engraving.yardSlots[owner]-1u)%CutCapacity;
    float level=heightAt(slot,localPosition.xz,engraving.yardCut[owner].x);
    float signSide=section>0?1.0:-1.0;
    if((localPosition.y-level)*signSide<0.0007)discard;
    outColor=shadeSurface();
}
