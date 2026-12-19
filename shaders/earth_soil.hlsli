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
bool EarthBarren(float biome){
    const uint b=(uint)round(biome);
    return b==14u||b==16u||b==20u||b==22u||b==26u;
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
    const bool snow=round(biome)==16.f||round(biome)==22.f;
    const float pigment=.7f*EarthPigment(uv*.028f)+.3f*EarthPigment(uv*.17f);
    const float3 color=snow?float3(.54f,.64f,.76f):float3(.53f,.32f,.15f);
    return color*lerp(.81f,1.19f,pigment);
}
// Shared macro colour for native planetary terrain; applies both camera and ray hits.
float3 EarthSoilColor(float3 base,float biome,float footprint){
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
    // At cell resolution, show the same cover on native and cut triangles.
    // EarthMatter::Recipe gives dry soil to 10/12 and rooted cover to the
    // other non-barren land biomes. Sand, snow and island mud bypass this path.
    const float cellWeight=1.f-smoothstep(.05f,.10f,footprint);
    if(b>=1u&&b<=14u&&b!=13u){
        const float3 cover=(b==10u||b==12u)?float3(.26f,.16f,.09f):float3(.13f,.33f,.095f);
        c=lerp(c,cover,cellWeight);
    }
    const float luma=dot(base,float3(.299f,.587f,.114f));
    const float detail=clamp(2.f*luma,.65f,1.35f);
    // Keep scan contrast in dark texels that all hit the macro lower clamp.
    return c*lerp(detail,.45f+min(2.f*luma,.90f),cellWeight);
}
#endif
