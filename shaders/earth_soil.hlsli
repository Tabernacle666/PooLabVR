#ifndef OASIS_EARTH_SOIL_HLSLI
#define OASIS_EARTH_SOIL_HLSLI
// Reproject the fragment, not the three corners. Mapping 3 holds the planet
// centre, cos(latitude), sin/cos(longitude) and sin(latitude) of the ENU frame.
struct EarthMapSample {
    float weight;
    float wet;
    float3 land;
    float3 up;
};
EarthMapSample EarthMap(Surface s,float3 world,float footprint,float3 dx,float3 dy){
    EarthMapSample m=(EarthMapSample)0;
    // Crossfade when a native support interval fits inside a pixel. No
    // camera height, triangle size or distance participates in the UV.
    m.weight=smoothstep(50.f,100.f,footprint);
    if(m.weight<=0.f||s.emissive==0xffffffffu){m.weight=0.f;return m;}
    const float4 origin=s.mapping[3].offsetScale;
    const float4 basis=s.mapping[3].rotationSet;
    const float3 p=world-origin.xyz;
    m.up=normalize(p);
    const float3 pole=float3(0.f,basis.z,origin.w);
    const float along=p.y*origin.w-p.z*basis.z;
    const float2 equator=float2(along*basis.y-p.x*basis.x,along*basis.x+p.x*basis.y);
    const float radius=length(equator);
    const float lon=radius>0.f?atan2(equator.y,equator.x):0.f;
    const float lat=atan2(dot(p,pole),radius);
    const float2 uv=float2(.5f+lon*.15915494309f,.5f-lat*.31830988618f);
    // Analytic gradients stay local across +/-180 degrees. At the pole,
    // a pixel spans the axis and has no unique east direction.
    const float3 east=cross(p,pole)/max(radius,1.f);
    const float3 north=cross(east,m.up);
    const float3 du=east*(.15915494309f/max(radius,footprint));
    const float3 dv=north*(-.31830988618f/length(p));
    const float2 gx=float2(dot(du,dx),dot(dv,dx)),gy=float2(dot(du,dy),dot(dv,dy));
    Texture2D<float4> map=ResourceDescriptorHeap[NonUniformResourceIndex(s.emissive)];
    SamplerState filtering=SamplerDescriptorHeap[NonUniformResourceIndex((uint)basis.w)];
    const float4 rgba=map.SampleGrad(filtering,uv,gx,gy);
    m.land=rgba.rgb/max(rgba.a,1.f/255.f);
    m.wet=1.f-rgba.a;
    return m;
}
// Upper byte is the surface recipe, lower 24 bits are sRGB.
static const uint Earth_Herbe=0u,Earth_Mousse=0u,Earth_Terre=1u,Earth_Sable=2u,
    Earth_Neige=3u,Earth_Eau=4u,Earth_BoueAmusante=5u,Earth_BoueFatale=6u;
uint EarthPaint(float biome){
    switch((uint)round(biome)){
#define BIOME(id,rgb,bed) case id+1: return (Earth_##bed<<24)|rgb;
#include "../src/core/EarthBiomes.inc"
#undef BIOME
        case 19:return 0x019E988Du; // gravel
        case 20:return 0x02E3AD65u;
        case 21:return 0x018B6E50u; // exposed earth
        case 22:return 0x03C8D7E9u;
        case 26:return 0x05724F35u; // Montreal
        default:return 0x00659B56u;
    }
}
float3 EarthTint(uint paint){
    const float3 c=float3((paint>>16)&255u,(paint>>8)&255u,paint&255u)/255.f;
    return round(255.f*c*(c*(.305306011f*c+.682171111f)+.012522878f))/255.f;
}
float3 EarthWaterTint(float biome){
    const uint paint=EarthPaint(biome);
    return (paint>>24)==Earth_Eau?EarthTint(paint):float3(.009f,.025f,.038f);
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
    return EarthTint(EarthPaint(biome))*lerp(detail,.45f+min(2.f*luma,.90f),cellWeight);
}
#endif
