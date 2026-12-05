#version 450
layout(location=0) in vec3 world;
layout(location=1) in vec3 n;
layout(location=2) in vec4 tint;
layout(location=3) in vec3 glow;
layout(location=0) out vec4 outColor;
layout(constant_id=0) const uint night=0;
float grid(vec2 p,float stepSize){
    vec2 footprint=max(fwidth(p),vec2(0.0001));
    vec2 d=abs(fract(p/stepSize+0.5)-0.5)*stepSize;
    vec2 line=1.0-smoothstep(footprint*0.35,footprint*1.25,d);
    line*=1.0-smoothstep(vec2(stepSize*0.15),vec2(stepSize*0.5),footprint);
    return max(line.x,line.y);
}
void main(){
    if(tint.a<0.0){
        vec3 color=tint.rgb;
        color=mix(color,vec3(0.27,0.30,0.27),grid(world.xz,1.0)*0.55);
        color=mix(color,vec3(0.38,0.40,0.38),grid(world.xz,10.0)*0.75);
        color=mix(color,vec3(0.42,0.44,0.42),grid(world.xz,100.0)*0.8);
        outColor=vec4(color*(night!=0u?vec3(.055,.075,.12):vec3(1.0)),1.0);
    }else{
        float light=0.40+0.60*max(dot(normalize(n),normalize(vec3(0.4,0.8,-0.5))),0.0);
        outColor=vec4(tint.rgb*light+glow,tint.a);
    }
}
