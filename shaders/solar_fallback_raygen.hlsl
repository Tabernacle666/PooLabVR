// SER-02: same solar fallback query, optional native SER in SolarTraceReceiver.
#define OASIS_SOLAR_RAYGEN 1
#include "solar_samples.hlsl"
[shader("raygeneration")]
void SolarFallbackRayGen(){
    const uint2 pixel=DispatchRaysIndex().xy;
    const uint view=passIndex;
    if(view>=ViewCount||any(pixel>=uint2(Width,Height)))return;
    RWTexture2DArray<float4> output=ResourceDescriptorHeap[DomainResource(ResourceDomainLighting,LightingSolarVisibilityUAV)];
    const uint3 id=uint3(pixel,view);
    if(output[id].x>=0.f)return;
    Texture2DArray<float> depth=ResourceDescriptorHeap[DepthMS];
    SolarReceiver r=SolarReadReceiver(depth,pixel,view,OpticalNoSample);
    if(!r.valid){output[id]=0.f;return;}
    const uint sample=OpticalSampleIndex(float2(pixel)+.5f,view);
    r.value=SolarTraceReceiver(r,view,sample);
    output[id]=float4(r.depth,SolarEncodeNormal(r.n),r.value==0.f&&r.hit>0.f?-r.hit:r.value);
}
