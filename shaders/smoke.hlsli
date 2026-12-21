// Shared with the CPU regression. q is the squared transverse distance
// in the particle's flow-aligned metric. No opaque surface at its boundary.
#ifdef __cplusplus
namespace OASIS::Smoke {
using std::min;
using std::max;
using std::sqrt;
#endif
static float SmokeChord(float t,float q,float r2,float opacity,float limit){
    if(q>=1.f)return 1.f;
    float h=sqrt((1.f-q)*r2);
    float lengthInside=min(limit,t+h)-max(0.f,t-h);
    if(lengthInside<=0.f)return 1.f;
    float w=min(1.f,(1.f-q)*1.04f);
    float a=opacity*w*w;
    if(a>=1.f)return 0.f;
    return 1.f-a*min(1.f,lengthInside/(2.f*h));
}
#ifdef __cplusplus
}
#else
struct SmokeKernel {float4 positionInvR2,axisAlpha;};
float3 SmokeVector(float3 d){
    return float3(dot(d,smokeAxes[0].xyz),dot(d,smokeAxes[1].xyz),dot(d,smokeAxes[2].xyz));
}
bool SmokeCovered(float2 uv,float4 box){
    return all(uv>=box.xy)&&all(uv<=box.zw);
}
float SmokeTransmission(float3 o,float3 d,float limit,float2 uv,uint base){
    StructuredBuffer<uint> tiles=ResourceDescriptorHeap[smokeInfo.y];
    uint side=smokeInfo.z;
    uint2 cell=min((uint2)(saturate(uv)*side),side-1u);
    uint fine=base+cell.y*side+cell.x;
    uint wide=base+side*side+(cell.y/8u)*(side/8u)+cell.x/8u;
    uint begin=tiles[fine],endFine=tiles[fine+1];
    uint beginWide=tiles[wide],endWide=tiles[wide+1];
    if(begin==endFine&&beginWide==endWide)return 1.f;
    StructuredBuffer<SmokeKernel> particles=ResourceDescriptorHeap[smokeInfo.x];
    float trans=1.f;
    [loop]for(uint i=begin;i<endFine+(endWide-beginWide);++i){
        uint index=i<endFine?i:beginWide+(i-endFine);
        SmokeKernel k=particles[tiles[index]];
        float3 v=k.positionInvR2.xyz-o,a=k.axisAlpha.xyz;
        float da=dot(d,a);
        float inv=rcp(1.f-da*da);
        float t=(dot(d,v)-da*dot(v,a))*inv;
        float3 m=v-d*t;
        float q=max(0.f,dot(m,m)-dot(m,a)*dot(m,a))*k.positionInvR2.w;
        trans*=SmokeChord(t,q,inv/k.positionInvR2.w,k.axisAlpha.w,limit);
        if(trans==0.f)return 0.f;
    }
    return trans;
}
float SmokeSolar(float3 fromEye,uint view){
    float3 p=smokeEye[view].xyz+SmokeVector(fromEye);
    float w=1.f+dot(p,smokeSun[2].xyz);
    if(w<=0.f)return 1.f;
    float2 uv=.5f+float2(dot(p,smokeSun[0].xyz),dot(p,smokeSun[1].xyz))/w;
    [branch]if(!SmokeCovered(uv,smokeSun[4]))return 1.f;
    float3 toLight=smokeSun[3].xyz-p;
    return SmokeTransmission(p,normalize(toLight),length(toLight),uv,smokeInfo.w);
}
#endif
