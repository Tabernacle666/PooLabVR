// 2,400 short and 600 braided dynamic guides. Each owns fifty unique curves.
StructuredBuffer<float4> guides : register(t0);
RWStructuredBuffer<float4> build : register(u0);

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
 uint base=i+fibre;
 build[base]=splineG(start,j,fibre,len);
 if(j+1==len)build[base+1]=splineG(start,len,fibre,len);
}
cbuffer Batch : register(b1){uint batchId;};
struct VOut{float4 pos:SV_Position;float3 color:COLOR0;};
VOut GroomVS(uint vertex:SV_VertexID,uint inst:SV_InstanceID,uint eye:SV_ViewID){
 uint group=batchId, j=vertex/2;
 uint len=group==0?16:group==1?40:4;
 uint first=(group==0?0:group==1?2040000:3270000)+inst*(len+1);
 uint fibre=(group==0?0:group==1?120000:150000)+inst;
 float4 p=endpoints[first+j];
 float3 t=endpoints[first+min(j+1,len)].xyz-endpoints[first+max(1u,j)-1].xyz;
 t*=rsqrt(max(1e-16,dot(t,t)));
 float3 v=normalize(eyes[eye].xyz-p.xyz);
 float3 side=cross(t,v);
 side*=rsqrt(max(1e-16,dot(side,side)));
 float3 world=p.xyz+side*((vertex&1)?p.w:-p.w);
 float3 l=normalize(lamp.xyz-p.xyz);
 float nh=dot(t,normalize(l+v));
 float spec=exp(-95*(nh-.09)*(nh-.09))+.43*exp(-36*(nh+.19)*(nh+.19));
 float k=randomG(fibre+837);
 float3 dye=lerp(float3(.034,.011,.004),float3(.27,.119,.039),k*k*k);
 if(group==2)dye*=.5;
 VOut o;
 o.pos=mul(float4(world,1),viewProj[eye]);
 o.color=dye*(.18+.67*sqrt(saturate(1-dot(t,l)*dot(t,l))))+spec*float3(.1,.073,.05);
 return o;
}
float4 GroomPS(VOut f):SV_Target0{return float4(f.color,1);}
