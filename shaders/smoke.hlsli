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
float SmokeHit(SmokeKernel k,float3 o,float3 d,float limit){
    float3 v=k.positionInvR2.xyz-o,a=k.axisAlpha.xyz;
    float da=dot(d,a);
    float inv=rcp(1.f-da*da);
    float t=(dot(d,v)-da*dot(v,a))*inv;
    float3 mRay=v-d*t;
    float q=max(0.f,dot(mRay,mRay)-dot(mRay,a)*dot(mRay,a))*k.positionInvR2.w;
    return SmokeChord(t,q,inv/k.positionInvR2.w,k.axisAlpha.w,limit);
}
float SmokeTransmission(float3 o,float3 d,float limit,float2 uv,uint observer){
    StructuredBuffer<uint> pages=ResourceDescriptorHeap[smokeInfo.y];
    StructuredBuffer<SmokeKernel> particles=ResourceDescriptorHeap[smokeInfo.x];
    uint views=smokeLayout.y,bins=smokeLayout.z;
    uint family=observer==views?(views+1u)/2u:observer/2u;
    uint eyes=2u*family+1u<views?2u:1u;
    uint base=family*(128u*128u+16u*16u);
    uint2 cell=min((uint2)(saturate(uv)*(128u*bins)),128u*bins-1u);
    float trans=1.f;
    // Direct and masked pages share the same ray integrator.
    [branch]if(smokeJobs.z!=0u){
        uint a=4u*family;
        uint2 groupCell=(cell-uint2(pages[a],pages[a+1u]))>>smokeJobs.z;
        uint at=pages[a+3u]+groupCell.y*pages[a+2u]+groupCell.x;
        uint stop=pages[at+1u];
        [loop]for(uint j=pages[at];j<stop;++j){
            trans*=SmokeHit(particles[pages[j]],o,d,limit);
            if(trans==0.f)return 0.f;
        }
        return trans;
    }
    StructuredBuffer<uint> masks=ResourceDescriptorHeap[smokeInfo.z];
    [loop]for(uint level=0u;level<2u;++level){
        uint side=level==0u?128u:16u;
        uint2 tile=cell>>firstbitlow(bins);
        uint page=3u*(base+tile.y*side+tile.x);
        uint first=pages[page],count=pages[page+1u];
        uint m=pages[page+2u]+(observer&(eyes-1u))*2u*bins;
        uint2 local=cell&(bins-1u);
        [loop]for(uint i=0u;i<count;i+=32u){
            uint bits=masks[m+local.x]&masks[m+bins+local.y];
            m+=eyes*2u*bins;
            // Visit surviving IDs in the same order as the unfiltered list.
            [loop]while(bits!=0u){
                uint id=pages[first+i+firstbitlow(bits)];
                bits&=bits-1u;
                SmokeKernel k=particles[id];
                trans*=SmokeHit(k,o,d,limit);
                if(trans==0.f)return 0.f;
            }
        }
        cell>>=3u;
        base+=128u*128u;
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
    return SmokeTransmission(p,normalize(toLight),length(toLight),uv,smokeLayout.y);
}
#endif
