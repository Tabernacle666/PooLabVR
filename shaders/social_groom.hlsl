// Each fibre owns a surface root and references an adaptive guide by point offset.
StructuredBuffer<float4> guides : register(t0);
RWStructuredBuffer<float4> build : register(u0);
RaytracingAccelerationStructure groom : register(t1);
StructuredBuffer<float4> endpoints : register(t2);
RWStructuredBuffer<uint2> primaryOut : register(u1);
StructuredBuffer<uint2> primaryIn : register(t3);
Texture2DArray<float> opaqueZ : register(t4);
Texture2DMSArray<float> opaqueMS : register(t5);
RWStructuredBuffer<uint2> historyG : register(u2);
cbuffer Camera : register(b0){
 row_major float4x4 viewProj[4],invProj[4];
 float4 eyes[4];float4 lamp;
 float4 frameRows[3]; uint4 extent;
 float4 boxes[16];
 uint4 temporal;
 row_major float4x4 previousVP[4];
 float4 previousEye[4];
};
uint hashG(uint v){v^=v>>16;v*=0x7feb352du;v^=v>>15;v*=0x846ca68bu;return v^(v>>16);}
float randomG(uint v){return (hashG(v)>>8)*5.96046448e-8f;}
float4 splineG(uint start,uint j,uint fibre,uint count){
 float4 p=guides[start+j];
 if(count==4){p.w*=1-.8*j/4.;return p;}
 float u=float(j)/count;
 float3 arc=float3(randomG(fibre*5),randomG(fibre*5+1),randomG(fibre*5+2))-.5;
 float phase=randomG(fibre*5+3)*6.2831853;
 float width=randomG(fibre*5+4);
 float3 rootG=guides[temporal.z+min(fibre,149999u)].xyz-guides[start].xyz;
 p.xyz+=lerp(rootG,arc*.008,smoothstep(0.,.42,u))+.0014*sin(float3(21,23,17)*u+phase)*saturate(5*u);
 p.w*=(.72+.56*width)*(1-.78*smoothstep(.76,1.,float(j)/count));
 return p;
}
[numthreads(128,1,1)]
void GroomExpand(uint3 id:SV_DispatchThreadID){
 uint i=id.x;if(i>=3122144)return;
 uint len=i<1920000?16:i<3120000?40:4;
 uint local=i-(len==16?0:len==40?1920000:3120000);
 uint strand=local/len,j=local%len;
 uint fibre=strand+(len==16?0:len==40?120000:150000);
 uint start=temporal.w+strand*5;
 [branch] if(len!=4)start=uint(guides[temporal.z+min(fibre,149999u)].w);
 uint k=extent.w!=0 ? i+fibre : 2u*i;
 build[k]=splineG(start,j,fibre,len);
 if(extent.w==0||j+1==len)build[k+1]=splineG(start,j+1,fibre,len);
}
uint addressG(uint2 px,uint eye){return (eye*extent.y+px.y)*extent.x+px.x;}
float3 directionG(uint2 px,uint eye){
 // Two homogeneous points retain asymmetric VR projections and infinite far planes.
 float2 ndc=(float2(px)+.5)/float2(extent.xy)*float2(2,-2)+float2(-1,1);
 float4 farH=mul(float4(ndc,0,1),invProj[eye]);
 float4 nearH=farH+invProj[eye][2];
 return normalize(farH.xyz*nearH.w-nearH.xyz*farH.w);
}
float3 localG(float3 v){
 return v.x*frameRows[0].xyz+v.y*frameRows[1].xyz+v.z*frameRows[2].xyz;
}
[numthreads(8,8,1)]
void GroomPrimary(uint3 id:SV_DispatchThreadID){
 if(any(id>=extent.xyz))return;
 uint addr=addressG(id.xy,id.z);
 RayDesc r;
 r.Origin=eyes[id.z].xyz;
 r.Direction=directionG(id.xy,id.z);
 float3 o=localG(r.Origin-float3(frameRows[0].w,frameRows[1].w,frameRows[2].w));
 float3 d=localG(r.Direction);
 float3 invD=rcp(d+step(abs(d),1.e-10)*1.e-8);
 float enter=1.e20,leave=0;
 [unroll]for(uint b=0;b<8;b++){
    if(boxes[2*b].x>boxes[2*b+1].x)continue;
    float3 lo=(boxes[2*b].xyz-o)*invD, hi=(boxes[2*b+1].xyz-o)*invD;
    float3 a=min(lo,hi),z=max(lo,hi);
    float t0=max(.001,max(a.x,max(a.y,a.z))),t1=min(z.x,min(z.y,z.z));
    if(t0<t1){enter=min(enter,t0);leave=max(leave,t1);}
 }
 if(enter>=leave){primaryOut[addr]=uint2(0,0);return;}
 // Reversed depth. Use the farthest covered sample to preserve silhouette edges.
 float zScene=1.;
 [branch] if(temporal.x==1)zScene=opaqueZ.Load(int4(id,0));
 else for(uint s=0;s<temporal.x;s++)zScene=min(zScene,opaqueMS.Load(int3(id),s));
 if(zScene>0){
    float2 uv=(float2(id.xy)+.5)/float2(extent.xy);
    float4 world=mul(float4(uv*float2(2,-2)+float2(-1,1),zScene,1),invProj[id.z]);
    if(world.w>1.e-8)leave=min(leave,dot(world.xyz/world.w-r.Origin,r.Direction)+.00025);
 }
 if(enter>=leave){primaryOut[addr]=uint2(0,0);return;}
 r.TMin=enter;r.TMax=leave;
 RayQuery<RAY_FLAG_FORCE_OPAQUE> q;
 q.TraceRayInline(groom,0,255,r);while(q.Proceed()){}
 if(q.CommittedStatus()==COMMITTED_NOTHING){primaryOut[addr]=uint2(0,0);return;}
 primaryOut[addr]=uint2(q.CommittedPrimitiveIndex()+1,asuint(q.CommittedRayT()));
}
// Only lanes with a valid hit can trace a shadow. Bit 31 records occlusion.
[numthreads(8,8,1)]
void GroomShadow(uint3 id:SV_DispatchThreadID){
 if(any(id>=extent.xyz))return;
 uint addr=addressG(id.xy,id.z);
 uint2 recordG=primaryOut[addr];
 if(recordG.x==0u||recordG.x>3122144u)return;
 float distanceG=asfloat(recordG.y);
 if(!isfinite(distanceG)||distanceG<=0)return;
 float3 hit=eyes[id.z].xyz+directionG(id.xy,id.z)*distanceG;
 // Reproject per eye. Reject motion, disocclusion and any change of primitive.
 [branch] if(temporal.y!=0){
    float4 oldClip=mul(float4(hit,1),previousVP[id.z]);
    if(oldClip.w>0){
        float2 oldPx=(oldClip.xy/oldClip.w*float2(.5,-.5)+.5)*extent.xy;
        if(all(oldPx>=0)&&all(oldPx<extent.xy)){
            uint2 oldHit=historyG[addressG(uint2(oldPx),id.z)];
            if((oldHit.x&0x7fffffffu)==recordG.x&&
               abs(asfloat(oldHit.y)-length(hit-previousEye[id.z].xyz))<.00025){
                primaryOut[addr]=uint2(oldHit.x,recordG.y);
                return;
            }
        }
    }
 }
 float3 toLamp=lamp.xyz-hit;
 float len=length(toLamp);
 if(!isfinite(len)||len<=.00032)return;
 RayDesc r;
 r.Origin=hit;r.Direction=toLamp/len;r.TMin=.00032;r.TMax=min(.19,len);
 RayQuery<RAY_FLAG_FORCE_OPAQUE|RAY_FLAG_ACCEPT_FIRST_HIT_AND_END_SEARCH> shadow;
 shadow.TraceRayInline(groom,0,255,r);while(shadow.Proceed()){}
 if(shadow.CommittedStatus()!=COMMITTED_NOTHING)
    primaryOut[addr]=uint2(recordG.x|0x80000000u,recordG.y);
}
struct VOut{float4 pos:SV_Position;nointerpolation uint view:TEXCOORD1;};
VOut GroomVS(uint v:SV_VertexID,uint eye:SV_ViewID){
 VOut o;o.view=eye;o.pos=float4(float2((v<<1)&2,v&2)*float2(2,-2)+float2(-1,1),0,1);return o;
}
struct OutputG{float4 color:SV_Target0;float depth:SV_Depth;};
OutputG GroomPS(VOut f){
 // Root SRVs carry no element count. Bound even helper lanes on MSAA edges.
 uint2 px=uint2(f.pos.xy);
 uint eye=min(f.view,extent.z-1u);
 uint2 safePixel=min(px,extent.xy-1u);
 uint2 sampleG=primaryIn[addressG(safePixel,eye)];
 uint segmentId=sampleG.x&0x7fffffffu;
 OutputG miss=(OutputG)0;
 if(any(px>=extent.xy)||f.view!=eye||segmentId==0u||segmentId>3122144u){
    discard;
    return miss;
 }
 uint i=clamp(segmentId,1u,3122144u)-1u;
 uint fibre=i<1920000?i/16:i<3120000?120000+(i-1920000)/40:150000+(i-3120000)/4;
 uint k=extent.w!=0 ? i+fibre : 2u*i;
 float3 v=-directionG(safePixel,eye);
 float3 hit=eyes[eye].xyz-v*asfloat(sampleG.y);
 float4 clipPos=mul(float4(hit,1),viewProj[eye]);
 if(!all(isfinite(clipPos))||clipPos.w<=0||clipPos.z<0||clipPos.z>clipPos.w){discard;return miss;}
 float3 axis=endpoints[k+1].xyz-endpoints[k].xyz;
 float3 t=float3(dot(axis,frameRows[0].xyz),dot(axis,frameRows[1].xyz),dot(axis,frameRows[2].xyz));
 t*=rsqrt(max(dot(t,t),1.e-16));
 float3 l=normalize(lamp.xyz-hit);
 float tl=dot(t,l),tv=dot(t,v);
 float sinL=sqrt(saturate(1-tl*tl));
 float az=clamp((dot(l,v)-tl*tv)*rsqrt(max(.0001,(1-tl*tl)*(1-tv*tv))),-1.,1.);
 float nh=(tl+tv)*.5;
 // Approximate longitudinal reflection, transmission and coloured internal reflection.
 float refl=exp(-115*(nh-.072)*(nh-.072))*sqrt(saturate(.5+.5*az));
 float through=exp(-32*(nh+.036)*(nh+.036))*pow(saturate(.5-.5*az),3);
 float glint=exp(-48*(nh+.105)*(nh+.105))*(.65+.35*az);
 float hue=randomG(fibre+837);
 float3 dye=lerp(float3(.037,.012,.006),float3(.266,.112,.044),hue*hue*hue);
 if(fibre>=150000)dye*=.45;
 float vis=(sampleG.x&0x80000000u)!=0u?.39:1.;
 float3 light=(dye*(.72+.65*glint)+sqrt(dye)*through*.43+float3(.18,.136,.092)*refl)*sinL;
 OutputG result;result.depth=clipPos.z/clipPos.w;result.color=float4(.22*dye+light*vis,1);return result;
}
