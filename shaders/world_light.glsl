#ifndef OASIS_WORLD_LIGHT
#define OASIS_WORLD_LIGHT
const vec3 sunDirection=vec3(.39036,.78072,-.48795);
vec3 skyColor(vec2 light){
    return vec3(.001,.0016,.003)+light.x*vec3(.199,.3384,.487)+light.y*vec3(.008,.0144,.032);
}
vec3 worldAmbient(vec2 light){
    return vec3(.008,.010,.018)+light.x*vec3(.392,.390,.382)+light.y*vec3(.049,.074,.129);
}
vec3 poleLight(vec3 p,vec3 normal,vec4 lamp){
    if(lamp.w<=0.0)return vec3(0.0);
    vec3 offset=lamp.xyz-p;
    float squared=dot(offset,offset);
    if(squared>=144.0||offset.y<=0.0)return vec3(0.0);
    vec3 incoming=offset*inversesqrt(max(squared,.001));
    float cone=smoothstep(.37,.78,incoming.y);
    float end=1.0-smoothstep(90.0,144.0,squared);
    return vec3(1.0,.48,.14)*(lamp.w*cone*end*max(dot(normal,incoming),0.0)/(1.5+squared));
}
vec3 headlight(vec3 p,vec3 normal,vec4 origin,vec4 axis){
    if(origin.w<=0.0)return vec3(0.0);
    vec3 offset=origin.xyz-p;
    float squared=dot(offset,offset);
    if(squared>=axis.w*axis.w)return vec3(0.0);
    vec3 incoming=offset*inversesqrt(max(squared,.001));
    float cone=smoothstep(.87,.96,dot(-incoming,axis.xyz));
    float fade=1.0-smoothstep(axis.w*axis.w*.64,axis.w*axis.w,squared);
    return vec3(1.0,.60,.25)*origin.w*cone*fade*max(dot(normal,incoming),0.0)/(4.0+12.0*squared);
}
vec3 sceneFog(vec3 color,vec2 light,float distanceM){
    float haze=1.0-exp(-distanceM*mix(.0035,.0013,light.x));
    return mix(color,skyColor(light),haze);
}
#endif
