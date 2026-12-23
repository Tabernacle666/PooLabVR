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
    if(strength<=0.f)return 0.f;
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
// Mean local optical depth along a representative ray. Same 110 m
// interval, three midpoint samples, vertical law and fade as present.hlsl.
// Use the low end of the horizontal field, not an additional noise lookup.
// This models attenuation, not a geometric occlusion proof.
float ForestFogLocalDepth(float4 air,float altitude,float strength,float slope,float distance){
    if(strength<=0.f||air.w<0.f||distance<=0.f)return 0.f;
    float first=0.f,last=min(distance,110.f);
    const float top=16.f+altitude;
    if(abs(slope)>1.e-6f){
        const float a=-air.w/slope,b=(top-air.w)/slope;
        first=max(0.f,min(a,b));last=min(last,max(a,b));
    }else if(air.w>top)return 0.f;
    const float span=max(0.f,last-first);
    if(span<=0.f)return 0.f;
    float density=0.f;
    [unroll]for(uint j=0;j<3u;++j){
        const float d=first+span*(float(j)+.5f)/3.f;
        const float h=abs(max(0.f,air.w+d*slope)-altitude);
        density+=rcp(1.f+.30f*h*h)*(1.f-smoothstep(9.f,16.f,h))*(1.f-smoothstep(80.f,110.f,d));
    }
    return strength*.064f*.75f*span*density/3.f;
}
float ForestFogTransmission(float4 air,float altitude,float strength,float3 direction,float distance){
    if(strength<=0.f||dot(air.xyz,air.xyz)<=.5f)return 1.f;
    const float depth=ForestFogLocalDepth(air,altitude,strength,dot(air.xyz,direction),distance);
    return 1.f-ForestFogOpacity(depth);
}
// Two stereo representative rays, rounded UP to the next transmission
// band: stable cached projection without an optical proof per partition.
// Never remove geometry solely because a representative sample is opaque.
uint ForestFogBand(float4 air,float altitude,float strength,float4 eye0,float4 eye1,float3 samplePosition){
    if(strength<=0.f||dot(air.xyz,air.xyz)<=.5f)return 16u;
    const float3 d0=samplePosition-eye0.xyz,d1=samplePosition-eye1.xyz;
    const float r0=length(d0),r1=length(d1);
    if(min(r0,r1)<=.04f)return 16u;
    const float t=max(ForestFogTransmission(air,altitude,strength,d0/r0,r0),
                      ForestFogTransmission(air,altitude,strength,d1/r1,r1));
    return clamp(uint(ceil(16.f*t)),1u,16u);
}
#endif
