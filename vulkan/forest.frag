#version 450
layout(location=0) in vec4 pigment;
layout(location=1) in vec3 world;
layout(location=2) in vec3 surface;
layout(location=3) in vec3 toEye;
layout(location=4) flat in uint tint;
layout(location=0) out vec4 pixel;
layout(std430,binding=0) readonly buffer Display { vec4 row[20]; uint pixels[]; } board;
void main(){
    vec3 n=normalize(surface);
    float t=board.row[0].y;
    float rim=1.-abs(dot(n,normalize(toEye)));
    float vein=pow(.5+.5*cos(world.y*20.+7.*world.x),12.);
    float pulse=.5+.5*sin(world.x*.65+t*1.32+world.z*.28);
    vec3 c=mix(vec3(.012,.105,.079),vec3(.018,.72,.38),abs(n.y));
    c+=rim*rim*vec3(.06,.52,.56)+pulse*vec3(.93,.64,.13)*(.23+.48*vein);
    c*=.4+.6*pigment.rgb;
    c=mix(vec3(.012,.062,.093),c,exp(.021*world.z));
    pixel=vec4(c*board.row[3].x,1.);
}
