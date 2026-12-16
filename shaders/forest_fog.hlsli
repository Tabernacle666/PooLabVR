#ifndef OASIS_FOREST_FOG
#define OASIS_FOREST_FOG
// Shared optical contract for native forest visibility and final composition.
// A conservative continuous core of the existing ecological height profile:
// at |height-fogAltitude| <= 2 m, vertical >= 1/(1+.30*4);
// the procedural horizontal field is >= .75 for contrast in [0,1].
// Beyond the historical local texture detail, this core follows the planet.
// Transmission is exactly zero at the end of the 8-bit optical interval.
static const float ForestFogOpaqueDepth=5.54517744f; // ln(256)
static const float ForestFogRadius=6371000.f;
float2 ForestFogSphereSpan(float height,float slope,float level){
    const float b=(ForestFogRadius+height)*slope;
    const float c=(height-level)*(2.f*ForestFogRadius+height+level);
    const float discriminant=b*b-c;
    if(discriminant<0.f)return float2(1.f,-1.f);
    const float root=sqrt(discriminant);
    // Stable quadratic roots: preserve metre-scale height near the surface.
    const float q=-b-(b>=0.f?root:-root);
    const float other=abs(q)>1.e-6f?c/q:-b;
    return float2(min(q,other),max(q,other));
}
float2 ForestFogCoreSpan(float4 air,float3 direction,float altitude){
    if(air.w<0.f)return 0.f;
    const float slope=clamp(dot(air.xyz,direction),-1.f,1.f);
    const float lower=max(0.f,altitude-2.f);
    const float2 outer=ForestFogSphereSpan(air.w,slope,altitude+2.f);
    float first=max(0.f,outer.x),last=outer.y;
    if(last<=first)return 0.f;
    const float2 inner=ForestFogSphereSpan(air.w,slope,lower);
    if(inner.y>inner.x&&inner.y>first){
        if(air.w<lower){
            // Do not use the far side of the planet as a camera occluder.
            const float2 ground=ForestFogSphereSpan(air.w,slope,0.f);
            if(ground.y>ground.x&&ground.x>=0.f&&ground.x<inner.y)return 0.f;
            first=max(first,inner.y);
        }else if(inner.x>=first){
            last=min(last,inner.x);
        }else if(inner.x<first&&inner.y>first){
            return 0.f;
        }
    }
    return last>first?float2(first,last):0.f;
}
float ForestFogCoreRate(float strength){
    return max(0.f,strength)*.064f*.75f/(1.f+.30f*4.f);
}
float ForestFogCoreDepth(float4 air,float3 direction,float altitude,float strength,float distance){
    const float2 span=ForestFogCoreSpan(air,direction,altitude);
    return ForestFogCoreRate(strength)*max(0.f,min(distance,span.y)-span.x);
}
float ForestFogTraceEnd(float4 air,float3 direction,float altitude,float strength,float rayEnd){
    if(strength<=0.f||dot(air.xyz,air.xyz)<=.5f)return rayEnd;
    const float rate=ForestFogCoreRate(strength);
    // A small optical guard keeps the trace conservative across stereo,
    // jitter and floating-point reconstruction of the final pixel.
    const float need=(ForestFogOpaqueDepth+.25f)/rate;
    if(need>=rayEnd)return rayEnd;
    const float2 span=ForestFogCoreSpan(air,direction,altitude);
    const float end=span.x+need;
    return end<=span.y?min(rayEnd,end):rayEnd;
}
float ForestFogOpacity(float depth){
    return saturate((1.f-exp(-max(0.f,depth)))*(256.f/255.f));
}
#endif
