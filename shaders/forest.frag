#version 460
#extension GL_GOOGLE_include_directive : require
#include "forest_io.glsl"
layout(location=0) in vec3 nrm;
layout(location=1) in vec2 uv;
layout(location=2) flat in uint material;
layout(location=0) out vec4 outColor;
void main(){
    Geometry geo=geos[material];
    vec4 texel=texture(forestTexture,vec3(uv,float(material)))*geo.color;
    if(geo.alphaMask!=0u&&texel.a<geo.alphaCutoff)discard;
    vec3 normal=normalize(nrm);
    if(!gl_FrontFacing&&geo.b.w!=0u)normal=-normal;
    float diffuse=max(dot(normal,normalize(vec3(.4,.8,-.5))),0.0);
    outColor=vec4(texel.rgb*(.4+.6*diffuse),1);
}
