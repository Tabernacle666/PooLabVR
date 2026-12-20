#version 450
#extension GL_EXT_multiview : require
#extension GL_GOOGLE_include_directive : require
#include "view.glsl"
layout(location=0) out vec2 uv;
layout(location=1) flat out int guide;
void main(){
    guide=gl_InstanceIndex;
    bool cue=board.row[9].w>0.;
    vec2 corner=vec2(gl_VertexIndex&1,gl_VertexIndex>>1);
    vec2 size=board.row[18].xy;
    uv=corner*size;
    vec4 plane=guide==1?vec4(board.row[17].xyz,board.row[18].w):board.row[7];
    vec2 xy=plane.xy+(uv-size*.5)*vec2(1.,-1.)/plane.w;
    int i=cue?13:0;
    vec3 pt=plane.z*board.row[i+2].xyz+xy.x*board.row[i].xyz+xy.y*board.row[i+1].xyz;
    if(cue) pt+=board.row[9].xyz;
    gl_Position=projectPoint(board.row[3].xyz+board.row[0].w*pt);
}
