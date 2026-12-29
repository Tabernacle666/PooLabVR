struct RootH { uint3 v; uint guide; float u,w,diameter,drop; };
struct SkinH {float3 p,n;float2 uv,uv1;};
struct TriH {float4 a,b,c,pa,pb,pc;};
struct NodeH {float3 p;uint contact;float3 velocity;float load;};
struct BoxH {float4 lo,hi;};
StructuredBuffer<SkinH> skinH:register(t0);
StructuredBuffer<float3> handsH:register(t1);
StructuredBuffer<uint4> sourceH:register(t2);
StructuredBuffer<RootH> guidesH:register(t3);
StructuredBuffer<RootH> rootsH:register(t4);
StructuredBuffer<NodeH> stateH:register(t5);
RWStructuredBuffer<BoxH> boxH:register(u0);
RWStructuredBuffer<TriH> triH:register(u1);
RWStructuredBuffer<NodeH> storeH:register(u2);
RWStructuredBuffer<uint> eventsH:register(u3);
cbuffer FrameH:register(b0){
    row_major float4x4 vpH[4],gloveH[2];
    float4 eyeH[4],positionH,extentH;
    uint4 firstH,configH,countsH,landmarksH;
    float4 physicsH;
};
cbuffer LayerH:register(b1){uint layerH;}
float3 unitH(float3 v,float3 fallback){
    float d=dot(v,v);return d>0?v*rsqrt(d):fallback;
}
float3 rootH(RootH r){
    float3 a=skinH[r.v.x].p;
    return positionH.xyz+a+(skinH[r.v.y].p-a)*r.u+(skinH[r.v.z].p-a)*r.w;
}
float3 surfaceH(uint k,uint part){
    if(part<3)return skinH[k+firstH[part]].p+positionH.xyz;
    return mul(float4(handsH[k],1),gloveH[part-3]).xyz;
}
[numthreads(64,1,1)]
void HairFaces(uint3 id:SV_DispatchThreadID){
    uint k=id.x;if(k<4)eventsH[k]=0;
    if(k>=countsH.x)return;
    BoxH b;b.lo=3.402823466e+38F;b.hi=-b.lo;
    if(k<countsH.y){
        uint4 src=sourceH[k];
        uint bit=1u<<(max(3u,src.w)-3);
        if(src.w<3||(firstH.w&bit)!=0){
            TriH t;
            t.a=float4(surfaceH(src.x,src.w),src.w);t.b=float4(surfaceH(src.y,src.w),0);
            t.c=float4(surfaceH(src.z,src.w),0);
            t.pa=t.a;t.pb=t.b;t.pc=t.c;
            if(configH.x==0&&(src.w<3||(configH.y&bit)!=0)){
                TriH old=triH[k];t.pa=old.a;t.pb=old.b;t.pc=old.c;
            }
            triH[k]=t;
            b.lo=min(min(t.a,t.pa),min(min(t.b,t.pb),min(t.c,t.pc)));
            b.hi=max(max(t.a,t.pa),max(max(t.b,t.pb),max(t.c,t.pc)));
        }
    }
    boxH[countsH.x+k]=b;
}
[numthreads(64,1,1)]
void HairParents(uint3 id:SV_DispatchThreadID){
    if(id.x>=layerH)return;
    uint k=id.x+layerH;
    BoxH a=boxH[k*2],b=boxH[k*2+1];
    a.lo=min(a.lo,b.lo);a.hi=max(a.hi,b.hi);boxH[k]=a;
}
uint nextH(uint k){
    uint climb=firstbitlow(~k);
    uint parent=k>>climb;
    return parent==0?0u:parent+1u;
}
bool insideH(float3 p,float3 a,float3 b,float3 c,float3 n){
    return dot(cross(b-a,p-a),n)>=0&&dot(cross(c-b,p-b),n)>=0&&dot(cross(a-c,p-c),n)>=0;
}
struct ContactH {float3 n,move;float push;uint hand;};
ContactH collideH(float3 past,float3 from,float3 x,float radius){
    ContactH h=(ContactH)0;
    float3 lo=min(past,min(from,x))-radius,hi=max(past,max(from,x))+radius;
    uint k=1;
    [loop]while(k!=0){
        BoxH b=boxH[k];
        if(any(hi<b.lo.xyz)||any(lo>b.hi.xyz)){k=nextH(k);continue;}
        if(k<countsH.x){k*=2;continue;}
        TriH t=triH[k-countsH.x];k=nextH(k);
        float3 a=t.a.xyz,d=t.b.xyz,e=t.c.xyz;
        float3 normal=unitH(cross(d-a,e-a),0);
        if(!any(normal))continue;
        float3 move=((a-t.pa.xyz)+(d-t.pb.xyz)+(e-t.pc.xyz))/3;
        float3 p=past+move;
        if(t.a.w>=3&&dot(p-a,normal)<0)normal=-normal;
        float depth=radius-dot(x-a,normal);
        if(depth<=h.push)continue;
        float oldSide=dot(p-a,normal);
        float side=dot(from-a,normal);
        bool hit=false;
        if(oldSide>=0){
            float f=max(oldSide-radius,0);
            hit=insideH(lerp(p,x,f/(f+depth)),a,d,e,normal);
        }
        if(!hit&&side>=0){
            float f=max(side-radius,0);
            hit=insideH(lerp(from,x,f/(f+depth)),a,d,e,normal);
        }
        if(hit){h.push=depth;h.n=normal;h.move=move;h.hand=t.a.w>=3?1u:0u;}
    }
    return h;
}
uint packH(float3 v){
    uint3 bits=uint3(round(saturate(v*.5+.5)*1023));
    return bits.x|(bits.y<<10)|(bits.z<<20);
}
float3 unpackH(uint packed){
    return (float3(uint3(packed,packed>>10,packed>>20)&1023)/1023)*2-1;
}
#define HAIR_POINTS 38
groupshared float3 positionsH[HAIR_POINTS];
groupshared float3 beforeH[HAIR_POINTS];
groupshared float3 bendsH[HAIR_POINTS];
groupshared float lengthsH[HAIR_POINTS];
[numthreads(HAIR_POINTS,1,1)]
void HairSolve(uint3 group:SV_GroupID,uint j:SV_GroupIndex){
    RootH r=guidesH[group.x];
    uint index=group.x*HAIR_POINTS+j;
    float3 root=rootH(r);
    float3 a=skinH[r.v.x].p,b=skinH[r.v.y].p,c=skinH[r.v.z].p;
    float3 normal=unitH(cross(b-a,c-a),float3(0,1,0));
    float wet=(configH.w&2)!=0?1:0;
    float g=physicsH.y,rho=physicsH.z*(1+.30*wet),E=physicsH.w;
    float length0=r.drop*physicsH.x;
    float ds=length0/(HAIR_POINTS-1),dt=extentH.z;
    float diameter=r.diameter;
    float3 x,prev;
    if(configH.x!=0){
        float3 left=skinH[firstH.x+landmarksH.x].p,right=skinH[firstH.x+landmarksH.y].p;
        float3 side=unitH(right-left,float3(1,0,0));
        float3 rear=skinH[firstH.x+landmarksH.w].p-skinH[firstH.x+landmarksH.z].p;
        float3 parted=dot(root-positionH.xyz-(right+left)*.5,side)<0?-side:side;
        float3 back=unitH(rear-side*dot(rear,side),float3(0,0,1));
        float3 comb=unitH(normal+parted+back,parted);
        float3 axis=unitH(float3(comb.x,0,comb.z),parted);
        float turn=length(right-left)*.5;
        float start=atan2(comb.y,length(comb.xz));
        float arc=(start+1.57079632679)*turn;
        float along=j*ds,theta=start-min(along,arc)/turn;
        x=root+axis*turn*(sin(start)-sin(theta));
        x.y+=turn*(cos(theta)-cos(start));
        float tail=max(0.,along-arc);
        float3 behind=skinH[firstH.x+landmarksH.w].p+positionH.xyz;
        float3 path=back*max(0.,dot(behind-x,back)+turn);
        path.y=min(0.,positionH.y+extentH.w-x.y);
        float span=length(path);
        x+=unitH(path,0)*min(span,tail);
        x.y-=max(0.,tail-span);
        prev=x;
    }else{
        NodeH old=storeH[index];prev=old.p;
        float3 air=(configH.w&1)!=0?float3(0,0,positionH.w):0;
        float3 v=old.velocity-float3(0,g*dt,0);
        float3 rel=v-air;
        float drag=2*1.225/(3.14159265*rho*diameter);
        v=air+rel/(1+dt*drag*length(rel));
        x=prev+v*dt;
    }
    positionsH[j]=j==0?root:x;
    beforeH[j]=prev;
    lengthsH[j]=0;bendsH[j]=0;
    GroupMemoryBarrierWithGroupSync();
    ContactH block=(ContactH)0;
    if(j>0)block=collideH(prev,positionsH[j-1],x,diameter*.5);
    GroupMemoryBarrierWithGroupSync();
    float3 surface=x+block.n*block.push;
    float reaction=0;
    if(dt>0){
        float stretch=rho*ds*ds/(E*dt*dt);
        float bend=16*stretch*ds*ds/(diameter*diameter);
        [loop]for(uint sweep=0;sweep<(HAIR_POINTS+1)/2;sweep++){
            [unroll]for(uint color=0;color<3;color++){
                if(j>0&&j+1<HAIR_POINTS&&j%3==color){
                    float freeA=j==1?0:1;
                    float3 second=positionsH[j-1]-2*positionsH[j]+positionsH[j+1];
                    float3 dl=(-second-bend*bendsH[j])/(freeA+5+bend);
                    bendsH[j]+=dl;
                    if(j!=1)positionsH[j-1]+=dl;
                    positionsH[j]-=2*dl;positionsH[j+1]+=dl;
                }
                GroupMemoryBarrierWithGroupSync();
            }
            [unroll]for(uint parity=0;parity<2;parity++){
                if(j>0&&(j&1)==parity){
                    float3 edge=positionsH[j]-positionsH[j-1];
                    float freeA=j==1?0:1;
                    float dl=(ds-length(edge)-stretch*lengthsH[j])/(1+freeA+stretch);
                    lengthsH[j]+=dl;
                    float3 dx=unitH(edge,normal)*dl;
                    if(j!=1)positionsH[j-1]-=dx;
                    positionsH[j]+=dx;
                }
                GroupMemoryBarrierWithGroupSync();
            }
            if(block.push>0){
                float pressure=max(0.,reaction+dot(surface-positionsH[j],block.n));
                positionsH[j]+=(pressure-reaction)*block.n;
                reaction=pressure;
            }
            GroupMemoryBarrierWithGroupSync();
        }
    }
    float3 result=positionsH[j];
    NodeH next=(NodeH)0;
    if(j>0){
        float3 from=positionsH[j-1];
        ContactH hit=collideH(beforeH[j],from,result,diameter*.5);
        if(hit.push>0||reaction>0){
            result+=hit.n*hit.push;
            if(hit.push==0)hit=block;
            else reaction+=hit.push;
            float3 relative=result-prev-hit.move;
            float3 slip=relative-hit.n*dot(relative,hit.n);
            float mu=dot(slip,result-from)>0?.14:.23;
            result-=unitH(slip,0)*min(length(slip),mu*reaction);
            InterlockedAdd(eventsH[hit.hand],1);
            InterlockedAdd(eventsH[length(slip)<=mu*reaction?2:3],1);
            next.contact=packH(hit.n);next.load=reaction;
        }
    }
    next.p=result;
    next.velocity=dt>0?(result-prev)/dt:0;
    storeH[index]=next;
}
struct RasterH {float4 pos:SV_Position;float4 color:COLOR0;};
RasterH HairVS(uint v:SV_VertexID,uint instance:SV_InstanceID,uint eye:SV_ViewID){
    RasterH o=(RasterH)0;
    RootH r=rootsH[instance];
    if((r.guide&configH.z)==0){o.pos=float4(0,0,-1,1);return o;}
    uint j=v/2,idx=(r.guide&0x1fffffff)*HAIR_POINTS+j;
    NodeH s=stateH[idx];
    float3 guideRoot=stateH[idx-j].p;
    float3 offset=rootH(r)-guideRoot;
    if(s.contact!=0){
        float3 n=unpackH(s.contact);
        offset-=min(dot(offset,n),0)*n;
    }
    if((configH.w&2)!=0)offset*=1-float(j)/(HAIR_POINTS-1);
    float3 p=s.p+offset;
    float3 tangent=unitH(stateH[idx+(j+1<HAIR_POINTS?1:0)].p-stateH[idx-(j>0?1:0)].p,float3(0,-1,0));
    float3 side=unitH(cross(tangent,eyeH[eye].xyz-p),float3(1,0,0));
    float4 center=mul(float4(p,1),vpH[eye]);
    float4 edge=mul(float4(side*r.diameter*.5,0),vpH[eye]);
    if(center.w==0){o.pos=float4(0,0,-1,1);return o;}
    float width=length((edge.xy-center.xy*(edge.w/center.w))*extentH.xy)/abs(center.w);
    o.pos=center+edge*((v&1)?1:-1)/(width>0?saturate(width):1);
    float3 palette[4]={float3(48,25,17),float3(55,32,22),float3(68,39,28),float3(83,46,29)};
    float3 tint=pow(palette[instance%4]/255.,2.2);
    float3 light=normalize(float3(-1.35,2.99,3.18)-p);
    float cosine=dot(tangent,light);
    float diffuse=sqrt(saturate(1-cosine*cosine));
    o.color=float4(tint*(1+float3(1,.83,.67)*diffuse),saturate(width));
    return o;
}
float4 HairPS(RasterH f):SV_Target0{return f.color;}
