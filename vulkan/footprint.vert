#version 450
#extension GL_EXT_multiview : require
#extension GL_GOOGLE_include_directive : require
#include "view.glsl"
layout(location=2) out float crystal;
layout(location=0) out vec2 uv;
layout(location=1) flat out float sheet;
void main(){
    int side=int(board.row[5].x);
    const vec2 corner[6]=vec2[6](vec2(0,0),vec2(1,0),vec2(1,1),vec2(0,0),vec2(1,1),vec2(0,1));
    int id=gl_VertexIndex/6;
    ivec2 cell=ivec2(id%side,id/side);
    sheet=float(gl_InstanceIndex);
    // Adjacent cells evaluate exactly the same endpoints. Only the tessellation
    // changes. All sheets project to the same rectangle in each eye.
    uv=(vec2(cell)+corner[gl_VertexIndex%6])*(2./float(side))-1.;
    crystal=sin(28.*uv.x+board.row[0].y)*cos(36.*uv.y-uv.x*12.);
    gl_Position=projectPoint(vec3(0.,0.,-3.));
    gl_Position.xy+=uv*board.row[5].y*gl_Position.w;
}
