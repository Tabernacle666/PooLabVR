#version 450
#extension GL_GOOGLE_include_directive : require
#define ENGRAVING_ACCESS readonly
#include "basalt_engrave.glsl"

layout(push_constant) uniform Eye { mat4 vp; vec4 eyeTime; uvec4 flags; } view;
layout(location=0) out vec2 shape;
layout(location=1) flat out vec3 brush; // length in radii, heat or opacity, mode
const vec2 corners[6]=vec2[6](vec2(0,-1),vec2(1,-1),vec2(1,1),vec2(0,-1),vec2(1,1),vec2(0,1));

vec3 normalizedOr(vec3 v,vec3 fallback){
    float n=dot(v,v);
    return n>1e-10?v*inversesqrt(n):fallback;
}

void hidden(){
    gl_Position=vec4(2,2,2,1);
    shape=vec2(0);
    brush=vec3(0);
}

void main(){
    vec2 q=corners[gl_VertexIndex];
    uint mode=view.flags.x;
    vec3 position;
    if(mode==0u){
        Mark mark=engraving.marks[gl_InstanceIndex];
        if((mark.owner.y&view.flags.y)==0u||
           (mark.owner.y==2u&&engraving.yardSlots.x!=0u)||
           (mark.owner.y==4u&&engraving.yardSlots.y!=0u)){hidden();return;}
        vec3 a=mark.pose.xyz+turnY(mark.a.xyz,mark.pose.w);
        vec3 b=mark.pose.xyz+turnY(mark.b.xyz,mark.pose.w);
        vec3 n=turnY(mark.normal.xyz,mark.pose.w);
        if(dot(n,view.eyeTime.xyz-(a+b)*0.5)<=0.0){hidden();return;}
        vec3 delta=b-a;
        float span=length(delta);
        vec3 axis=normalizedOr(delta,normalizedOr(cross(vec3(0,1,0),n),vec3(1,0,0)));
        vec3 side=normalizedOr(cross(n,axis),vec3(0,1,0));
        float radius=0.0019;
        float along=mix(-radius,span+radius,q.x);
        position=a+axis*along+side*q.y*radius+n*0.0012;
        shape=vec2(along/radius,q.y);
        brush=vec3(span/radius,clamp(1.0-(view.eyeTime.w-mark.a.w)/0.55,0.0,1.0),0);
    }else if(mode==1u){
        if(uint(gl_InstanceIndex)>=min(engraving.cursors.y,SmokeCapacity)){hidden();return;}
        Puff cloud=engraving.smoke[gl_InstanceIndex];
        if((cloud.owner.x&view.flags.y)==0u){hidden();return;}
        vec4 puff=cloud.point;
        float age=view.eyeTime.w-puff.w;
        if(age<0.0||age>=0.38){hidden();return;}
        float life=age/0.38;
        float phase=float(gl_InstanceIndex)*2.4;
        vec3 center=puff.xyz+vec3(sin(phase)*life*0.008,age*0.12,cos(phase)*life*0.008);
        vec3 toward=normalizedOr(view.eyeTime.xyz-center,vec3(0,0,1));
        vec3 right=normalizedOr(cross(vec3(0,1,0),toward),vec3(1,0,0));
        vec3 up=cross(toward,right);
        shape=vec2(q.x*2.0-1.0,q.y);
        position=center+(shape.x*right+shape.y*up*1.5)*(0.004+0.009*life);
        brush=vec3(0,0.19*(1.0-life)*smoothstep(0.0,0.12,life),1);
    }else{
        if(engraving.beamStart.w==0.0){hidden();return;}
        vec3 a=engraving.beamStart.xyz,b=engraving.beamEnd.xyz;
        vec3 side=normalizedOr(cross(b-a,view.eyeTime.xyz-a),vec3(0,1,0));
        position=mix(a,b,q.x)+q.y*0.0009*side;
        shape=q;
        brush=vec3(0,0,2);
    }
    gl_Position=view.vp*vec4(position,1);
    gl_Position.y=-gl_Position.y;
}
