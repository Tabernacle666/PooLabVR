#ifndef OASIS_EARTH_SOIL_HLSLI
#define OASIS_EARTH_SOIL_HLSLI
bool EarthBarren(float biome){
    const uint b=(uint)round(biome);
    return b==14u||b==16u||b==19u||b==20u||b==21u||b==22u||b==23u||b==26u||b==27u;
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
float3 EarthBarrenColor(float biome,float2 uv,out float rough){
    rough=.97f;
    if(round(biome)==27.f){
        float flakes=EarthPigment(uv*8.f),soot=EarthPigment(uv*3.1f);
        return lerp(float3(.029,.025,.022),float3(.46,.44,.41),saturate(.93*flakes+.46*soot-.21));
    }
    if(round(biome)==26.f){
        // EarthMatter::MarshWeight, in metres. Both native and deformed
        // triangles see one continuous field, including reflected hits.
        const float2 p=uv*2.1f;
        const float broad=EarthPigment(p/105.f),detail=EarthPigment(p/32.f);
        const float wet=smoothstep(.52f,.60f,.68f*broad+.32f*detail);
        rough=lerp(.76f,.25f,wet);
        return lerp(float3(.184f,.092f,.043f),float3(.048f,.039f,.022f),wet)
            *lerp(.80f,1.20f,detail);
    }
    // Gravel, earth and apron use their material ID and filtered grain.
    // Keep the historical yard encoding independent of the road atlas.
    const uint id=(uint)round(biome);
    if(id==19u||id==21u||id==23u){
        rough=id==23u?.83f:id==19u?.79f:.9f;
        const float3 tint=id==19u?float3(.32f,.302f,.267f):
            id==21u?float3(.235f,.131f,.067f):float3(.082f,.086f,.09f);
        return tint*lerp(.79f,1.17f,EarthPigment(uv*.61f));
    }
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
#endif
