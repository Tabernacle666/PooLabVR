#ifndef OASIS_FOREST_POSE_HLSLI
#define OASIS_FOREST_POSE_HLSLI
// PlantHandles excludes UINT_MAX. Mobile transforms use the same 44-byte
// payload, with xyzw in the three orientation fields and the attribute.
static const uint ForestMobileId=0xffffffffu;
// Grass stays visible to primary rays. Shadow rays exclude its only bit.
static const uint ForestGrassMask=0x01u;
static const uint ForestAllMask=0xffu;
static const uint ForestShadowMask=ForestAllMask & ~ForestGrassMask;
static const uint ModelSlots=32;
struct Partition {float4 lo,hi;uint4 range;uint demand[ModelSlots];uint4 state;float4 classifiedEyes[2];};
// ForestData.h, 44 bytes. Height and tilt never alias a partition or plant attribute.
struct Instance {float4 transform;uint4 data;float y,pitch,roll;};
uint ForestPartitionId(Instance i){return i.data.z;}
float3 ForestAnchor(Instance i){return float3(i.transform.x,i.y,i.transform.y);}
bool ForestGrass(Instance i){return i.data.y!=ForestMobileId&&i.data.x==14u;}
float3 ForestScale(Instance i){
    return float3(i.transform.z,ForestGrass(i)?asfloat(i.data.w&0x7fffffffu):i.transform.z,i.transform.z);
}
float3 ForestRotateY(float3 p,float a){
    float c=cos(a),s=sin(a);return float3(c*p.x+s*p.z,p.y,-s*p.x+c*p.z);
}
// Column-vector form of Ry(yaw), then Rx(pitch), then Rz(roll).
float3x3 ForestRotation(Instance i){
    if(i.data.y==ForestMobileId){
        float x=i.transform.w,y=i.pitch,z=i.roll,w=asfloat(i.data.w);
        return float3x3(1-2*(y*y+z*z),2*(x*y-z*w),2*(x*z+y*w),
                        2*(x*y+z*w),1-2*(x*x+z*z),2*(y*z-x*w),
                        2*(x*z-y*w),2*(y*z+x*w),1-2*(x*x+y*y));
    }
    if(ForestGrass(i)){
        // GrassProjection.h packs the two horizontal columns relative to
        // the largest singular value used for MG2 bounds and error.
        int3 bits=asint(float3(i.transform.w,i.pitch,i.roll));
        float3 x=float3((bits<<17)>>17)/16383.f;
        float3 z=float3((bits<<2)>>17)/16383.f;
        return transpose(float3x3(x,normalize(cross(z,x)),z));
    }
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
    if(!ForestGrass(i)&&i.data.y!=ForestMobileId&&i.pitch==0 && i.roll==0)return ForestRotateY(p,i.transform.w);
    return mul(ForestRotation(i),p);
}
float3 ForestNormal(Instance i,float3 n){
    if(!ForestGrass(i))return normalize(ForestRotate(i,n));
    // Cofactors implement inverse transpose for non-orthogonal columns.
    float3x3 a=transpose(ForestRotation(i));
    return normalize(cross(a[1],a[2])*n.x+cross(a[2],a[0])*n.y+cross(a[0],a[1])*n.z);
}
float3 ForestInverseRotate(Instance i,float3 p){
    if(!ForestGrass(i)&&i.data.y!=ForestMobileId&&i.pitch==0 && i.roll==0)return ForestRotateY(p,-i.transform.w);
    return mul(transpose(ForestRotation(i)),p);
}
#endif
