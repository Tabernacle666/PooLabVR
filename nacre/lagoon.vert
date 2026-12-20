#version 450
#extension GL_EXT_multiview : require
#extension GL_GOOGLE_include_directive : require
#include "../vulkan/view.glsl"
layout(location=0) out vec3 ray;
layout(location=1) out vec3 normal;
layout(location=2) out vec4 world;
layout(location=3) flat out vec4 paint;
float rut(ivec2 p){
    if(any(lessThan(p,ivec2(0)))||any(greaterThanEqual(p,ivec2(512))))return 0.;
    int i=p.y*512+p.x;
    int word=int(board.pixels[1080*252+i/4]);
    return float(bitfieldExtract(word,(i&3)*8,8))*.001;
}
float coarse(ivec2 p){
    ivec2 a=clamp(p,ivec2(0),ivec2(255));
    int i=a.y*256+a.x;
    return float(bitfieldExtract(int(board.pixels[1080*252+65536+i/4]),(i&3)*8,8))*.001;
}
void main(){
    Eye e=cam.eyes[gl_ViewIndex];
    if(gl_InstanceIndex==0){
        vec2 corner=vec2((gl_VertexIndex<<1)&2,gl_VertexIndex&2)*2.-1.;
        gl_Position=vec4(corner,.000001,1.);
        ray=e.forward.xyz+(corner.x-e.x.w)*e.x.xyz/dot(e.x.xyz,e.x.xyz)
            +(corner.y-e.y.w)*e.y.xyz/dot(e.y.xyz,e.y.xyz);
        normal=vec3(0,1,0);world=vec4(0);paint=vec4(-2);return;
    }
    ivec2 k=ivec2(gl_VertexIndex%385,gl_VertexIndex/385)-192;
    vec2 d=max(vec2(abs(k))-179.,0.)/13.;
    vec2 outer=max(vec2(abs(k))-124.,0.)/55.;
    vec2 cells=vec2(k)+sign(vec2(k))*(outer*outer*285.+d*d*d*d*8000.);
    vec2 xz=cells*.04+board.row[4].xy;
    ivec2 at=k+ivec2(board.row[4].zw);
    float ring=float(max(abs(k.x),abs(k.y)));
    float track=0.;
    vec2 slope=vec2(0.);
    if(ring<=124.){
        track=rut(at);
        slope=vec2(rut(at+ivec2(1,0))-rut(at-ivec2(1,0)),
                   rut(at+ivec2(0,1))-rut(at-ivec2(0,1)))*12.5;
    }
    if(ring>108.&&ring<178.){
        vec2 q=(cells+board.row[4].zw-1.5)*.25+64.;
        ivec2 a=ivec2(floor(q));
        vec2 f=fract(q);
        float h00=coarse(a),h10=coarse(a+ivec2(1,0)),h01=coarse(a+ivec2(0,1)),h11=coarse(a+1);
        float h=mix(mix(h00,h10,f.x),mix(h01,h11,f.x),f.y);
        float fade=1.-smoothstep(158.,178.,ring);
        float blend=smoothstep(108.,124.,ring);
        track=mix(track,h*fade,blend);
        slope=mix(slope,vec2(mix(h10-h00,h11-h01,f.y),mix(h01-h00,h11-h10,f.x))*6.25*fade,blend);
    }
    vec2 p=xz+board.row[10].xy;
    vec3 phase=vec3(dot(p,vec2(19,39)),dot(p,vec2(-51,11)),dot(p,vec2(73,-84)))*.09817477
               +board.row[5].x*vec3(1.,-1.3,1.8);
    vec3 heights=vec3(.021,.014,.005);
    float fade=smoothstep(.85,2.7,length(xz));
    float waves=board.row[5].y*fade;
    float h=dot(sin(phase),heights)*waves;
    vec3 deriv=cos(phase)*heights*.09817477;
    slope=slope*board.row[6].z+waves*vec2(dot(deriv,vec3(19,-51,73)),dot(deriv,vec3(39,11,-84)));
    world=vec4(xz.x,h+track*board.row[6].z,xz.y,track);
    normal=normalize(vec3(-slope.x,1.,-slope.y));
    ray=world.xyz-e.origin.xyz;
    paint=vec4(-1);
    gl_Position=projectPoint(world.xyz);
}
