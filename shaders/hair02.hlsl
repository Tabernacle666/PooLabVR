struct RootH { uint3 v; uint guide; float u,w,diameter,drop; };
struct SkinH {float3 p,n;float2 uv,uv1;};
struct TriH {float4 a,b,c,move;};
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
    float4 physicsH,padBoundsH,groundH;
    uint4 fabricH;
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
    if(part>=5)return skinH[k+fabricH[part-5]].p+positionH.xyz;
    return mul(float4(handsH[k],1),gloveH[part-3]).xyz;
}
[numthreads(64,1,1)]
void HairFaces(uint3 id:SV_DispatchThreadID){
    uint k=id.x;if(k<9)eventsH[k]=0;
    if(k>=countsH.x)return;
    // Sweep in a translating frame anchored to the scalp. The initial pose
    // has no history. Slot zero is unused by the binary tree (root at one).
    float3 drift=0;
    if(configH.x==0)drift=rootH(guidesH[0])-storeH[0].p;
    if(k==0){BoxH motion;motion.lo=motion.hi=float4(drift,0);boxH[0]=motion;}
    BoxH b;b.lo=3.402823466e+38F;b.hi=-b.lo;
    if(k<countsH.y){
        uint4 src=sourceH[k];
        uint bit=1u<<src.w;
        if((firstH.w&bit)!=0){
            TriH t;
            t.a=float4(surfaceH(src.x,src.w),src.w);t.b=float4(surfaceH(src.y,src.w),0);
            t.c=float4(surfaceH(src.z,src.w),0);
            t.move=0;
            if(configH.x==0&&(configH.y&bit)!=0){
                TriH old=triH[k];
                t.move=((t.a-old.a)+(t.b-old.b)+(t.c-old.c))/3;
            }
            triH[k]=t;
            // Use exactly the centroid displacement used by the narrow phase.
            float4 relative=float4(drift-t.move.xyz,0);
            b.lo=min(t.a,min(t.b,t.c))+min(relative,0);
            b.hi=max(t.a,max(t.b,t.c))+max(relative,0);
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
float floorH(float3 x){
    if(all(abs(x.xz-padBoundsH.xy)<=padBoundsH.zw))return groundH.x;
    return all(abs(x.xz)<=groundH.zw)?groundH.y:-3.402823466e+38F;
}
struct ContactH {float3 n,move;float push;uint eventId;};
ContactH collideH(float3 past,float3 from,float3 x,float radius){
    ContactH h=(ContactH)0;
    // Prefer time of entry to depth behind an infinite plane. A segment test
    // catches crossings between samples when the point itself has not crossed.
    float first=2;
    float3 start=past+boxH[0].lo.xyz;
    float3 lo=min(start,min(from,x))-radius,hi=max(start,max(from,x))+radius;
    uint k=1;
    [loop]while(k!=0){
        BoxH b=boxH[k];
        if(any(hi<b.lo.xyz)||any(lo>b.hi.xyz)){k=nextH(k);continue;}
        if(k<countsH.x){k*=2;continue;}
        TriH t=triH[k-countsH.x];k=nextH(k);
        float3 a=t.a.xyz,d=t.b.xyz,e=t.c.xyz;
        float3 winding=unitH(cross(d-a,e-a),0);
        if(!any(winding))continue;
        float3 move=t.move.xyz;
        float3 p=past+move;
        float3 normal=t.a.w>=3&&dot(p-a,winding)<0?-winding:winding;
        float depth=radius-dot(x-a,normal);
        if(depth<=0)continue;
        float oldSide=dot(p-a,normal);
        float side=dot(from-a,normal);
        float at=2;
        if(oldSide>=0){
            float f=max(oldSide-radius,0);
            float time=f/(f+depth);
            if(time<first&&insideH(lerp(p,x,time),a,d,e,winding))at=time;
        }
        if(at==2&&side>=0&&first>1){
            float f=max(side-radius,0);
            float time=f/(f+depth);
            if(1+time<first&&insideH(lerp(from,x,time),a,d,e,winding))at=1+time;
        }
        if(at<first){
            first=at;h.push=depth;h.n=normal;h.move=move;h.eventId=t.a.w>=5?8u:t.a.w>=3?1u:0u;
        }
    }
    return h;
}
// Multipliers are displacements (the nodes have equal mass), local to this
// time step. Project the accumulated tangent onto the Coulomb disk. Repeating
// a sweep cannot spend the same friction impulse again.
struct ReactionH {float normal;float3 tangent;bool sliding;};
void supportH(inout float3 p,float3 prev,float3 axis,float3 n,float gap,inout ReactionH r){
    float pressure=max(0.,r.normal+gap);
    float3 relative=p-prev;
    float3 slip=relative-n*dot(relative,n)-r.tangent;
    float mu=dot(slip,axis)>0?.14:.23;
    float bound=mu*pressure;
    float3 friction=-slip;
    float slip2=dot(slip,slip);
    r.sliding=slip2>bound*bound;
    if(r.sliding)friction*=bound*rsqrt(slip2);
    p+=n*(pressure-r.normal)+(friction-r.tangent);
    r.normal=pressure;
    r.tangent=friction;
}
void groundSupportH(inout float3 p,float3 prev,float3 axis,float radius,inout ReactionH r){
    float gap=floorH(p)+radius-p.y;
    if(gap>0||r.normal>0)supportH(p,prev,axis,float3(0,1,0),gap,r);
}
void recordH(uint id,ReactionH r){
    InterlockedAdd(eventsH[id],1);
    InterlockedAdd(eventsH[r.sliding?3:2],1);
}
// Closest point on the link sphere on the free side of the contact plane.
// If the plane is unreachable, keep the link intact and point toward it.
float3 limitH(float3 parent,float3 target,float ds,float3 n,float3 surface){
    float3 u=unitH(target-parent,float3(0,-1,0));
    float h=dot(surface-parent,n);
    float cosN=dot(u,n);
    if(ds*cosN<h){
        float t=clamp(h/ds,-1.,1.);
        float3 axis=abs(n.y)<abs(n.x)?float3(0,1,0):float3(1,0,0);
        float3 along=unitH(cross(n,cross(u,n)),unitH(cross(n,axis),float3(0,0,1)));
        u=n*t+along*sqrt(saturate(1-t*t));
    }
    return parent+ds*u;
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
groupshared uint lastStickH;
groupshared float3 rootStepH;
groupshared float3 contactH[HAIR_POINTS];
groupshared float3 anchorsH[HAIR_POINTS];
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
    // Only the follicle is kinematic. Use the predicted world-space motion
    // of each other point, including during fast rotations of the head.
    if(j==0){rootStepH=root-prev;lastStickH=0;}
    positionsH[j]=j==0?root:x;
    lengthsH[j]=0;bendsH[j]=0;
    GroupMemoryBarrierWithGroupSync();
    ContactH block=(ContactH)0;
    float3 axis=0;
    if(j>0){
        axis=x-positionsH[j-1];
        block=collideH(prev,positionsH[j-1],x,diameter*.5);
    }
    GroupMemoryBarrierWithGroupSync();
    float3 surface=x+block.n*block.push;
    ReactionH meshReaction=(ReactionH)0,groundReaction=(ReactionH)0;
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
            if(j>0){
                float3 p=positionsH[j];
                if(block.push>0)supportH(p,prev+block.move,axis,block.n,dot(surface-p,block.n),meshReaction);
                groundSupportH(p,prev,axis,diameter*.5,groundReaction);
                positionsH[j]=p;
            }
            GroupMemoryBarrierWithGroupSync();
        }
    }
    float3 result=positionsH[j];
    ContactH hit=(ContactH)0;
    NodeH next=(NodeH)0;
    if(j>0){
        float3 from=positionsH[j-1];
        // A moving triangle and the ground can support the same point.
        // Resolve contacts first encountered during the constraint solve.
        hit=collideH(prev,from,result,diameter*.5);
        if(hit.push>0){
            // A residual penetration needs a normal correction only.
            if(meshReaction.normal>0){result+=hit.n*hit.push;meshReaction.normal+=hit.push;}
            else supportH(result,prev+hit.move,axis,hit.n,hit.push,meshReaction);
        }else if(meshReaction.normal>0)hit=block;
        groundSupportH(result,prev,axis,diameter*.5,groundReaction);
        if(meshReaction.normal>0)recordH(hit.eventId,meshReaction);
        if(groundReaction.normal>0)recordH(4,groundReaction);
        next.load=meshReaction.normal+groundReaction.normal;
    }
    GroupMemoryBarrierWithGroupSync();
    positionsH[j]=result;
    anchorsH[j]=result;
    contactH[j]=meshReaction.normal>0?hit.n:groundReaction.normal>0?float3(0,1,0):0;
    bool sticking=(meshReaction.normal>0&&!meshReaction.sliding)||(groundReaction.normal>0&&!groundReaction.sliding);
    if(dt>0&&sticking)InterlockedMax(lastStickH,j);
    GroupMemoryBarrierWithGroupSync();
    // A finite number of parallel XPBD sweeps does not guarantee arc length.
    // Start at the last sticking point and return compression along the
    // supported span toward the free joints. A sliding tip stays free.
    // A straight projection from the follicle would slide even a resting tip.
    // Keep the original support planes and error measurements throughout.
    if(j==0){
        float3 parent=root,prior=root;
        float before=0,after=0;
        [loop]for(uint k=lastStickH;k>1;k--){
            if(any(contactH[k])){
                float3 target=positionsH[k-1];
                float3 edge=target-positionsH[k];
                if(dot(edge,edge)<ds*ds)
                    positionsH[k-1]=limitH(positionsH[k],target,ds,contactH[k-1],anchorsH[k-1]);
            }
        }
        [loop]for(uint link=1;link<HAIR_POINTS;link++){
            float3 target=positionsH[link];
            before=max(before,abs(length(anchorsH[link]-prior)-ds));
            prior=anchorsH[link];
            // With slack, bend the joint instead of pushing the next point
            // away. The two link spheres meet in a circle about the chord.
            float3 joint=target;
            float3 edge=target-parent;
            if(link<lastStickH&&!any(contactH[link])&&dot(edge,edge)<ds*ds){
                float3 halfChord=(positionsH[link+1]-parent)*.5;
                float rr=ds*ds-dot(halfChord,halfChord);
                float3 radial=cross(halfChord,cross(edge,halfChord));
                if(rr>0&&any(radial))joint=parent+halfChord+unitH(radial,0)*sqrt(rr);
            }
            float3 fixedPos=limitH(parent,joint,ds,contactH[link],anchorsH[link]);
            float floorY=floorH(fixedPos)+diameter*.5;
            if(fixedPos.y<floorY){
                fixedPos=limitH(parent,fixedPos,ds,float3(0,1,0),float3(0,floorY,0));
                contactH[link]=float3(0,1,0);
            }
            after=max(after,abs(length(fixedPos-parent)-ds));
            positionsH[link]=fixedPos;
            parent=fixedPos;
        }
        InterlockedMax(eventsH[5],asuint(before));
        InterlockedMax(eventsH[6],asuint(after));
    }
    GroupMemoryBarrierWithGroupSync();
    result=positionsH[j];
    next.p=result;
    if(dt>0&&j==HAIR_POINTS-1)InterlockedMax(eventsH[7],asuint(length(result-prev)));
    if(j>0&&any(contactH[j]))next.contact=packH(contactH[j]);
    if(dt>0&&j>0){
        float3 travel=result-prev;
        float3 wall=hit.move;
        if(meshReaction.normal>0)travel-=hit.n*dot(travel-wall,hit.n);
        if(groundReaction.normal>0||result.y<=floorH(result)+diameter*.5)travel.y=0;
        // Bound momentum by incident motion along the allowed direction.
        // Only tension (negative distance multiplier) admits scalp motion.
        // The projection itself cannot supply an impulse.
        float3 dir=unitH(travel,0);
        float budget=max(0.,dot(x-prev,dir));
        if(meshReaction.normal>0)budget=max(budget,dot(wall,dir));
        if(lengthsH[j]<0)budget=max(budget,dot(rootStepH,dir));
        next.velocity=dir*(min(length(travel),budget)/dt);
    }
    storeH[index]=next;
}
struct RasterH {float4 pos:SV_Position;float4 color:COLOR0;nointerpolation float rank:TEXCOORD0;};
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
    // Expand only in the image plane. Never amplify clip depth or w at a
    // grazing angle, and leave behind-eye vertices for homogeneous clipping.
    float width=0;
    o.pos=center;
    if(center.w>0){
        float2 delta=edge.xy-center.xy*(edge.w/center.w);
        width=length(delta*extentH.xy)/center.w;
        if(width>0)o.pos.xy+=delta*((v&1)?1.:-1.)/saturate(width);
    }
    // One stable coverage rank per physical fibre, shared by both eyes.
    // Golden-ratio permutation, independent of pixels, time and head pose.
    o.rank=(float((instance*0x9e3779b9u)>>8)+.5)/16777216.;
    float3 palette[4]={float3(48,25,17),float3(55,32,22),float3(68,39,28),float3(83,46,29)};
    float3 tint=pow(palette[instance%4]/255.,2.2);
    float3 light=normalize(float3(-1.35,2.99,3.18)-p);
    float cosine=dot(tangent,light);
    float diffuse=sqrt(saturate(1-cosine*cosine));
    o.color=float4(tint*(1+float3(1,.83,.67)*diffuse),saturate(width));
    return o;
}
float4 HairPS(RasterH f):SV_Target0{
    // A covered sample owns its real depth. Uncovered samples leave BOTH
    // color and depth intact, including sky pixels and transparent glazing.
    clip(f.color.a-f.rank);
    return float4(f.color.rgb,1);
}
