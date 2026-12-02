#define OASIS_DLSS_FRAME
#include "common.hlsli"
#include "organic_tube_v18_2.hlsli"
#include "membrane_shared.hlsli"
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
    // The same liquid film as OASIS, evaluated analytically only over the
    // aperture. No second trace, texture, fullscreen pass or sphere dispatch.
    const float3 surface=float3((ro+rd*aperture).xy/(radius-width),0.f);
    const float3 planeNormal=float3(0.f,0.f,1.f);
    float3 gradient=MembraneIdleGradient(surface,organicFilmAnimation.x);
    float crest=0.f;
    [unroll]for(uint j=0;j<4u;++j)
        MembraneHandRipple(surface,organicHandPulses[j],organicFilmAnimation.z,organicFilmAnimation.w,gradient,crest);
    [unroll]for(uint h=0;h<2u;++h)
        MembraneHandStroke(surface,organicStrokeStart[h],organicStrokeEnd[h],gradient,crest);
    const float4 film=float4(gradient,min(crest,4.f));
    const float3 lamp=atmosphereLight.xyz-p;
    const float lampPower=max(atmosphereEmission.w,0.f)/(1.f+dot(lamp,lamp));
    MembraneLiquid liquid=MembraneLiquidOptics(rd,planeNormal,film,organicFilmOptics.x,atmosphereEmission.rgb*lampPower);
    // Rotate only the optical tangent back to the world; the contact field
    // stays in the same portal-local plane for both eyes.
    liquid.tangent=float3(cs*liquid.tangent.x+sn*liquid.tangent.z,liquid.tangent.y,
                         -sn*liquid.tangent.x+cs*liquid.tangent.z);
    const float3 worldNormal=float3(sn,0.f,cs);
    const float pixels=organicFilmOptics.y*float(outputDimensions.x)/2720.f;
    const float2 shift=MembraneLiquidShift(liquid,worldNormal,uv,vp[i.view],saturate(liquid.facing*6.f),pixels);
    float3 bent=worldRd;
    [branch]if(dot(shift,shift)>.25f)
        bent=OrganicRay(saturate(uv+shift/float2(outputDimensions.xy)),i.view);
    const float3 tr=mul(float4(p,1),organicPortalToTube).xyz;
    const float3 td=normalize(mul(float4(bent,0),organicPortalToTube).xyz);
    float distance;
    const float3 tube=OrganicTrace(tr,td,OrganicVignette(uv,i.view,worldRd),distance);
    // The aperture is also backlit by the tube. Use its existing sample as
    // the local light for the same wet ridge instead of another light/trace.
    const float3 backlight=tube*(.018f+.12f*liquid.rim)*liquid.ridge;
    o.color=float4(saturate(tube*liquid.transmission+(liquid.glow+backlight)*organicFilmTint.rgb),1);
    return o;
}
TubeOut OrganicTubeInside(TubeIn i){
    float3 ro=eye[i.view].xyz,rd=OrganicRay(i.uv,i.view);
    float distance;TubeOut o;o.color=float4(OrganicTrace(ro,rd,OrganicVignette(i.uv,i.view,rd),distance),1);
    o.depth=distance>0?OrganicDepth(ro+rd*distance,i.view):0.;return o;
}
