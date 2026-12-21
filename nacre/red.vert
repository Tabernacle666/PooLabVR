#version 450
#extension GL_EXT_multiview : require
#extension GL_GOOGLE_include_directive : require
#include "../vulkan/view.glsl"
layout(location=0) in vec3 position;
layout(location=1) in vec3 n;
layout(location=2) in vec4 color;
layout(location=0) out vec3 ray;
layout(location=1) out vec3 normal;
layout(location=2) out vec4 world;
layout(location=3) flat out vec4 paint;
vec3 turn(vec4 q,vec3 v){return v+2.*cross(q.xyz,cross(q.xyz,v)+v*q.w);}
void main(){
    int part=gl_InstanceIndex;
    vec3 p=position;
    normal=n;
    if(part>=2){
        vec3 pivot=vec3(0,.3175,part==2?-.6085:.6285);
        p=pivot+turn(board.row[11],p-pivot);
        normal=turn(board.row[11],normal);
    }
    if(part==1||part==2){
        vec3 pivot=vec3(0,.817,-.319185);
        p=pivot+turn(board.row[12],p-pivot);
        normal=turn(board.row[12],normal);
    }
    p=turn(board.row[8],p);p.y+=board.row[9].x;
    normal=turn(board.row[8],normal);
    world=vec4(p,position.y+.057*sin(9.*position.z+3.*position.x));paint=color;
    ray=p-cam.eyes[gl_ViewIndex].origin.xyz;
    gl_Position=projectPoint(p);
}
