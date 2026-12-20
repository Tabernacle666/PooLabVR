#version 450
#extension GL_EXT_multiview : require
layout(location=0) in vec3 pos;
layout(location=1) in vec3 normal;
layout(location=2) in vec4 albedo;
layout(location=3) in vec4 transform;
layout(location=4) in uint tag;
layout(location=5) in vec3 pose;
layout(push_constant) uniform Camera {
    vec4 origin; // xyz and half IPD in world units
    vec4 right;
    vec4 up;
    vec4 forward; // xyz and near plane
} cam;
layout(location=0) out vec3 color;
void main(){
    float sy=sin(transform.w), cy=cos(transform.w);
    float sp=sin(pose.y), cp=cos(pose.y), sr=sin(pose.z), cr=cos(pose.z);
    mat3 rot=mat3(cr*cy-sr*sp*sy, sr*cy+cr*sp*sy, -cp*sy,
                  -sr*cp, cr*cp, sp,
                  cr*sy+sr*sp*cy, sr*sy-cr*sp*cy, cp*cy);
    vec3 scale=vec3(transform.z);
    if ((tag & 0x80000000u)!=0u)
        scale.xy*=vec2((tag>>8)&2047u,(tag>>19)&2047u)/2047.;
    vec3 p=vec3(transform.x,pose.x,transform.y)-cam.origin.xyz+rot*(pos*scale);
    float z=dot(cam.forward.xyz,p);
    float offset=gl_ViewIndex==0 ? -cam.origin.w : cam.origin.w;
    gl_Position=vec4(dot(cam.right.xyz,p)-offset,-dot(cam.up.xyz,p),cam.forward.w,z);
    vec3 n=rot*(normal/max(scale,vec3(1e-7)));
    n*=inversesqrt(max(dot(n,n),1e-10));
    vec3 base=albedo.rgb;
    if ((tag&255u)==1u) base=mix(base,vec3(.02,.68,.9),.48);
    if ((tag&255u)==2u) base=mix(base,vec3(1,.08,.02),.55);
    color=base*(.32+.68*max(dot(n,normalize(vec3(.45,.83,.25))),0.));
}
