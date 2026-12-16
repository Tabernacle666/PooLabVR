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
float2 ForestFogCoreSpanSlope(float height,float slope,float altitude){
    if(height<0.f)return 0.f;
    slope=clamp(slope,-1.f,1.f);
    const float lower=max(0.f,altitude-2.f);
    const float2 outer=ForestFogSphereSpan(height,slope,altitude+2.f);
    float first=max(0.f,outer.x),last=outer.y;
    if(last<=first)return 0.f;
    const float2 inner=ForestFogSphereSpan(height,slope,lower);
    if(inner.y>inner.x&&inner.y>first){
        if(height<lower){
            // Do not use the far side of the planet as a camera occluder.
            const float2 ground=ForestFogSphereSpan(height,slope,0.f);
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
float2 ForestFogCoreSpan(float4 air,float3 direction,float altitude){
    return ForestFogCoreSpanSlope(air.w,dot(air.xyz,direction),altitude);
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
// Prove extinction for EVERY ray from an eye to a bounding sphere.
// Height along a spherical ray is monotone in its radial slope at any
// fixed distance. The intersection of the two extreme-slope core spans
// therefore supplies a common opaque segment for the entire cone.
bool ForestFogOccludesSphere(float4 air,float altitude,float strength,float3 eye,float3 center,float radius){
    if(strength<=0.f||dot(air.xyz,air.xyz)<=.5f)return false;
    const float3 delta=center-eye;
    const float distance=length(delta);
    const float nearest=distance-radius;
    const float required=(ForestFogOpaqueDepth+.25f)/ForestFogCoreRate(strength);
    if(nearest<=required||distance<=radius)return false;
    const float slope=clamp(dot(air.xyz,delta)/distance,-1.f,1.f);
    const float sinTheta=saturate(radius/distance);
    const float cosTheta=sqrt(max(0.f,1.f-sinTheta*sinTheta));
    const float side=sqrt(max(0.f,1.f-slope*slope))*sinTheta;
    const float lo=slope<=-cosTheta?-1.f:max(-1.f,slope*cosTheta-side);
    const float hi=slope>= cosTheta? 1.f:min( 1.f,slope*cosTheta+side);
    const float2 a=ForestFogCoreSpanSlope(air.w,lo,altitude);
    const float2 b=ForestFogCoreSpanSlope(air.w,hi,altitude);
    const float first=max(a.x,b.x);
    const float last=min(nearest,min(a.y,b.y));
    return last-first>=required;
}
float ForestFogOpacity(float depth){
    return saturate((1.f-exp(-max(0.f,depth)))*(256.f/255.f));
}
#endif
