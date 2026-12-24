// One independent integration chain per scalp fibre.
StructuredBuffer<float4> guides : register(t0);
RWStructuredBuffer<float4> build : register(u0);
RaytracingAccelerationStructure groom : register(t1);
StructuredBuffer<float4> endpoints : register(t2);
RWStructuredBuffer<uint2> primaryOut : register(u1);
StructuredBuffer<uint2> primaryIn : register(t3);
Texture2DArray<float> opaqueZ : register(t4);
Texture2DMSArray<float> opaqueMS : register(t5);
RWStructuredBuffer<uint2> historyG : register(u2);
struct MotionG { float4 current,previous; };
RWStructuredBuffer<MotionG> motionG : register(u3);
RWStructuredBuffer<uint> boundsG : register(u4);
cbuffer PassG : register(b1){uint clearG;uint anatomyCountG;}
cbuffer Camera : register(b0){
 row_major float4x4 viewProj[4],invProj[4];
 float4 eyes[4];float4 lamp;
 float4 frameRows[3]; uint4 extent;
 float4 contactG[8];
 float4 simG;
 float4 accessoryG;uint4 labA,labB,labC,labD;float4 reservedG[2];
 uint4 temporal;
 row_major float4x4 previousVP[4];
 float4 previousEye[4];
};
uint hashG(uint v){v^=v>>16;v*=0x7feb352du;v^=v>>15;v*=0x846ca68bu;return v^(v>>16);}
float randomG(uint v){return (hashG(v)>>8)*5.96046448e-8f;}
float3 localG(float3 v);
float3 worldG(float3 v){
 return float3(dot(v,frameRows[0].xyz),dot(v,frameRows[1].xyz),dot(v,frameRows[2].xyz));
}
uint orderedG(float v){
 uint u=asuint(v);return u^((u>>31)!=0?0xffffffffu:0x80000000u);
}
float unpackG(uint u){return asfloat(u^((u>>31)!=0?0x80000000u:0xffffffffu));}
float3 boundG(uint i){return float3(unpackG(boundsG[i]),unpackG(boundsG[i+1]),unpackG(boundsG[i+2]));}
float3 safeG(float3 a,float3 fallback){
 float d=dot(a,a);return d>1.e-12?a*rsqrt(max(d,1.e-12)):fallback;
}
float3 ballG(float3 x,float3 c,float r){
 float3 v=x-c;
 return dot(v,v)<r*r?c+safeG(v,float3(0,0,1))*r:x;
}
float3 capsuleG(float3 x,float3 a,float3 b,float r){
 float3 d=b-a;
 return ballG(x,a+d*saturate(dot(x-a,d)/max(1.e-8,dot(d,d))),r);
}
// Layout matches SocialGroom::AnatomyRegion (80 bytes).
struct AnatomyRegionG {
 float4 originSpacing;
 uint3 size;uint offset;
 float4 rows[3];
};
StructuredBuffer<AnatomyRegionG> anatomyRegionsG : register(t6);
StructuredBuffer<float> anatomyDistancesG : register(t7);
float anatomyLoadG(AnatomyRegionG r,uint3 p){
 return anatomyDistancesG[r.offset+(p.z*r.size.y+p.y)*r.size.x+p.x];
}
// Trilinear distance and its analytic gradient in bind coordinates.
bool anatomySampleG(AnatomyRegionG r,float3 x,float clearance,float best,bool cranial,out float d,out float3 gradient){
 d=0;gradient=0;
 if(r.originSpacing.w<=0||any(r.size<2))return false;
 float3 p=(x-r.originSpacing.xyz)/r.originSpacing.w;
 if(any(p<0)||any(p>float3(r.size-1)))return false;
 uint3 k=min(uint3(p),r.size-2);
 float3 f=p-float3(k);
 float a=anatomyLoadG(r,k),b=anatomyLoadG(r,k+uint3(1,0,0));
 float c=anatomyLoadG(r,k+uint3(0,1,0)),e=anatomyLoadG(r,k+uint3(1,1,0));
 float h=anatomyLoadG(r,k+uint3(0,0,1)),j=anatomyLoadG(r,k+uint3(1,0,1));
 float m=anatomyLoadG(r,k+uint3(0,1,1)),n=anatomyLoadG(r,k+uint3(1,1,1));
 d=lerp(lerp(lerp(a,b,f.x),lerp(c,e,f.x),f.y),
        lerp(lerp(h,j,f.x),lerp(m,n,f.x),f.y),f.z);
 if((!cranial&&d < -r.originSpacing.w*sqrt(3.0))||clearance-d<=best)return false;
 gradient=float3(
   lerp(lerp(b-a,e-c,f.y),lerp(j-h,n-m,f.y),f.z),
   lerp(lerp(c-a,e-b,f.x),lerp(m-h,n-j,f.x),f.z),
   lerp(lerp(h-a,j-b,f.x),lerp(m-c,n-e,f.x),f.y))/r.originSpacing.w;
 return true;
}
// Region-local projection. Keep the strongest valid penetration correction
// rather than accumulating overlapping region corrections.
// Use the cranial field gradient at the actual follicle/segment position.
float3 scalpNormalG(float3 x,float3 fallback){
 if(anatomyCountG<=3)return fallback;
 AnatomyRegionG r=anatomyRegionsG[3];
 float4 p=float4(x,1);
 float3 local=float3(dot(r.rows[0],p),dot(r.rows[1],p),dot(r.rows[2],p));
 float d;float3 g;
 if(!anatomySampleG(r,local,0,-3.402823e38,true,d,g)||dot(g,g)==0)return fallback;
 return normalize(g.x*r.rows[0].xyz+g.y*r.rows[1].xyz+g.z*r.rows[2].xyz);
}
float3 anatomyProjectG(float3 x,float clearance,uint count){
 float best=0;float3 bestGradient=0;uint bestRegion=0;
 [loop]for(uint i=0;i<count;i++){
    if(i==3)continue; // Cranial contact is resolved independently after body contacts.
    AnatomyRegionG r=anatomyRegionsG[i];
    if(r.originSpacing.w<=0||any(r.size<2))continue;
    float4 p=float4(x,1);
    float3 local=float3(dot(r.rows[0],p),dot(r.rows[1],p),dot(r.rows[2],p));
    float d;float3 g;
    if(!anatomySampleG(r,local,clearance,best,i==3,d,g))continue;
    // A regional field is reliable near its own surface, not deep inside
    // another region's extrapolated signed volume.
    float depth=clearance-d;
    if(depth<=best||dot(g,g)==0)continue;
    bestGradient=g;
    bestRegion=i;
    best=depth;
 }
 if(best<=0)return x;
 AnatomyRegionG winner=anatomyRegionsG[bestRegion];
 float3 normal=normalize(bestGradient);
 return x+best*(normal.x*winner.rows[0].xyz+normal.y*winner.rows[1].xyz+normal.z*winner.rows[2].xyz);
}
// Cranial segment contact: sample along the segment at the field's own
// spatial resolution, then translate the free endpoint to resolve contact.
float3 cranialSegmentG(float3 anchor,float3 x,float radius){
 if(anatomyCountG<=3)return x;
 AnatomyRegionG r=anatomyRegionsG[3];
 if(r.originSpacing.w<=0||any(r.size<2))return x;
 float4 a=float4(anchor,1),b=float4(x,1);
 float3 p=float3(dot(r.rows[0],a),dot(r.rows[1],a),dot(r.rows[2],a));
 float3 q=float3(dot(r.rows[0],b),dot(r.rows[1],b),dot(r.rows[2],b));
 float3 lower=r.originSpacing.xyz,upper=lower+r.originSpacing.w*float3(r.size-1);
 if(any(max(p,q)<lower)||any(min(p,q)>upper))return x;
 uint steps=max(1u,uint(ceil(length(q-p)/r.originSpacing.w)));
 float best=0;float3 correction=0;
 [loop]for(uint k=1;k<=steps;k++){
    float t=float(k)/steps;
    float d;float3 g;
    if(!anatomySampleG(r,lerp(p,q,t),radius,0,true,d,g)||dot(g,g)==0)continue;
    float depth=(radius-d)/t;
    if(depth<=best)continue;
    best=depth;
    correction=depth*normalize(g.x*r.rows[0].xyz+g.y*r.rows[1].xyz+g.z*r.rows[2].xyz);
 }
 x+=correction;
 // Re-evaluate the endpoint after segment correction; body regions cannot
 // override the head's own signed distance.
 float4 end=float4(x,1);
 float3 local=float3(dot(r.rows[0],end),dot(r.rows[1],end),dot(r.rows[2],end));
 float d;float3 g;
 if(anatomySampleG(r,local,radius,0,true,d,g)&&dot(g,g)>0)
    x+=(radius-d)*normalize(g.x*r.rows[0].xyz+g.y*r.rows[1].xyz+g.z*r.rows[2].xyz);
 return x;
}
float3 bodyG(float3 x,float pad,float3 radii,float strandRadius){
 if(anatomyCountG!=0){
    x=anatomyProjectG(x,strandRadius,anatomyCountG);
    // Anatomical mode must not project onto the obsolete cranial ellipsoid.
 }else{
 float3 q=x/radii;
 float limit=1+pad/.10;
 if(dot(q,q)<limit*limit)x=safeG(q,float3(0,1,0))*limit*radii;
 if(q.z<-.48&&q.y<.47){
    x=ballG(x,simG.z*float3(0,-.039,-.060),.058+pad);
    x=ballG(x,simG.z*float3(0,-.046,-.119),.018+pad);
 }
 // Human ears are permanent contacts, independent of the cat accessory.
 // Endpoints reuse the anatomical side-head landmarks in LaraReview.h.
 // The lateral clearance is derived from the existing cranial half-width.
 float earSide=x.x<0?-1.:1.;
 float3 earUpper=simG.z*float3(earSide*.074,1.698-1.688,-.049+.048);
 float3 earLower=simG.z*float3(earSide*.071,1.653-1.688,-.051+.048);
 float earRadius=max(0.,radii.x-abs(earUpper.x))+strandRadius;
 x=capsuleG(x,earUpper,earLower,earRadius);
 // Root layering is scalp volume, not a clearance around shoulders.
 float3 neck=contactG[0].xyz;
 x=capsuleG(x,neck,contactG[1].xyz,.092+strandRadius);
 [unroll]for(uint i=0;i<2;i++){
    x=capsuleG(x,neck,contactG[2+i].xyz,.065+strandRadius);
    x=capsuleG(x,contactG[2+i].xyz,contactG[4+i].xyz,.059+strandRadius);
 }
 x=capsuleG(x,neck,float3(0,0,0),.051+strandRadius);
 }
 if(labD.x){
 x=ballG(x,contactG[6].xyz,.047+strandRadius);
 x=ballG(x,contactG[7].xyz,.047+strandRadius);
 }
 if(accessoryG.x>0){
    float3 u=safeG(float3(x.xy/radii.xy,0),float3(0,1,0));
    if(x.y>0)x=ballG(x,u*radii,.006+pad);
    float side=x.x<0?-1.:1.;
    float t=saturate((x.y-.081)/.060);
    float3 ear=float3(side*(.052+.016*t),.081+.060*t,0);
    x=ballG(x,ear,.026*(1-t)+pad);
 }
 return x;
}
void emitG(uint seg,uint fibre,uint j,uint n,float4 p){
 if(extent.w!=0)build[seg+fibre+j]=p;
 else{
    if(j<n)build[2*(seg+j)]=p;
    if(j>0)build[2*(seg+j)-1]=p;
 }
}
[numthreads(128,1,1)]
void GroomExpand(uint3 id:SV_DispatchThreadID){
 uint f=id.x;
 if(clearG!=0){if(f<48)boundsG[f]=(f%6)<3?0xffffffffu:0u;return;}
 if(f>=65199)return;
 uint n=f<51731?16:f<64663?40:4;
 uint seg=f<51731?16*f:f<64663?827696+40*(f-51731):1344976+4*(f-64663);
 float3 lo=1.e20,hi=-1.e20;
 uint region;
 if(n==4){
    region=f<64963?6:7;
    [unroll]for(uint k=0;k<=4;k++){
        float4 q=guides[64663+5*(f-64663)+k];
        q.w*=1-.8*k/4.;
        lo=min(lo,q.xyz-q.w);hi=max(hi,q.xyz+q.w);
        emitG(seg,f,k,n,q);
    }
 }else{
    float4 root=guides[f];
    region=(root.x>0?3:0)+(root.z<-.035?0:root.z>.035?2:1);
    uint baseG=seg+f;
    // A resting strand copies its last local geometry, without integration.
    // Only changes to head, groom or nearby contact volumes wake it.
    [branch] if(accessoryG.y==0 && motionG[baseG].current.w!=0){
        [loop] for(uint s=0;s<=n;s++){
            float4 cached=endpoints[extent.w!=0?baseG+s:2*(seg+s)-(s==n?1:0)];
            lo=min(lo,cached.xyz-cached.w);hi=max(hi,cached.xyz+cached.w);
        }
        bool wakeG=false;
        [unroll] for(uint c=0;c<8;c++){
            float3 was=previousVP[c/4][c%4].xyz;
            float3 nowG=contactG[c].xyz;
            if(any(was!=nowG)){
                uint other=c<2?1-c:c<4?c+2:c<6?c-2:c;
                float3 a=previousVP[other/4][other%4].xyz,b=contactG[other].xyz;
                float3 lower=min(min(was,nowG),min(a,b)),upper=max(max(was,nowG),max(a,b));
                if(c<4){lower=min(lower,min(previousVP[0][0].xyz,contactG[0].xyz));upper=max(upper,max(previousVP[0][0].xyz,contactG[0].xyz));}
                float reach=(c>=6?.047:.092)+.011;
                wakeG=wakeG||(all(hi>=lower-reach)&&all(lo<=upper+reach));
            }
        }
        if(!wakeG){
            [loop] for(uint s=0;s<=n;s++)
                emitG(seg,f,s,n,endpoints[extent.w!=0?baseG+s:2*(seg+s)-(s==n?1:0)]);
            [unroll]for(uint axisG=0;axisG<3;axisG++){
                InterlockedMin(boundsG[6*region+axisG],orderedG(lo[axisG]));
                InterlockedMax(boundsG[6*region+3+axisG],orderedG(hi[axisG]));
            }
            return;
        }
        lo=1.e20;hi=-1.e20;
    }
    bool restingG=temporal.z==0;
    uint style=uint(simG.w);
    uint tied=style<4?uint(.48*n):0;
    float scale=style<4?1.55:style==4?.48:style==5?.75:style==6?1.:1.66;
    float ds=tied!=0?root.w/(n-tied):root.w*scale/n;
    // Integrate relative to the head; rigid head motion is applied by the instance transform.
    float3 radii=simG.z*float3(.089,.119,.108);
    float3 start=root.xyz/radii;
    float side=style==3?(start.x<0?-1.:1.):0.;
    float3 knot=normalize(float3(side*.52,style==0?.59:-.61,1));
    float3 unit=normalize(start);
    float angle=acos(clamp(dot(unit,knot),-1.,1.));
    float3 tangent=safeG(knot-unit*dot(unit,knot),float3(1,0,0));
    float3 down=localG(float3(0,-1,0));
    float layer=.002+.009*randomG(f);
    float radius=.000047*(.72+.56*randomG(f*5+4));
    // The cross-section must contain the fibres. The old 8 x 6 mm ellipse
    // was smaller than their combined area even with zero air between them.
    float bundle=.000047*sqrt(style==3?64663.0f/2.0f:64663.0f)*(1.+layer/radii.x);
    float3 lateral=normalize(cross(float3(0,1,0),knot));
    float3 radial=cross(knot,lateral);
    float2 disk=float2(dot(unit,lateral),dot(unit,radial));
    disk*=rsqrt(max(1.e-8,2*(1.+dot(unit,knot))));
    float3 offsetG=bundle*(lateral*disk.x+radial*disk.y);
    float3 prev=root.xyz;
    float h=simG.x;
    [loop]for(uint j=0;j<=n;j++){
        uint indexG=seg+f+j;
        float3 x=root.xyz;
        float3 oldWorld=x;
        if(j>0&&j<=tied){
            float u=float(j)/tied;
            float3 arc=unit*cos(angle*u)+tangent*sin(angle*u);
            x=arc*radii+arc*(layer*u+bundle*u*u)+offsetG*u;
            if(accessoryG.x>0)x=bodyG(x,layer*u,radii,radius);
            oldWorld=x;
        }else if(j>0){
            bool reset=temporal.z!=0;
            float3 pred=prev,old=prev;
            [branch]if(!reset){
                MotionG state=motionG[indexG];
                old=state.current.xyz;
                float3 v=(state.current.xyz-state.previous.xyz)*simG.y;
                // No artificial strand velocity ceiling.
                pred=old+v+down*(9.81*h*h);
            }
            float3 d=pred-prev;
            if(reset){
                float3 q=prev/radii;
                float3 normalG=scalpNormalG(prev,safeG(q/radii,-down));
                d=down;
                if(dot(q,q)<1.35)d-=normalG*min(0.,dot(d,normalG));
            }
            // Preserve the initialized root brushing during subsequent integration.
            // Reuse the existing root transition profile; no new stiffness coefficient.
            if(tied==0&&j*ds<.11&&start.y>.52){
                float fade=(1-j*ds/.11)*saturate((start.y-.52)*3);
                // Parting uses the existing side-head landmark as a scale.
                float partG=(.089-.074)/.089;
                float sideG=start.x<partG?-1.:1.;
                float3 normalG=scalpNormalG(prev,safeG(prev/(radii*radii),-down));
                float3 brushG=float3(sideG,0,.84+abs(start.x));
                brushG-=normalG*dot(brushG,normalG);
                d=lerp(d,safeG(brushG,d),fade);
            }
            x=prev+safeG(d,down)*ds;
            float3 freeG=x;
            x=bodyG(x,layer*saturate(j*ds*25),radii,radius);
            // Dissipate sliding at contacts without pumping displacement into velocity.
            float3 push=x-freeG;
            if(labC.w&&!reset&&dot(push,push)>0){
                float3 normalC=safeG(push,-down);
                float3 slide=x-old;
                slide-=normalC*dot(normalC,slide);
                x=bodyG(x-slide*min(1.,length(push)/max(length(slide),1.e-8)),layer*saturate(j*ds*25),radii,radius);
            }
            x=cranialSegmentG(prev,x,radius);
            float3 displacement=x-old;
            restingG=restingG&&dot(displacement,displacement)<=radius*radius;
            oldWorld=reset?x:old+(x-pred);
        }
        if(temporal.w!=0){
            MotionG nextG;
            nextG.current=float4(x,0);
            nextG.previous=float4(oldWorld,0);
            motionG[indexG]=nextG;
        }else x=motionG[indexG].current.xyz;
        prev=x;
        // Apply the weave once to the integrated centreline, never to the next velocity.
        if(labD.y&&j>tied&&(style==2||style==3)){
            float u=float(j-tied)/(n-tied);
            float phaseG=2.094395*(f%3);
            float angleG=15*u+phaseG;
            float3 weaveG=float3(.009*sin(angleG),0,.005*sin(2*angleG));
            x=bodyG(x+weaveG*(1-.55*u),layer*saturate(j*ds*25),radii,radius);
        }
        float r=radius*(labC.z*.01)*(1-.78*smoothstep(.76,1.,float(j)/n));
        lo=min(lo,x-r);hi=max(hi,x+r);
        emitG(seg,f,j,n,float4(x,r));
    }
    motionG[baseG].current.w=restingG?1.f:0.f;
 }
 [unroll]for(uint c=0;c<3;c++){
    InterlockedMin(boundsG[6*region+c],orderedG(lo[c]));
    InterlockedMax(boundsG[6*region+3+c],orderedG(hi[c]));
 }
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
 bool detail=false;
 float enter=1.e20,leave=0;
 [unroll]for(uint b=0;b<8;b++){
    if(boundsG[6*b]>boundsG[6*b+3])continue;
    float3 lo=(boundG(6*b)-o)*invD, hi=(boundG(6*b+3)-o)*invD;
    float3 a=min(lo,hi),z=max(lo,hi);
    float t0=max(.001,max(a.x,max(a.y,a.z))),t1=min(z.x,min(z.y,z.z));
    if(t0<t1&&(b>=6||labD.z!=0)){detail=detail||b>=6;enter=min(enter,t0);leave=max(leave,t1);}
 }
 primaryOut[addr]=uint2(0,0);
 if(enter>=leave&&labA.x==0)return;
 if(enter<leave&&!detail&&labC.y>1&&any(id.xy%max(1u,labC.y)!=0)){
    primaryOut[addr]=uint2(0x20000000u,0);return;
 }
 // Reversed depth. Use the farthest covered sample to preserve silhouette edges.
 float zScene=1.;
 [branch] if(temporal.x==1)zScene=opaqueZ.Load(int4(id,0));
 else for(uint s=0;s<temporal.x;s++)zScene=min(zScene,opaqueMS.Load(int3(id),s));
 if(zScene>0){
    float2 uv=(float2(id.xy)+.5)/float2(extent.xy);
    float4 world=mul(float4(uv*float2(2,-2)+float2(-1,1),zScene,1),invProj[id.z]);
    if(world.w>1.e-8)leave=min(leave,dot(world.xyz/world.w-r.Origin,r.Direction)+.00025);
 }
 primaryOut[addr]=uint2(0,asuint(zScene));
 if(enter>=leave)return;
 r.TMin=enter;r.TMax=leave;
 RayQuery<RAY_FLAG_FORCE_OPAQUE> q;
 q.TraceRayInline(groom,labC.x&&!detail?RAY_FLAG_ACCEPT_FIRST_HIT_AND_END_SEARCH:0,255,r);while(q.Proceed()){}
 if(q.CommittedStatus()==COMMITTED_NOTHING)return;
 if(!labD.z&&q.CommittedPrimitiveIndex()<1344976)return;
 primaryOut[addr]=uint2(q.CommittedPrimitiveIndex()+1,asuint(q.CommittedRayT()));
}
// Bit 31 marks self-shadow, bit 30 a shadow on opaque scene geometry.
[numthreads(8,8,1)]
void GroomShadow(uint3 id:SV_DispatchThreadID){
 if(any(id>=extent.xyz))return;
 uint addr=addressG(id.xy,id.z);
 uint2 recordG=primaryOut[addr];
 if(recordG.x==0u){
    if(!labA.x)return;
    float depthG=asfloat(recordG.y);
    if(depthG<=0)return;
    float2 ndcG=(float2(id.xy)+.5)/float2(extent.xy)*float2(2,-2)+float2(-1,1);
    float4 posG=mul(float4(ndcG,depthG,1),invProj[id.z]);
    if(posG.w<=0)return;
    float3 receiver=posG.xyz/posG.w;
    float3 lightRay=lamp.xyz-receiver;
    float maxT=length(lightRay);
    if(maxT<=.00032)return;
    float3 rayDir=lightRay/maxT;
    float3 originG=localG(receiver-float3(frameRows[0].w,frameRows[1].w,frameRows[2].w));
    float3 dirG=localG(rayDir);
    if(labA.x==1){
        // One swept sphere footprint for the crown, no secondary traversal.
        float3 axes=simG.z*float3(.089,.119,.108)+.011;
        float3 a=originG/axes,b=dirG/axes;
        float3 nearG=a+b*clamp(-dot(a,b)/dot(b,b),0.,maxT);
        if(dot(nearG,nearG)<1&&dot(a,b)<0)primaryOut[addr]=uint2(0x40000000u,recordG.y);
        return;
    }
    float3 inverseG=rcp(dirG+step(abs(dirG),1.e-10)*1.e-8);
    float beginG=maxT,endG=0;
    [unroll]for(uint b=0;b<6;b++){
        if(boundsG[6*b]>boundsG[6*b+3])continue;
        float3 a=(boundG(6*b)-originG)*inverseG,z=(boundG(6*b+3)-originG)*inverseG;
        float3 mn=min(a,z),mx=max(a,z);
        float t0=max(.00032,max(mn.x,max(mn.y,mn.z))),t1=min(maxT,min(mx.x,min(mx.y,mx.z)));
        if(t0<t1){beginG=min(beginG,t0);endG=max(endG,t1);}
    }
    if(beginG>=endG)return;
    RayDesc castG;
    castG.Origin=receiver;castG.Direction=rayDir;castG.TMin=beginG;castG.TMax=endG;
    RayQuery<RAY_FLAG_FORCE_OPAQUE|RAY_FLAG_ACCEPT_FIRST_HIT_AND_END_SEARCH> blocker;
    blocker.TraceRayInline(groom,0,255,castG);while(blocker.Proceed()){}
    if(blocker.CommittedStatus()!=COMMITTED_NOTHING)primaryOut[addr]=uint2(0x40000000u,recordG.y);
    return;
 }
 if(!labA.y||recordG.x>1347120u)return;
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
 [branch] if(clearG==2){
    uint zoom=max(1u,min(extent.x,extent.y)/512u);
    int2 at=int2(px)-int2(extent.x/4,extent.y/3);
    if(any(at<0)||any(at>=int(zoom)*int2(32*5,20*8)))discard;
    uint2 cell=uint2(max(at,0))/zoom;
    uint idx=min(639u,(cell.y/8)*32+cell.x/5);
    uint bits=asuint(guides[idx/4][idx%4]);
    uint shiftG=min(23u,4*(cell.y%8)+cell.x%5);
    bool ink=cell.x%5<4&&cell.y%8<6&&((bits>>(23-shiftG))&1u)!=0;
    OutputG hudG;hudG.depth=1;
    hudG.color=float4(ink?float3(.65,1,.76):float3(.006,.012,.019),1);
    return hudG;
 }
 uint2 sampleG=primaryIn[addressG(safePixel,eye)];
 if(sampleG.x==0x20000000u){
    uint strideG=max(1u,labC.y);
    safePixel-=safePixel%strideG;
    sampleG=primaryIn[addressG(safePixel,eye)];
    if((sampleG.x&0x7fffffffu)>1344976u)discard;
 }
 uint segmentId=sampleG.x&0x7fffffffu;
 OutputG miss=(OutputG)0;
 if(clearG!=0){
    if(sampleG.x!=0x40000000u||any(px>=extent.xy)||eye!=f.view)discard;
    miss.color=float4(0,0,0,1.-.39);
    miss.depth=asfloat(sampleG.y);
    return miss;
 }
 if(any(px>=extent.xy)||f.view!=eye||segmentId==0u||segmentId>1347120u){
    discard;
    return miss;
 }
 uint i=clamp(segmentId,1u,1347120u)-1u;
 uint fibre=i<827696?i/16:i<1344976?51731+(i-827696)/40:64663+(i-1344976)/4;
 uint k=extent.w!=0 ? i+fibre : 2u*i;
 float3 v=-directionG(safePixel,eye);
 float3 hit=eyes[eye].xyz-v*asfloat(sampleG.y);
 float4 clipPos=mul(float4(hit,1),viewProj[eye]);
 if(!all(isfinite(clipPos))||clipPos.w<=0||clipPos.z<0||clipPos.z>clipPos.w){discard;return miss;}
 bool fineG=fibre>=64663;
 // Scalp fibres share the existing uniform dye mode to avoid subpixel colour switching.
 float hue=(labB.z||fineG)?randomG(fibre+837):.5;
 float3 dye=lerp(float3(.037,.012,.006),float3(.266,.112,.044),hue*hue*hue);
 if(fineG)dye*=.45;
 float vis=(sampleG.x&0x80000000u)!=0u?.39:1.;
 OutputG result;result.depth=clipPos.z/clipPos.w;
 [branch] if(!labA.z&&!fineG){result.color=float4(dye*vis,1);return result;}
 float3 axis=endpoints[k+1].xyz-endpoints[k].xyz;
 float3 t=float3(dot(axis,frameRows[0].xyz),dot(axis,frameRows[1].xyz),dot(axis,frameRows[2].xyz));
 t*=rsqrt(max(dot(t,t),1.e-16));
 float3 l=normalize(lamp.xyz-hit);
 float tl=dot(t,l),tv=dot(t,v);
 float sinL=sqrt(saturate(1-tl*tl));
 [branch] if(!fineG&&!labA.w&&!labB.x&&!labB.y){result.color=float4(dye*(.22+.72*sinL*vis),1);return result;}
 float az=clamp((dot(l,v)-tl*tv)*rsqrt(max(.0001,(1-tl*tl)*(1-tv*tv))),-1.,1.);
 float nh=(tl+tv)*.5;
 // Approximate longitudinal reflection, transmission and coloured internal reflection.
 float refl=0,through=0,glint=0;
 [branch] if(labA.w||fineG)refl=exp(-115*(nh-.072)*(nh-.072))*sqrt(saturate(.5+.5*az));
 [branch] if(labB.x||fineG)through=exp(-32*(nh+.036)*(nh+.036))*pow(saturate(.5-.5*az),3);
 [branch] if(labB.y||fineG)glint=exp(-48*(nh+.105)*(nh+.105))*(.65+.35*az);

 float3 light=(dye*(.72+.65*glint)+sqrt(dye)*through*.43+float3(.18,.136,.092)*refl)*sinL;
 result.color=float4(.22*dye+light*vis,1);return result;
}
