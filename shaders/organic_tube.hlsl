#define OASIS_DLSS_FRAME
#include "common.hlsli"
#include "organic_tube_v18_2.hlsli"
struct TubeIn {float4 position:SV_POSITION;float2 uv:TEXCOORD0;nointerpolation uint view:TEXCOORD1;};
struct TubeOut {float4 color:SV_Target;float depth:SV_Depth;};
float3 OrganicRay(float2 uv,uint view){return normalize(Unproject(uv,.0001,view)-eye[view].xyz);}
float OrganicDepth(float3 p,uint view){
    float4 clip=mul(float4(p,1),vp[view]);return saturate(clip.z/max(clip.w,.00001));
}
float2 OrganicVignette(float2 uv,uint view,float3 rd){
    float3 c=OrganicRay(float2(.5,.5),view);
    float3 r=normalize(OrganicRay(float2(1,.5),view)-OrganicRay(float2(0,.5),view));
    float3 u=normalize(OrganicRay(float2(.5,0),view)-OrganicRay(float2(.5,1),view));
    return float2(dot(rd,r),dot(rd,u))/max(.01,dot(rd,c));
}
float OrganicSceneDepth(float2 uv,uint view){
    uint2 xy=uint2(clamp(uv*float2(Width,Height),0.,float2(Width,Height)-1.));
    if(topology.y>1){
        Texture2DMSArray<float,4> tex=ResourceDescriptorHeap[DepthMS];
        float z=0.;[unroll]for(uint k=0;k<4;k++)z=max(z,tex.Load(int3(xy,view),k));return z;
    }
    Texture2DArray<float> tex=ResourceDescriptorHeap[DepthMS];return tex.Load(int4(xy,view,0));
}
float OrganicRing(float3 ro,float3 rd,float radius,float width){
    float b=dot(ro,rd),c=dot(ro,ro)-(radius+width)*(radius+width);
    float disc=b*b-c;if(disc<0)return -1.;
    float d=sqrt(disc),t=max(0.,-b-d),end=-b+d;
    [loop]for(int i=0;i<48&&t<=end;i++){
        float3 p=ro+t*rd;float sd=length(float2(length(p.xy)-radius,p.z))-width;
        if(sd<.001)return t;t+=max(sd,.001);
    }
    return -1.;
}
TubeOut OrganicTubePortal(TubeIn i){
    float2 uv=i.uv+dlssJitter.xy/float2(Width,Height);
    float3 origin=eye[i.view].xyz,worldRd=OrganicRay(uv,i.view),ro=origin-organicPortal.xyz;
    float sn,cs;sincos(organicParams.w,sn,cs);
    ro=float3(cs*ro.x-sn*ro.z,ro.y,sn*ro.x+cs*ro.z);
    float3 rd=float3(cs*worldRd.x-sn*worldRd.z,worldRd.y,sn*worldRd.x+cs*worldRd.z);
    float radius=organicParams.y,width=organicParams.z;
    float b=dot(ro,rd);if(b>0&&length(ro)>radius+width)discard;
    if(dot(ro,ro)-b*b>(radius+width)*(radius+width))discard;
    float ring=OrganicRing(ro,rd,radius,width),aperture=-1.;
    if(rd.z<-.00001&&ro.z>=0){
        float t=-ro.z/rd.z;if(length((ro+t*rd).xy)<=radius-width)aperture=t;
    }
    bool rim=ring>=0&&(aperture<0||ring<aperture);
    if(!rim&&aperture<0)discard;
    float3 p=origin+worldRd*(rim?ring:aperture);
    float z=OrganicDepth(p,i.view);
    if(OrganicSceneDepth(uv,i.view)>z+.000002)discard;
    TubeOut o;o.depth=z;
    if(rim){o.color=float4(.36,.74,.91,1);return o;}
    float3 tr=mul(float4(p,1),organicPortalToTube).xyz;
    float3 td=normalize(mul(float4(worldRd,0),organicPortalToTube).xyz);
    float distance;o.color=float4(OrganicTrace(tr,td,OrganicVignette(uv,i.view,worldRd),distance),1);return o;
}
TubeOut OrganicTubeInside(TubeIn i){
    float3 ro=eye[i.view].xyz,rd=OrganicRay(i.uv,i.view);
    float distance;TubeOut o;o.color=float4(OrganicTrace(ro,rd,OrganicVignette(i.uv,i.view,rd),distance),1);
    o.depth=distance>0?OrganicDepth(ro+rd*distance,i.view):0.;return o;
}
