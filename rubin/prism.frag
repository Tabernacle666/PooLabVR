#version 450
#extension GL_EXT_multiview : require
layout(std430,binding=0) readonly buffer Display { vec4 row[20]; } board;
layout(binding=1) uniform sampler2DArray scene;
layout(location=0) out vec4 pixel;

// Sample the active rectangle only. At 70/85% its surroundings are undefined.
vec3 readEye(vec2 p,vec2 size,vec2 texel){
    return textureLod(scene,vec3(clamp(p,vec2(.5),size-.5)*texel,float(gl_ViewIndex)),0.).rgb;
}
void main(){
    vec2 size=board.row[10].xy;
    vec2 texel=1./vec2(textureSize(scene,0).xy);
    int count=int(board.row[10].z);
    vec2 p=gl_FragCoord.xy;
    vec2 radial=p/size-.5;
    float drive=board.row[10].w;
    float rush=drive*drive*(.28+.72*smoothstep(0.,.3,board.row[6].w));
    float edge=smoothstep(.12,.67,length(radial));
    vec3 center=readEye(p,size,texel);
    vec3 bloom=vec3(0.),trail=vec3(0.);
    // Golden-angle disc with a radial tail. More taps resolve the luminous
    // arches and the twin exhausts without increasing the size of the halo.
    vec2 axis=vec2(1.,0.);
    mat2 spin=mat2(-.737369,.67549,-.67549,-.737369);
    for(int i=0;i<count;++i){
        float r=(float(i)+.5)/float(count);
        vec2 offset=axis*(1.5+size.y*.011*r*r);
        vec3 c=readEye(p+offset-radial*(r*size.y*.037*edge*rush),size,texel);
        float l=dot(c,vec3(.25,.6,.15));
        bloom+=c*smoothstep(.40,.93,l);
        trail+=c;
        axis=spin*axis;
    }
    float inv=1./float(count);
    vec3 grade=mix(center,trail*inv,.38*edge*rush)+.54*bloom*inv;
    // Soft shoulder and a small lift of chroma in the shadows.
    grade*=1.08-.18*edge*edge;
    grade=mix(vec3(dot(grade,vec3(.25,.6,.15))),grade,1.09);
    grade=max(grade,vec3(0.));
    pixel=vec4(grade/(1.+.23*grade*grade),1.);
}
