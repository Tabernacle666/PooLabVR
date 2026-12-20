#ifndef OASIS_FOREST_FOG
#define OASIS_FOREST_FOG

static const float Mg2FogOpaqueDepth=5.54517744f;
static const float Mg2FogRadius=6371000.f;
float2 Mg2FogSphereSpan(float height,float slope,float level){
    const float b=(Mg2FogRadius+height)*slope;
    const float c=(height-level)*(2.f*Mg2FogRadius+height+level);
    const float discriminant=b*b-c;
    if(discriminant<0.f)return float2(1.f,-1.f);
    const float root=sqrt(discriminant);

    const float q=-b-(b>=0.f?root:-root);
    const float other=abs(q)>1.e-6f?c/q:-b;
    return float2(min(q,other),max(q,other));
}
float2 Mg2FogCoreSpanSlope(float height,float slope,float altitude){
    if(height<0.f)return 0.f;
    slope=clamp(slope,-1.f,1.f);
    const float lower=max(0.f,altitude-2.f);
    const float2 outer=Mg2FogSphereSpan(height,slope,altitude+2.f);
    float first=max(0.f,outer.x),last=outer.y;
    if(last<=first)return 0.f;
    const float2 inner=Mg2FogSphereSpan(height,slope,lower);
    if(inner.y>inner.x&&inner.y>first){
        if(height<lower){

            const float2 ground=Mg2FogSphereSpan(height,slope,0.f);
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
float2 Mg2FogCoreSpan(float4 air,float3 direction,float altitude){
    return Mg2FogCoreSpanSlope(air.w,dot(air.xyz,direction),altitude);
}
float Mg2FogCoreRate(float strength){
    return max(0.f,strength)*.064f*.75f/(1.f+.30f*4.f);
}
float Mg2FogCoreDepth(float4 air,float3 direction,float altitude,float strength,float distance){
    const float2 span=Mg2FogCoreSpan(air,direction,altitude);
    return Mg2FogCoreRate(strength)*max(0.f,min(distance,span.y)-span.x);
}
float Mg2FogTraceEnd(float4 air,float3 direction,float altitude,float strength,float rayEnd){
    if(strength<=0.f||dot(air.xyz,air.xyz)<=.5f)return rayEnd;
    const float rate=Mg2FogCoreRate(strength);

    const float need=(Mg2FogOpaqueDepth+.25f)/rate;
    if(need>=rayEnd)return rayEnd;
    const float2 span=Mg2FogCoreSpan(air,direction,altitude);
    const float end=span.x+need;
    return end<=span.y?min(rayEnd,end):rayEnd;
}
float Mg2FogOpacity(float depth){
    return saturate((1.f-exp(-max(0.f,depth)))*(256.f/255.f));
}

float Mg2FogLocalDepth(float4 air,float altitude,float strength,float slope,float distance){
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
float Mg2FogTransmission(float4 air,float altitude,float strength,float3 direction,float distance){
    if(strength<=0.f||dot(air.xyz,air.xyz)<=.5f)return 1.f;
    const float depth=Mg2FogLocalDepth(air,altitude,strength,dot(air.xyz,direction),distance);
    return 1.f-Mg2FogOpacity(depth);
}

uint Mg2FogBand(float4 air,float altitude,float strength,float4 eye0,float4 eye1,float3 samplePosition){
    if(strength<=0.f||dot(air.xyz,air.xyz)<=.5f)return 16u;
    const float3 d0=samplePosition-eye0.xyz,d1=samplePosition-eye1.xyz;
    const float r0=length(d0),r1=length(d1);
    if(min(r0,r1)<=.04f)return 16u;
    const float t=max(Mg2FogTransmission(air,altitude,strength,d0/r0,r0),
                      Mg2FogTransmission(air,altitude,strength,d1/r1,r1));
    return clamp(uint(ceil(16.f*t)),1u,16u);
}
#endif
