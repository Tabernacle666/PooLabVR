#version 450
layout(location=0) in vec3 world;
layout(location=1) in vec3 n;
layout(location=2) in vec4 tint;
layout(location=3) in vec3 glow;
layout(location=0) out vec4 outColor;
layout(constant_id=0) const uint night=0;
layout(set=0, binding=0) uniform sampler2DArray surfaceAtlas;
void main(){
    if(tint.a<0.0){
        float ground=float(textureSize(surfaceAtlas,0).z-1);
        vec3 color=texture(surfaceAtlas,vec3(world.xz*0.25,ground)).rgb;
        // Break up the four-metre repeat at the scale of the landscape.
        float variation=sin(world.x*.024+world.z*.018)*sin(world.z*.031-world.x*.013);
        color*=1.0+.17*variation;
        outColor=vec4(color*(night!=0u?vec3(.055,.075,.12):vec3(1.0)),1.0);
    }else{
        float light=0.40+0.60*max(dot(normalize(n),normalize(vec3(0.4,0.8,-0.5))),0.0);
        outColor=vec4(tint.rgb*light+glow,tint.a);
    }
}
