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
        case 67:return 0x01484948u; // asphalt
        case 68:return 0x01AEA99Eu; // sidewalk
        case 69:return 0x01949088u; // curb
        case 70:return 0x01898175u; // shoulder aggregate
        case 71:return 0x0180674Bu; // soil
        case 72:return 0x00697945u; // rooted verge
        case 73:return 0x01EDC135u;
        case 74:return 0x01E7E6D7u;
        case 75:return 0x01B71B22u; // Stop
        case 76:return 0x01005738u; // Route
        case 77:return 0x01F1F0E7u; // Retroreflective sign ink
        case 78:return 0x01989F9Au; // Galvanized steel
        case 79:return 0x01004385u; // Autoroute
        case 80:return 0x01706B65u; // Blasted bedrock
        case 81:return 0x01263942u; // storefront glass
        case 82:return 0x013C4145u; // shingles
        case 83:return 0x01915D4Bu; // brick
        case 84:return 0x01B69A66u; // window
        case 85:return 0x01FFC271u; // sodium
        case 86:return 0x01EFF4DBu; // fluorescent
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
    // A positive marine depth can accompany sand or mud below the water.
    if(coast<=100.f)return tint;
    const float depth=coast-100.f;
    return tint*lerp(float3(1.05f,2.20f,1.85f),float3(.68f,.76f,.92f),smoothstep(0.f,1500.f,depth));
}
bool EarthBarren(float biome){
    const uint kind=EarthPaint(biome)>>24;
    return kind!=Earth_Herbe&&kind!=Earth_Eau;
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
    [branch]if(round(biome)==80.f){
        // Oblique bands, joint faces and narrow vertical drill streaks.
        const float2 m=uv*2.1f;
        const float rockBlock=EarthPigment(m*float2(.51f,1.12f));
        const float rockLine=m.y*.78f-.19f*m.x+.26f*EarthPigment(.16f*m);
        const float seam=1.f-smoothstep(.012f,.057f,abs(frac(rockLine)-.5f));
        const float drill=1.f-smoothstep(.01f,.043f,abs(frac(m.x*.93f+.018f*m.y)-.5f));
        rough=.83f;
        return lerp(float3(.074f,.072f,.070f),float3(.29f,.253f,.218f),rockBlock)*
            (1.f-.43f*seam-.21f*drill);
    }
    if(biome>=74.5f&&biome<86.5f){
        rough=round(biome)==78.f?.55f:.88f;
        return EarthTint(EarthPaint(biome));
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
    if(round(biome)==23.f)rough=.60f;
    if(round(biome)==25.f)rough=.79f;
    if(kind==Earth_BoueAmusante)rough=.67f;
    if(kind==Earth_BoueFatale)rough=.29f;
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

