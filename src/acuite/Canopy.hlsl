// Full OASIS source triangles, instanced in the same coordinate frame as the ground.
cbuffer Camera : register(b0) {
    row_major float4x4 vp;
    row_major float4x4 inverseVP;
    float3 eye;
    float reach;
};
RaytracingAccelerationStructure stand : register(t0);
ByteAddressBuffer surface : register(t1);
struct Raster { float4 pos : SV_POSITION; float2 ndc : TEXCOORD; };
Raster canopyVS(uint i: SV_VertexID) {
    Raster o;
    o.ndc=float2(i==1?3:-1,i==2?3:-1);
    o.pos=float4(o.ndc,0,1);
    return o;
}
struct Result { float4 color: SV_Target; float depth: SV_Depth; };
Result canopyPS(Raster input){
    // Reversed Z. Use the far end of the ray to preserve precision in metre coordinates.
    float4 farPoint=mul(float4(input.ndc,0,1),inverseVP);
    RayDesc ray;
    ray.Origin=eye;
    ray.Direction=normalize(farPoint.xyz-eye*farPoint.w);
    ray.TMin=0;
    ray.TMax=reach;
    RayQuery<RAY_FLAG_FORCE_OPAQUE> hit;
    hit.TraceRayInline(stand,RAY_FLAG_NONE,255,ray);
    while(hit.Proceed()){}
    if(hit.CommittedStatus()!=COMMITTED_TRIANGLE_HIT) discard;
    uint key=surface.Load((hit.CommittedInstanceID()+hit.CommittedPrimitiveIndex())*4);
    float3 n=float3(key&1023,(key>>10)&1023,(key>>20)&1023)/511.5-1;
    n=normalize(mul((float3x3)hit.CommittedObjectToWorld3x4(),n));
    bool leaf=(key & (1u<<30))!=0;
    float light=dot(n,normalize(float3(-.65,.70,-.38)));
    float3 base=leaf?float3(.13,.30,.09):float3(.245,.12,.054);
    float4 p=mul(float4(eye+ray.Direction*hit.CommittedRayT(),1),vp);
    Result o;
    o.depth=p.z/p.w;
    o.color=float4(base*(.38+.74*(leaf?abs(light):saturate(light))),1);
    return o;
}
