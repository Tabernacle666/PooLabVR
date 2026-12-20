RWByteAddressBuffer ledger:register(u1);
StructuredBuffer<uint> panel:register(t10);
cbuffer Display:register(b1){
    float4 tangent[2];
    uint sampling;
};
#define TORQUE
void Observe(uint instanceID,uint clusterID,uint primitive){
    uint64_t key=(uint64_t(instanceID)<<40)|(uint64_t(clusterID)<<8)|uint64_t(primitive);
    key+=1;
    uint h=(instanceID*2654435761u)^(clusterID*2246822519u)^(primitive*3266489917u);
    h=(h^(h>>16))*0x7feb352du;
    h=(h^(h>>15))*0x846ca68bu;
    h^=h>>16;
    [loop]for(uint i=0;i<64;++i){
        uint64_t prior;
        ledger.InterlockedCompareExchange64(16+8*((h+i)&4194303u),uint64_t(0),key,prior);
        if(prior==key)return;
        if(prior==0){ledger.InterlockedAdd(0,1);return;}
    }
    ledger.InterlockedOr(4,1);
}
#include "mg2_ray.hlsl"
Primary TorquePS(VOut i){

    float2 pixel=i.position.xy/float2(dimensions.xy);
    float4 f=tangent[i.eye];
    float2 position=lerp(f.xw,f.yz,pixel);
    position.x+=i.eye==0?-.020f:.020f;
    float2 uv=(position-float2(0,-.36))*float2(1.0/.94,-1.0/.235)+.5;
    if(all(uv>=0)&&all(uv<1)){
        Primary result;result.depth=1;result.color=1;
        uint2 at=uint2(uv*float2(1024,256));
        uint packed=panel[at.y*1024+at.x];
        float3 rgb=float3((packed>>16)&255u,(packed>>8)&255u,packed&255u)/255.;
        result.color.rgb=pow(rgb,2.2);
        return result;
    }
    return Mg2RayPS(i);
}
