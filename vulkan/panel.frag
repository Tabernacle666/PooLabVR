#version 450
layout(location=0) in vec2 uv;
layout(location=0) out vec4 pixel;
layout(std430,binding=0) readonly buffer Display { vec4 row[16]; uint pixels[]; } board;
void main(){
    uvec2 p=uvec2(clamp(uv,vec2(0.),vec2(799.,239.)));
    uint c=board.pixels[p.y*800u+p.x];
    vec3 rgb=vec3((c>>16)&255u,(c>>8)&255u,c&255u)/255.;
    pixel=vec4(pow(rgb,vec3(2.1)),c==0x061721u?.88:1.);
}
