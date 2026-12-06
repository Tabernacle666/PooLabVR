#version 450
layout(location=0) in vec3 localPosition;
layout(location=0) out vec4 outColor;
void main(){
    vec2 cell=floor(localPosition.xz*260.0);
    float grain=fract(sin(dot(cell,vec2(12.9898,78.233)))*43758.5453);
    vec3 matrix=mix(vec3(0.025,0.040,0.034),vec3(0.09,0.18,0.125),grain);
    outColor=vec4(matrix,1);
}
