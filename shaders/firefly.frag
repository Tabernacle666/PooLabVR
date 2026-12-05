#version 450
layout(location=2) in vec4 tint;
layout(location=3) in vec3 quad;
layout(location=0) out vec4 outColor;
void main(){
    float r2=dot(quad.xy,quad.xy);
    float halo=max(exp(-7.0*r2)-exp(-7.0),0.0)*0.13;
    float core=exp(-180.0*r2);
    outColor=vec4(tint.rgb,clamp((halo+core)*tint.a,0.0,1.0));
}
