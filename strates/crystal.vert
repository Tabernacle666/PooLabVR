#version 450
#extension GL_EXT_multiview : require
#extension GL_GOOGLE_include_directive : require
#include "../vulkan/view.glsl"
layout(location=0) in vec3 pos;
layout(location=1) in vec3 n;
layout(location=0) out vec3 world;
layout(location=1) out vec3 normal;
layout(location=2) out vec2 uv;
layout(location=3) flat out vec3 stone;
layout(location=4) out vec3 ray;
void main(){
    int s=int(board.row[4].x),i=gl_InstanceIndex/(s*s),k=gl_InstanceIndex%(s*s);
    int base=272160+4*i;
    vec3 p=uintBitsToFloat(uvec3(board.pixels[base],board.pixels[base+1],board.pixels[base+2]));
    int pack=int(board.pixels[base+3]);
    int d=(pack>>3)&7;
    float side=float(pack>>6)*.001;
    vec3 a=vec3(0),b=a,c=a;
    a[(d/2+1)%3]=1.;b[(d/2+2)%3]=1.;c[d/2]=(d&1)==1?1.:-1.;
    uv=pos.xy;
    vec2 f=(uv+vec2(k%s,k/s))/float(s);
    world=p+side*(a*f.x+b*f.y+max(c,vec3(0)));
    normal=a*n.x+b*n.y+c*n.z;
    stone=vec3(float(pack&7),side/float(s),fract(dot(p,vec3(.7123,.211,.893))));
    ray=world-cam.eyes[gl_ViewIndex].origin.xyz;
    gl_Position=projectPoint(world);
}
