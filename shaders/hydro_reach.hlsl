// Same late stereo transform as the Lean vectors, with a local double
// origin and reversed depth. The far side is visible through the void.
cbuffer Views : register(b0) {
    row_major float4x4 vp[4];
    float4 eye[4];
    float4 radial[4];
};
cbuffer Draw : register(b1) { uint resourceIndex, vertexCount, wetCount; };
struct Fragment {
    float4 clip : SV_Position;
    float3 local : TEXCOORD0;
    nointerpolation float3 up : TEXCOORD1;
    nointerpolation uint wet : TEXCOORD2;
};
Fragment HydroVertex(uint corner:SV_VertexID,uint face:SV_InstanceID,uint view:SV_ViewID) {
    StructuredBuffer<uint4> mesh=ResourceDescriptorHeap[resourceIndex];
    uint index=mesh[vertexCount+face][corner];
    Fragment o;
    o.local=asfloat(mesh[index].xyz);
    o.clip=mul(float4(o.local-eye[view].xyz,1.),vp[view]);
    o.up=radial[view].xyz;
    o.wet=face<wetCount?1u:0u;
    return o;
}
float4 HydroPixel(Fragment f):SV_Target {
    float3 n=normalize(cross(ddx(f.local),ddy(f.local)));
    if(dot(n,f.up)<0.)n=-n;
    float level=saturate(dot(n,f.up));
    // Identical analytical lighting in both views. No terrain noise,
    // vegetation, invented current or additional geometry in the gaps.
    float light=.32+.68*saturate(dot(n,normalize(float3(-.6,1.,.35))));
    float3 rock=lerp(float3(.30,.235,.19),float3(.19,.27,.115),level*level);
    float3 water=lerp(float3(.79,.95,.99),float3(.013,.31,.43),level*level*level*level);
    return float4((f.wet!=0?water:rock)*light,1.);
}
