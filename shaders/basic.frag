#version 450
layout(location=0) in vec3 world;
layout(location=1) in vec3 n;
layout(location=2) in vec4 tint;
layout(location=3) in vec3 glow;
layout(location=4) in vec2 uv;
layout(location=5) flat in int layer;
layout(location=0) out vec4 outColor;
layout(constant_id=0) const uint night=0;
layout(set=0,binding=0) uniform sampler2DArray surfaceAtlas;
void main(){
    if(tint.a<0.0){
        vec3 soil=texture(surfaceAtlas,vec3(world.xz*.25,float(layer))).rgb;
        outColor=vec4(soil*(night!=0u?vec3(.055,.075,.12):vec3(1.0)),1.0);
        return;
    }
    vec4 surface=tint;
    if(layer>=0)surface*=texture(surfaceAtlas,vec3(uv,float(layer)));
    float light=.40+.60*max(dot(normalize(n),normalize(vec3(.4,.8,-.5))),0.0);
    outColor=vec4(surface.rgb*light+glow,surface.a);
}
