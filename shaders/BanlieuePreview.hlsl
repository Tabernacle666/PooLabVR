// Standalone preview; not part of the OASIS production shader list.
// dxc -T ps_6_6 -E BanlieuePreviewPS -HV 2021 -O3 BanlieuePreview.hlsl
// Host: fullscreen triangle, linear target or sRGB RTV; do not gamma twice.
#include "banlieue.hlsli"
cbuffer BanlieuePreviewConstants : register(b0) {
    float2 resolution;
    float timeSeconds;
    float cameraZ;
    float crystalFraction;
    float fogMultiplier;
    float yaw;
    float pitch;
};
float4 BanlieuePreviewVS(uint id:SV_VertexID):SV_Position{
    float2 xy=float2((id<<1)&2,id&2);
    return float4(xy*float2(2,-2)+float2(-1,1),0,1);
}
float4 BanlieuePreviewPS(float4 pos:SV_Position):SV_Target{
    float2 uv=(pos.xy-.5f*resolution)/max(1.f,resolution.y);
    float3 ro=float3(BanlieueCenterX(cameraZ),1.60f,cameraZ);
    float3 forward=normalize(float3(BanlieueCenterX(cameraZ-3.f)-ro.x,0,-3.f));
    float3 right=normalize(cross(float3(0,1,0),forward));
    float3 fw=normalize(forward*cos(yaw)+right*sin(yaw)+float3(0,sin(pitch),0));
    right=normalize(cross(float3(0,1,0),fw));
    float3 up=normalize(cross(fw,right));
    float3 rd=normalize(fw*1.05f+uv.x*right-uv.y*up);
    float distance;
    return float4(BanlieueTrace(ro,rd,timeSeconds,crystalFraction,fogMultiplier,distance),1);
}
