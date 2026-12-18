#ifndef OASIS_EARTH_SOIL_HLSLI
#define OASIS_EARTH_SOIL_HLSLI
bool EarthBarren(float biome){
    const uint b=(uint)round(biome);
    return b==14u||b==16u||b==20u||b==22u;
}
// Broad, continuous pigment. Use low-frequency world UVs rather than
// magnifying the photograph of grass or hashing individual far-world pixels.
float EarthPigmentCorner(int2 p){
    uint h=asuint(p.x)*0x9e3779b9u^asuint(p.y)*0x85ebca6bu;
    h^=h>>16u;h*=0x7feb352du;h^=h>>15u;h*=0x846ca68bu;h^=h>>16u;
    return float(h&65535u)/65535.f;
}
float EarthPigment(float2 p){
    int2 k=int2(floor(p));float2 t=frac(p);t=t*t*(3.f-2.f*t);
    return lerp(lerp(EarthPigmentCorner(k),EarthPigmentCorner(k+int2(1,0)),t.x),
                lerp(EarthPigmentCorner(k+int2(0,1)),EarthPigmentCorner(k+1),t.x),t.y);
}
float EarthPeriodicPigment(float2 p,int mask){
    const int2 k=int2(floor(p));float2 t=frac(p);t=t*t*(3.f-2.f*t);
    return lerp(lerp(EarthPigmentCorner(k&mask),EarthPigmentCorner((k+int2(1,0))&mask),t.x),
                lerp(EarthPigmentCorner((k+int2(0,1))&mask),EarthPigmentCorner((k+1)&mask),t.x),t.y);
}
float3 EarthBarrenColor(float biome,float2 uv){
    const bool snow=round(biome)==16.f||round(biome)==22.f;
    const float pigment=.7f*EarthPigment(uv*.028f)+.3f*EarthPigment(uv*.17f);
    const float3 color=snow?float3(.54f,.64f,.76f):float3(.53f,.32f,.15f);
    return color*lerp(.81f,1.19f,pigment);
}
// Shared macro colour for native planetary terrain; applies both camera and ray hits.
float3 EarthSoilColor(float3 base,float biome){
        const uint b=(uint)clamp(round(biome)-1.f,0.f,24.f);
        float3 c=float3(.33f,.39f,.20f);
        if(b==1u)c=float3(.055f,.24f,.075f);
        else if(b==2u||b==3u)c=float3(.18f,.34f,.10f);
        else if(b==4u||b==5u||b==17u)c=float3(.13f,.33f,.095f);
        else if(b==6u)c=float3(.10f,.23f,.095f);
        else if(b==7u||b==8u)c=float3(.43f,.43f,.20f);
        else if(b==9u||b==14u)c=float3(.13f,.37f,.19f);
        else if(b==10u||b==11u)c=float3(.35f,.35f,.27f);
        else if(b==12u)c=float3(.35f,.34f,.14f);
        else if(b==13u||b==19u)c=float3(.67f,.45f,.24f);
        else if(b==18u)c=float3(.34f,.32f,.28f);
        else if(b==20u)c=float3(.26f,.16f,.09f);
        else if(b==21u)c=float3(.84f,.88f,.93f);
        else if(b==22u)c=float3(.10f,.105f,.11f);
        else if(b==23u)c=float3(.94f,.66f,.045f);
        else if(b==24u)c=float3(.92f,.92f,.90f);
        else if(b==15u)c=float3(.84f,.88f,.93f);
        else if(b==0u||b==16u)c=float3(.015f,.04f,.06f);
        const float detail=clamp(dot(base,float3(.299f,.587f,.114f))*2.f,.65f,1.35f);
    return c*detail;
}
float2 MontrealRoadUV(float2 soilUv){
    return (soilUv*2.1f-float2(-30000.f,-16000.f))/float2(50000.f,42000.f);
}
float3 MontrealRoadColor(float3 grass,float mask,float2 uv){
    // One existing material sample; the line's material is an artistic
    // surface class, not an extra instance or a road collision mesh.
    if(mask<=0.f)return grass;
    const float h=frac(sin(dot(floor(uv*32.f),float2(127.1f,311.7f)))*43758.5453f);
    const float3 street=h<.10f?float3(.36f,.22f,.115f):h<.17f?float3(.56f,.40f,.24f):float3(.10f,.10f,.095f);
    return lerp(grass,street,saturate(mask));
}
#endif
