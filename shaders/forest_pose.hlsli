#ifndef OASIS_FOREST_POSE_HLSLI
#define OASIS_FOREST_POSE_HLSLI
#include "../src/forest/ForestModels.h"
// ForestData.h, 44 bytes. Height and tilt never alias a partition or plant attribute.
struct Instance {float4 transform;uint4 data;float y,pitch,roll;};
uint ForestPartitionId(Instance i){return i.data.z;}
float3 ForestAnchor(Instance i){return float3(i.transform.x,i.y,i.transform.y);}
float3 ForestScale(Instance i){
    return float3(i.transform.z,i.data.x==OASIS_FOREST_GRASS_MODEL?asfloat(i.data.w&0x7fffffffu):i.transform.z,i.transform.z);
}
float3 ForestRotateY(float3 p,float a){
    float c=cos(a),s=sin(a);return float3(c*p.x+s*p.z,p.y,-s*p.x+c*p.z);
}
// Column-vector form of Ry(yaw), then Rx(pitch), then Rz(roll).
float3x3 ForestRotation(Instance i){
    float sy=sin(i.transform.w),cy=cos(i.transform.w);
    if(i.pitch==0 && i.roll==0)
        return float3x3(cy,0,sy,0,1,0,-sy,0,cy);
    float pitch=i.pitch,roll=i.roll;
    float sp=sin(pitch),cp=cos(pitch),sr=sin(roll),cr=cos(roll);
    return float3x3(cr*cy-sr*sp*sy,-sr*cp,cr*sy+sr*sp*cy,
                    sr*cy+cr*sp*sy,cr*cp,sr*sy-cr*sp*cy,
                    -cp*sy,sp,cp*cy);
}
float3 ForestRotate(Instance i,float3 p){
    if(i.pitch==0 && i.roll==0)return ForestRotateY(p,i.transform.w);
    return mul(ForestRotation(i),p);
}
float3 ForestInverseRotate(Instance i,float3 p){
    if(i.pitch==0 && i.roll==0)return ForestRotateY(p,-i.transform.w);
    return mul(transpose(ForestRotation(i)),p);
}
#endif
