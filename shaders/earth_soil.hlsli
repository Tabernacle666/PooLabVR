#ifndef OASIS_EARTH_SOIL_HLSLI
#define OASIS_EARTH_SOIL_HLSLI
// Upper byte is the surface recipe, lower 24 bits are sRGB.
static const uint Earth_Herbe=0u,Earth_Mousse=0u,Earth_Terre=1u,Earth_Outcrop=1u,Earth_Sable=2u,
    Earth_Neige=3u,Earth_Eau=4u,Earth_BoueAmusante=5u,Earth_BoueFatale=6u;
uint EarthPaint(float biome){
    switch((uint)round(biome)){
#define BIOME(id,rgb,bed) case id+1: return (Earth_##bed<<24)|rgb;
#include "../src/core/EarthBiomes.inc"
#undef BIOME
#define COVER(id,name,rgb,bed) case id+26: return (Earth_##bed<<24)|rgb;
#include "../src/core/EarthCover.inc"
#undef COVER
        case 19:return 0x019E988Du; // gravel
        case 20:return 0x02E3AD65u;
        case 21:return 0x018B6E50u; // exposed earth
        case 22:return 0x03C8D7E9u;
        case 23:return 0x02CBAA78u; // packed strand
        case 24:return 0x018A8379u; // scree
        case 25:return 0x01696865u; // exposed rock
        case 26:return 0x05724F35u; // Montreal
        case 60:return 0x01484948u; // asphalt
        case 61:return 0x01AEA99Eu; // sidewalk
        case 62:return 0x01949088u; // curb
        case 63:return 0x01898175u; // shoulder aggregate
        case 64:return 0x0180674Bu; // soil
        case 65:return 0x00697945u; // rooted verge
        case 66:return 0x042598BDu; // pool over blue vinyl
        case 67:return 0x04375B63u; // shallow runoff over soil
        case 68:return 0x01E6B335u; // centre stripe
        case 70:return 0x015E5A54u; // wood ash
        case 69:return 0x01EBEBE6u; // edge stripe
        default:return 0x00659B56u;
    }
}
float3 EarthTint(uint paint){
    const float3 c=float3((paint>>16)&255u,(paint>>8)&255u,paint&255u)/255.f;
    return round(255.f*c*(c*(.305306011f*c+.682171111f)+.012522878f))/255.f;
}
float3 EarthWaterTint(float biome,float coast){
    const uint paint=EarthPaint(biome);
    const float3 tint=(paint>>24)==Earth_Eau?EarthTint(paint):float3(.009f,.025f,.038f);
    // Regional lake banks carry signed metres, marine depths start at 100.
    if(coast>=0.f&&coast<=40.f)
        return lerp(float3(.052f,.058f,.039f),float3(.004f,.013f,.020f),smoothstep(0.f,9.f,coast));
    if(round(biome)!=1.f||coast<=100.f)return tint;
    const float depth=coast-100.f;
    return tint*lerp(float3(1.05f,2.20f,1.85f),float3(.68f,.76f,.92f),smoothstep(0.f,1500.f,depth));
}
bool EarthBarren(float biome){
    const uint kind=EarthPaint(biome)>>24;
    return kind!=Earth_Eau;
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
    const uint paint=EarthPaint(biome);
    const uint kind=paint>>24;
    if(round(biome)==60.f)rough=.82f;
    if(round(biome)==61.f)rough=.89f;
    if(round(biome)==62.f)rough=.77f;
    if(round(biome)==23.f)rough=.60f;
    if(round(biome)==25.f)rough=.79f;
    if(kind==Earth_BoueAmusante)rough=.67f;
    if(kind==Earth_BoueFatale){
        // Ochre banks and damp clay share the same metre-locked pigment
        // in primary and reflected hits. Even wet soil retains a broad lobe.
        const float clay=EarthPigment(uv*.71f+11.3f);
        const float wet=smoothstep(.24f,.79f,.64f*clay+.36f*EarthPigment(uv*.14f));
        rough=lerp(.77f,.51f,wet);
        return EarthTint(paint)*lerp(float3(1.47f,1.17f,.91f),float3(.64f,.56f,.51f),wet);
    }
    const float pigment=.7f*EarthPigment(uv*.028f)+.3f*EarthPigment(uv*.17f);
    return EarthTint(paint)*lerp(.81f,1.19f,pigment);
}
// Only the scan contrast changes with pixel size, never the biome tint.
float3 EarthSoilColor(float3 base,float biome,float footprint){
    const float cellWeight=1.f-smoothstep(.05f,.10f,footprint);
    const float luma=dot(base,float3(.299f,.587f,.114f));
    const float detail=clamp(2.f*luma,.65f,1.35f);
    float3 tint=EarthTint(EarthPaint(biome));
    const int cover=int(round(biome))-26;
    if((cover>=1&&cover<=13)||cover==21||cover==22)tint=lerp(tint,float3(.41,.29,.14),faunaFlight.w);
    return tint*lerp(detail,.45f+min(2.f*luma,.90f),cellWeight);
}
#endif
