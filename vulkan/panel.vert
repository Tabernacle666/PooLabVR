#version 450
#extension GL_EXT_multiview : require
#extension GL_GOOGLE_include_directive : require
#include "view.glsl"
layout(location=0) out vec2 uv;
void main(){
    bool cue=board.row[9].w>0.;
    bool hint=board.row[2].w==1. && !cue;
    vec2 corner=vec2(gl_VertexIndex&1,gl_VertexIndex>>1);
    uv=corner*vec2(800.,hint?46.:240.);
    vec2 xy=(uv-vec2(400.,cue?120.:-board.row[7].w))/(cue?1150.:600.);
    int i=cue?13:0;
    vec3 pt=board.row[i+2].xyz+xy.x*board.row[i].xyz-xy.y*board.row[i+1].xyz;
    if(cue) pt+=board.row[9].xyz;
    gl_Position=projectPoint(board.row[3].xyz+board.row[0].w*pt);
}
