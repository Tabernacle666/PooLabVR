#ifndef OASIS_FOREST_POSE_HLSLI
#define OASIS_FOREST_POSE_HLSLI

struct Instance {float4 transform;uint4 data;float y,pitch,roll;};
uint Mg2PartitionId(Instance i){return i.data.z;}
float3 Mg2Anchor(Instance i){return float3(i.transform.x,i.y,i.transform.y);}
float3 Mg2Scale(Instance i){
    uint v=i.data.w;
    if((v&0x80000000u)!=0)return i.transform.z*float3((v>>8)&2047u,(v>>19)&2047u,2047u)/2047.;
    return i.transform.zzz;
}
float3 Mg2RotateY(float3 p,float a){
    float c=cos(a),s=sin(a);return float3(c*p.x+s*p.z,p.y,-s*p.x+c*p.z);
}

float3x3 Mg2Rotation(Instance i){
    float sy=sin(i.transform.w),cy=cos(i.transform.w);
    if(i.pitch==0 && i.roll==0)
        return float3x3(cy,0,sy,0,1,0,-sy,0,cy);
    float pitch=i.pitch,roll=i.roll;
    float sp=sin(pitch),cp=cos(pitch),sr=sin(roll),cr=cos(roll);
    return float3x3(cr*cy-sr*sp*sy,-sr*cp,cr*sy+sr*sp*cy,
                    sr*cy+cr*sp*sy,cr*cp,sr*sy-cr*sp*cy,
                    -cp*sy,sp,cp*cy);
}
float3 Mg2Rotate(Instance i,float3 p){
    if(i.pitch==0 && i.roll==0)return Mg2RotateY(p,i.transform.w);
    return mul(Mg2Rotation(i),p);
}
float3 Mg2InverseRotate(Instance i,float3 p){
    if(i.pitch==0 && i.roll==0)return Mg2RotateY(p,-i.transform.w);
    return mul(transpose(Mg2Rotation(i)),p);
}
#endif
