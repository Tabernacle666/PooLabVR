// 2,400 short and 600 braided dynamic guides. Each owns fifty unique curves.
StructuredBuffer<float4> guides : register(t0);
RWStructuredBuffer<float4> build : register(u0);
RaytracingAccelerationStructure groom : register(t1);
StructuredBuffer<float4> endpoints : register(t2);
cbuffer Camera : register(b0){
 row_major float4x4 viewProj[4],invProj[4];
 float4 eyes[4];float4 lamp;
};
uint hashG(uint v){v^=v>>16;v*=0x7feb352du;v^=v>>15;v*=0x846ca68bu;return v^(v>>16);}
float randomG(uint v){return (hashG(v)>>8)*5.96046448e-8f;}
float4 splineG(uint start,uint j,uint fibre,uint count){
 float4 p=guides[start+j];
 if(count==4){p.w*=1-.8*j/4.;return p;}
 float u=j/16.;
 float3 arc=float3(randomG(fibre*5),randomG(fibre*5+1),randomG(fibre*5+2))-.5;
 float phase=randomG(fibre*5+3)*6.2831853;
 float width=randomG(fibre*5+4);
 p.xyz+=arc*(.0026+.003*saturate(4*u))+.0014*sin(float3(21,23,17)*u+phase)*saturate(5*u);
 p.w*=(.72+.56*width)*(1-.78*smoothstep(.76,1.,float(j)/count));
 return p;
}
[numthreads(128,1,1)]
void GroomExpand(uint3 id:SV_DispatchThreadID){
 uint i=id.x;if(i>=3122144)return;
 uint len=i<1920000?16:i<3120000?40:4;
 uint local=i-(len==16?0:len==40?1920000:3120000);
 uint strand=local/len,j=local%len;
 uint start=len==4?65400+strand*5:(len==40?40800:0)+(strand/50)*(len+1);
 uint fibre=strand+(len==16?0:len==40?120000:150000);
 build[i*2]=splineG(start,j,fibre,len);
 build[i*2+1]=splineG(start,j+1,fibre,len);
}
struct VOut{float4 pos:SV_Position;float2 uv:TEXCOORD0;nointerpolation uint view:TEXCOORD1;};
VOut GroomVS(uint v:SV_VertexID,uint eye:SV_ViewID){
 VOut o;o.view=eye;o.uv=float2((v<<1)&2,v&2);o.pos=float4(o.uv*float2(2,-2)+float2(-1,1),0,1);return o;
}
struct OutputG{float4 color:SV_Target0;float depth:SV_Depth;};
OutputG GroomPS(VOut f){
 float4 p=mul(float4(f.uv*float2(2,-2)+float2(-1,1),.5,1),invProj[f.view]);
 RayDesc r;r.Origin=eyes[f.view].xyz;r.Direction=normalize(p.xyz/p.w-r.Origin);r.TMin=.009;r.TMax=100;
 RayQuery<RAY_FLAG_FORCE_OPAQUE> q;
 q.TraceRayInline(groom,0,255,r);while(q.Proceed()){}
 if(q.CommittedStatus()==COMMITTED_NOTHING)discard;
 uint i=q.CommittedPrimitiveIndex();
 float3 hit=r.Origin+r.Direction*q.CommittedRayT();
 float3 a=endpoints[2*i].xyz,b=endpoints[2*i+1].xyz;
 float3 t=(b-a)*rsqrt(max(dot(b-a,b-a),1e-16));
 float3 l=normalize(lamp.xyz-hit),v=-r.Direction;
 float3 h=normalize(l+v);
 float sinL=sqrt(saturate(1-dot(t,l)*dot(t,l)));
 float nh=dot(t,h);
 float spec=exp(-95*(nh-.09)*(nh-.09))+.43*exp(-36*(nh+.19)*(nh+.19));
 uint fibre=i<1920000?i/16:i<3120000?120000+(i-1920000)/40:150000+(i-3120000)/4;
 float k=randomG(fibre+837);
 float3 dye=lerp(float3(.034,.011,.004),float3(.27,.119,.039),k*k*k);
 if(fibre>=150000)dye*=.5;
 RayQuery<RAY_FLAG_FORCE_OPAQUE|RAY_FLAG_ACCEPT_FIRST_HIT_AND_END_SEARCH> shadow;
 r.Origin=hit;r.Direction=l;r.TMin=.00036;r.TMax=.19;
 shadow.TraceRayInline(groom,0,255,r);while(shadow.Proceed()){}
 float visibility=shadow.CommittedStatus()==COMMITTED_NOTHING?1:.21;
 float3 light=(dye*sinL+spec*float3(.22,.165,.119))*visibility;
 float4 clipPos=mul(float4(hit,1),viewProj[f.view]);
 OutputG o;o.depth=clipPos.z/clipPos.w;o.color=float4(.18*dye+light,1);return o;
}
