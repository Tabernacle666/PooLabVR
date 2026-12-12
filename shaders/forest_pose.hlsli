#ifndef OASIS_FOREST_POSE_HLSLI
#define OASIS_FOREST_POSE_HLSLI
// Must match ForestData.h. Unmodified instances retain the original exact
// yaw and 32-byte stride; the high partition bits are zero.
struct Instance {float4 transform;uint4 data;};
static const uint ForestPartitionMask=16383u;
uint ForestPartitionId(Instance i){return i.data.z&ForestPartitionMask;}
float ForestTilt(uint bits){
    int q=int(bits&511u);return float(q>=256?q-512:q)*(6.2831853071795864769/512.0);
}
float3 ForestScale(Instance i){
    return float3(i.transform.z,i.data.x==14u?asfloat(i.data.w):i.transform.z,i.transform.z);
}
float3 ForestRotateY(float3 p,float a){
    float c=cos(a),s=sin(a);return float3(c*p.x+s*p.z,p.y,-s*p.x+c*p.z);
}
// Column-vector form of Ry(yaw), then Rx(pitch), then Rz(roll).
float3x3 ForestRotation(Instance i){
    float sy=sin(i.transform.w),cy=cos(i.transform.w);
    if((i.data.z&~ForestPartitionMask)==0u)
        return float3x3(cy,0,sy,0,1,0,-sy,0,cy);
    float pitch=ForestTilt(i.data.z>>14u),roll=ForestTilt(i.data.z>>23u);
    float sp=sin(pitch),cp=cos(pitch),sr=sin(roll),cr=cos(roll);
    return float3x3(cr*cy-sr*sp*sy,-sr*cp,cr*sy+sr*sp*cy,
                    sr*cy+cr*sp*sy,cr*cp,sr*sy-cr*sp*cy,
                    -cp*sy,sp,cp*cy);
}
float3 ForestRotate(Instance i,float3 p){
    if((i.data.z&~ForestPartitionMask)==0u)return ForestRotateY(p,i.transform.w);
    return mul(ForestRotation(i),p);
}
float3 ForestInverseRotate(Instance i,float3 p){
    if((i.data.z&~ForestPartitionMask)==0u)return ForestRotateY(p,-i.transform.w);
    return mul(transpose(ForestRotation(i)),p);
}
#endif
