// All positions are in metres, time in seconds. Triangles use per-vertex
// histories (including rotation and strain), never centroid velocities.
struct RootH { uint3 v; uint guide; float u,w,diameter,drop; };
struct SkinH {float3 p,n;float2 uv,uv1;};
struct TriH {float4 a,b,c,oldA,oldB,oldC;};
// At the root, velocity stores the material exit direction and gate
// stores the resting input state. Elsewhere gate is the incoming plane.
struct NodeH {float3 p;uint contact;float3 velocity;float load;float4 gate;};
struct BoxH {float3 lo,hi;};
// One BVH topology. The predictor queries the entire motion interval,
// the final nearest point and ear chord use only the current skin.
struct BoundsH {BoxH swept,skin;};
struct Pattern {uint4 bind;float3 offset;float w;float3 initial;float radius;};
struct Row {uint4 ids;float4 u,v;};
struct Particle {float3 p;float w;float3 v;float radius;float3 old;float contactInv;};
struct Patch {float mass,k,damping;uint part;float sharedWeight,sharedInverse;};
struct ChestPoint {uint vertex;float mass;float2 blend;};
StructuredBuffer<ChestPoint> tissueH:register(t15);
StructuredBuffer<float3> handsH:register(t1);
StructuredBuffer<uint4> sourceH:register(t2);
StructuredBuffer<RootH> guidesH:register(t3);
struct DrawRootH { uint3 v; uint id; float u,w; float2 dye; };
StructuredBuffer<DrawRootH> rootsH:register(t4);
StructuredBuffer<NodeH> stateH:register(t5);
StructuredBuffer<float4> clipPaths:register(t6);
struct ClipVertex {float4 p,n;};
StructuredBuffer<ClipVertex> clipMesh:register(t7);
StructuredBuffer<SkinH> finalSkin:register(t0);
// t0 is vertex skin for the attached groom and frame lights for HairCull.
struct ScalpLight {float4 positionRadius,colorPower,directionOuter,parameters;};
StructuredBuffer<ScalpLight> scalpLights:register(t0);
// GroomVS shares slots with the clip paths (compute) and mesh (ClipVS).
struct UpperLash {float3 shift,forward,up;};
StructuredBuffer<UpperLash> upperLashes:register(t6);
static const uint upperBase=5;
struct BrowSpan {uint3 v;float lo;float2 uv,rate,dir;float hi,depth;};
struct ShortRoot {uint3 v;uint part;float2 uv,dir;float extent,turn;float2 dye;};
StructuredBuffer<BrowSpan> browSpans:register(t7);
StructuredBuffer<ShortRoot> attached:register(t8);
struct FibreDetail {float2 phase,rate;float amplitude,aspect,grain,turn;};
StructuredBuffer<FibreDetail> rootDetails:register(t8);
StructuredBuffer<Patch> patches:register(t9);
StructuredBuffer<uint> adjacency:register(t10);
StructuredBuffer<uint4> population:register(t11);
struct ClothFace {uint3 ids;uint draw,surface;float plies;uint part,row;};
StructuredBuffer<ClothFace> clothFaces:register(t12);
RWStructuredBuffer<BoundsH> boxH:register(u0);
RWStructuredBuffer<TriH> triH:register(u1);
RWStructuredBuffer<NodeH> storeH:register(u2);
RWStructuredBuffer<uint> eventsH:register(u3);
RWStructuredBuffer<SkinH> skinH:register(u4);
RWStructuredBuffer<Particle> cloth:register(u5);
RWStructuredBuffer<uint> reaction:register(u6);
RWStructuredBuffer<Particle> body:register(u7);
// One D3D12_DRAW_ARGUMENTS followed by four uint4 blocks per fibre.
RWStructuredBuffer<uint4> drawList:register(u9);
StructuredBuffer<uint4> visible:register(t13);
uint visibleAt(uint instance){return 1+4*instance;}
// One prediction per guide node.
RWStructuredBuffer<float3> workH:register(u10);
cbuffer FrameH:register(b0){
    row_major float4x4 vpH[4],gloveH[2];
    float4 eyeH[4],positionH,extentH;
    uint4 firstH,configH,countsH,landmarksH;
    float4 physicsH,padBoundsH,groundH;
    uint4 fabricH; // scalp density, particle count, first bottom node, gauge change
    uint4 bases; // first compact vertex for each skin part, skin count
    uint4 clothTree; // leaf capacity, triangle count, reset cloth, body discontinuity
    float4 earLo,earHi; // mirrored head-space bounds, earLo.w = pinch reach
    float4 control; // index triggers, views, nominal fibre diameter in metres
    float2 browTravel; // metres along the two animated forehead tracks
    float hairLengthRatio,chestOmega;
    uint tissueCount,recordEvents;
    float chestDecay,gaugeScale;
    uint4 groom; // style, refit, points now, points before
    float4 colours[6],finishH; // variation, coherence, gloss, exposure multiplier
    ScalpLight scalpSun;
    uint localLights,hasSun;
    float skyAmbient,gaugeStep;
};
cbuffer Pass:register(b1){uint layerH,passH;}
#ifndef HAIR_GROUP
#define HAIR_GROUP 38
#endif
#define HAIR_POINTS groom.z
RootH physicalRoot(uint i){
    RootH r=guidesH[i];r.diameter*=gaugeScale;return r;
}
static const uint fitSamples=38;
uint clipStart(uint guide){return guide*fitSamples;}
uint clasp(uint guide,float ds){
    [branch]if(!groom.x)return HAIR_POINTS;
    float d=clipPaths[clipStart(guide)].w;
    // Never stretch a short strand to reach the barrette.
    return d>0&&d<=ds*(HAIR_POINTS-1)?max(2u,uint(ceil(d/ds))):HAIR_POINTS;
}
float3 unitH(float3 v,float3 fallback){
    float d=dot(v,v);return d>0?v*rsqrt(d):fallback;
}
float3 skinRootH(uint3 v,float u,float w){
    float3 a=skinH[v.x].p;
    return positionH.xyz+a+(skinH[v.y].p-a)*u+(skinH[v.z].p-a)*w;
}
float3 rootH(RootH r){return skinRootH(r.v,r.u,r.w);}
float3 drawRootH(DrawRootH r){return skinRootH(r.v,r.u,r.w);}
// One head in its moving scalp frame. Each plane of the support map
// encloses the sampled skin and both eyeballs. No ray parity or nearest
// triangle winding is needed inside the cranial volume.
StructuredBuffer<float4> headMapH:register(t14);
struct HeadFrame {float3 center,X,Y,Z;};
HeadFrame scalpFrame(float3 l,float3 r,float3 back){
    HeadFrame f;
    f.center=(l+r)*.5;
    f.X=normalize(r-l);f.Y=normalize(cross(back,f.X));f.Z=cross(f.X,f.Y);
    return f;
}
HeadFrame headFrameH(){
    return scalpFrame(positionH.xyz+skinH[firstH.x+landmarksH.x].p,
                      positionH.xyz+skinH[firstH.x+landmarksH.y].p,
                      skinH[firstH.x+landmarksH.w].p-skinH[firstH.x+landmarksH.z].p);
}
HeadFrame priorHead(){
    return scalpFrame(body[landmarksH.x].old,body[landmarksH.y].old,
                      body[landmarksH.w].old-body[landmarksH.z].old);
}
float3 inHead(HeadFrame f,float3 p){
    float3 d=p-f.center;
    return float3(dot(d,f.X),dot(d,f.Y),dot(d,f.Z));
}
float3 onHead(HeadFrame f,float3 p){
    return f.center+f.X*p.x+f.Y*p.y+f.Z*p.z;
}
bool earRegion(HeadFrame frame,float3 a,float3 b,float reach){
    float3 u=inHead(frame,a),v=inHead(frame,b);
    float3 lo=min(u,v),hi=max(u,v);
    // Mirror the whole segment interval, including a crossing of x=0.
    float x=max(abs(lo.x),abs(hi.x));
    lo.x=max(0.,max(lo.x,-hi.x));hi.x=x;
    float pad=reach+earLo.w;
    return all(hi>=earLo.xyz-pad)&&all(lo<=earHi.xyz+pad);
}
float4 headPlaneH(HeadFrame h,float3 x,float reach){
    float3 d=x-h.center;
    float2 info=headMapH[0].xy;
    if(dot(d,d)>(info.y+reach)*(info.y+reach))return 0;
    float3 v=float3(dot(d,h.X),dot(d,h.Y),dot(d,h.Z)),a=abs(v);
    uint axis=a.x>=max(a.y,a.z)?0:a.y>=a.z?1:2;
    uint side=2*axis+uint(v[axis]<0);
    float2 uv=axis==0?v.yz:axis==1?v.zx:v.xy;
    uint grid=uint(info.x);
    uv=(a[axis]>0?uv/a[axis]:0)*.5+.5;
    uv*=grid-1;
    uint2 cell=min(uint2(uv),grid-2);
    float2 w=uv-cell;
    uint at=1+(side*grid+cell.y)*grid+cell.x;
    float4 q=lerp(lerp(headMapH[at],headMapH[at+1],w.x),
                  lerp(headMapH[at+grid],headMapH[at+grid+1],w.x),w.y);
    q*=rsqrt(dot(q.xyz,q.xyz));
    float3 n=q.x*h.X+q.y*h.Y+q.z*h.Z;
    return float4(n,dot(n,h.center)+q.w);
}
float headGap(float4 plane,float3 p){return dot(plane.xyz,p)-plane.w;}
// Take the shortest displacement satisfying both incident edge planes.
// A single plane is the common case. The two-plane branch also handles
// the ridge where the curvature changes between neighbouring segments.
float3 outsideHead(float3 p,float4 a,float4 b,float radius){
    float da=any(a.xyz)?radius-headGap(a,p):0;
    float db=any(b.xyz)?radius-headGap(b,p):0;
    if(max(da,db)<=0)return p;
    float c=dot(a.xyz,b.xyz);
    if(da>=db&&c*da>=db)return p+da*a.xyz;
    if(db>=da&&c*db>=da)return p+db*b.xyz;
    float det=1-c*c;
    if(det<=0)return p+(da>db?da*a.xyz:db*b.xyz);
    return p+((da-c*db)*a.xyz+(db-c*da)*b.xyz)/det;
}
float floorH(float3 x){
    if(all(abs(x.xz-padBoundsH.xy)<=padBoundsH.zw))return groundH.x;
    return all(abs(x.xz)<=groundH.zw)?groundH.y:-3.402823466e+38F;
}
uint skinIndex(uint i){uint part=patches[i].part;return firstH[part]+i-bases[part];}
float3 posed(uint i){return skinH[skinIndex(i)].p+positionH.xyz;}
// Vector slots: skin and textile impulses (kg m/s), then textile-only
// position corrections (kg m). Only the first bank can change velocity.
uint repairSlot(uint i){return bases.w+fabricH.y+i;}
uint degreeIndex(uint i){return 3*repairSlot(fabricH.y)+i;}
uint damageIndex(uint face){return degreeIndex(fabricH.y)+face;}
bool broken(uint face){return reaction[damageIndex(face)]!=0;}
void clearForce(uint i){[unroll]for(uint q=0;q<3;q++)reaction[3*i+q]=0;}
// Float CAS avoids a world-unit quantization constant for hair impulses.
// Contact writes are gathered only after a UAV barrier.
void addForce(uint i,float3 impulse){
    [unroll]for(uint q=0;q<3;q++){
        uint k=3*i+q,old=0,seen;
        [allow_uav_condition]do{
            InterlockedCompareExchange(reaction[k],old,asuint(asfloat(old)+impulse[q]),seen);
            if(old==seen)break;
            old=seen;
        }while(true);
    }
}
float3 forceAt(uint i){return asfloat(uint3(reaction[3*i],reaction[3*i+1],reaction[3*i+2]));}
// One group for both sides. Integrate only the two mass centres. The skin
// and its skinned layers use the same displacement field before collision.
groupshared float4 tissueCenter[2][256];
groupshared float3 tissueImpulse[2][256];
groupshared float3 tissueShift[2];
[numthreads(256,1,1)]
void ChestMotion(uint lane:SV_GroupIndex){
    float4 a=0,b=0;
    float3 left=0,right=0;
    float dt=extentH.z;
    for(uint k=lane;k<tissueCount;k+=256){
        ChestPoint s=tissueH[k];
        float4 moment=s.mass*float4(skinH[skinIndex(s.vertex)].p,1);
        a+=s.blend.x*moment;b+=s.blend.y*moment;
        // These impulses belong to the previous completed step. They are
        // consumed once, in the same basis that moves the contact surface.
        if(!clothTree.w&&dt>0){
            float3 impulse=forceAt(s.vertex);
            left+=s.blend.x*impulse;right+=s.blend.y*impulse;
        }
    }
    tissueCenter[0][lane]=a;tissueCenter[1][lane]=b;
    tissueImpulse[0][lane]=left;tissueImpulse[1][lane]=right;
    GroupMemoryBarrierWithGroupSync();
    [unroll]for(uint step=128;step;step>>=1){
        if(lane<step){
            [unroll]for(uint j=0;j<2;j++){
                tissueCenter[j][lane]+=tissueCenter[j][lane+step];
                tissueImpulse[j][lane]+=tissueImpulse[j][lane+step];
            }
        }
        GroupMemoryBarrierWithGroupSync();
    }
    if(lane<2){
        float4 sum=tissueCenter[lane][0];
        float3 target=positionH.xyz+sum.xyz/sum.w;
        uint id=bases.w+lane;
        Particle state=(Particle)0;
        if(!clothTree.w)state=body[id];
        else state.old=target;
        if(dt>0){
            // Exact critically damped response to piecewise linear support
            // motion. The moving thorax includes rotation, gait and breathing.
            float3 carrier=(target-state.old)/dt;
            float3 relative=state.v+tissueImpulse[lane][0]/sum.w-carrier;
            float3 equilibrium=float3(0,-physicsH.y/(chestOmega*chestOmega),0);
            float3 x=state.p-equilibrium;
            float3 q=relative+chestOmega*x;
            state.p=equilibrium+(x+dt*q)*chestDecay;
            state.v=carrier+(relative-dt*chestOmega*q)*chestDecay;
        }
        state.old=target;
        body[id]=state;
        tissueShift[lane]=state.p;
    }
    AllMemoryBarrierWithGroupSync();
    for(uint k=lane;k<tissueCount;k+=256){
        ChestPoint s=tissueH[k];
        uint index=skinIndex(s.vertex);
        skinH[index].p+=s.blend.x*tissueShift[0]+s.blend.y*tissueShift[1];
    }
}
[numthreads(64,1,1)]
void PredictSkin(uint i:SV_DispatchThreadID){
    if(recordEvents&&i<16)eventsH[i]=0;
    if(!i)drawList[0]=uint4(HAIR_POINTS*2,0,0,0);
    if(i>=bases.w)return;
    clearForce(i);
    Patch m=patches[i];
    Particle b=(Particle)0;
    float dt=extentH.z;
    float3 target=posed(i);
    b.old=target;
    if(!clothTree.w)b=body[i];
    // Local Kelvin-Voigt deformation relative to prescribed animation.
    // Eliminate the implicit skin spring in the effective contact mass.
    if(dt>0&&m.mass>0){
        float local=rcp(m.mass+dt*(m.damping+dt*m.k));
        b.v=(m.mass*b.v-dt*m.k*b.p)*local;
        b.p+=dt*b.v;
        // ApplyLoads only indents the local skin with the unshared part.
        // The contact sees both the local and the collective compliance.
        b.w=local*(1-m.sharedWeight);
        b.contactInv=b.w+m.sharedInverse;
    }else {b.w=0;b.contactInv=0;}
    body[i]=b;
}
float3 atH(uint index,uint part){
    if(part<3){uint i=index+bases[part];return posed(i)+body[i].p;}
    return mul(float4(handsH[index],1),gloveH[part-3]).xyz;
}
float3 priorH(uint i,uint part,float3 now,float3 last){
    if(part<3)return body[i+bases[part]].old;
    return (configH.y&(1u<<part))&& !clothTree.w?last:now;
}
[numthreads(64,1,1)]
void HairFaces(uint k:SV_DispatchThreadID){
    uint size=countsH.x;
    if(k>=size)return;
    BoundsH b;
    b.swept.lo=3.402823466e+38F;b.swept.hi=-b.swept.lo;
    b.skin=b.swept;
    if(k<countsH.y){
        uint4 src=sourceH[k];
        uint s=src.w,index=k;
        if((firstH.w&(1u<<s))!=0){
            TriH t=(TriH)0,old=(TriH)0;
            if(s>=3&&s<5&&(configH.y&(1u<<s))&&!clothTree.w)old=triH[index];
            t.a=float4(atH(src.x,s),s);t.b=float4(atH(src.y,s),0);t.c=float4(atH(src.z,s),0);
            t.oldA.xyz=priorH(src.x,s,t.a.xyz,old.a.xyz);
            t.oldB.xyz=priorH(src.y,s,t.b.xyz,old.b.xyz);
            t.oldC.xyz=priorH(src.z,s,t.c.xyz,old.c.xyz);
            triH[index]=t;
            BoxH now;
            now.lo=min(t.a.xyz,min(t.b.xyz,t.c.xyz));
            now.hi=max(t.a.xyz,max(t.b.xyz,t.c.xyz));
            if(s<3)b.skin=now;
            b.swept.lo=min(now.lo,min(t.oldA.xyz,min(t.oldB.xyz,t.oldC.xyz)));
            b.swept.hi=max(now.hi,max(t.oldA.xyz,max(t.oldB.xyz,t.oldC.xyz)));
        }
    }
    boxH[size+k]=b;
}
// Each lane first joins its two children. Successive even lanes reduce
// contiguous sibling pairs locally, leaving one subtree per workgroup.
groupshared BoundsH childrenH[64];
BoundsH joinH(BoundsH a,BoundsH b){
    a.swept.lo=min(a.swept.lo,b.swept.lo);a.swept.hi=max(a.swept.hi,b.swept.hi);
    a.skin.lo=min(a.skin.lo,b.skin.lo);a.skin.hi=max(a.skin.hi,b.skin.hi);
    return a;
}
[numthreads(64,1,1)]
void HairParents(uint i:SV_DispatchThreadID,uint lane:SV_GroupIndex){
    uint k=i+layerH,base=passH?2*countsH.x:0;
    BoundsH a=(BoundsH)0;
    if(i<layerH){
        a=joinH(boxH[base+k*2],boxH[base+k*2+1]);
        boxH[base+k]=a;
        childrenH[lane]=a;
    }
    for(uint stride=1;stride<min(layerH,64u);stride*=2){
        GroupMemoryBarrierWithGroupSync();
        if(i<layerH&&(lane&(2*stride-1))==0){
            a=joinH(a,childrenH[lane+stride]);
            childrenH[lane]=a;
            k>>=1;
            boxH[base+k]=a;
        }
    }
}
uint nextH(uint k){
    uint parent=k>>firstbitlow(~k);
    return parent==0?0u:parent+1u;
}
struct Hit {
    float3 n,move,bary;
    uint3 ids;
    float depth,w;
    uint part,face; // one-based BVH leaf, or an analytic support
    float3 bias;    // tangent error only, never a surface velocity
};
static const uint scalpFace=~0u,slabFace=~1u;
struct Anchor {float3 local;uint face;};
struct ContactMemory {Anchor skin,hand,slab;};
struct Lambda {float normal;float3 tangent;bool sliding;};
struct FibreStep {
    ContactMemory memory;
    float3 before,solved;
    float4 shell;
    Lambda skin,hand,ground;
    float4 earPlane;
    float earU;
};
RWStructuredBuffer<FibreStep> fibreStep:register(u11);
// HairSolve writes one immutable endpoint per non-root node. Both later
// stages can recover its incoming edge without reading a neighbour while
// HairProject is changing that neighbour's position in storeH.
float3 solvedParent(uint i){
    return i%HAIR_POINTS==1?storeH[i-1].p:fibreStep[i-1].solved;
}
struct Contacts {Hit skin,glove,fabric;};
float3 barycentric(float3 q,float3 a,float3 b,float3 c,float3 crossN){
    float3 d=crossN/dot(crossN,crossN);
    float u=dot(cross(q-a,c-a),d),v=dot(cross(b-a,q-a),d);
    return float3(1-u-v,u,v);
}
// Persist a material location, not a force or a world-space spring. A
// change of adjacent triangle transports the anchor through the common seam.
// A disconnected feature, loss of pressure or exit from Coulomb releases it.
float3 tangentH(float3 v,float3 n){return v-n*dot(v,n);}
float3 triangleAt(TriH t,float3 b){
    return t.a.xyz+(t.b.xyz-t.a.xyz)*b.y+(t.c.xyz-t.a.xyz)*b.z;
}
uint3 cornersH(uint face){
    return sourceH[face-1].xyz;
}
bool samePatch(uint f,uint g){
    if(f==g)return true;
    if(!f||!g||max(f,g)>=slabFace)return false;
    if(max(f,g)>countsH.y)return false;
    if(sourceH[f-1].w!=sourceH[g-1].w)return false;
    uint3 a=cornersH(f),b=cornersH(g);
    return any(a==b.x)||any(a==b.y)||any(a==b.z);
}
void recall(inout Hit h,Anchor anchor,float3 before){
    if(!h.face||!anchor.face||!samePatch(h.face,anchor.face))return;
    float3 target=anchor.local;
    if(h.face==scalpFace)target=onHead(headFrameH(),target);
    else if(h.face!=slabFace)target=triangleAt(triH[anchor.face-1],target);
    h.bias=tangentH(before+h.move-target,h.n);
}
Anchor remember(Hit h,Lambda load,float3 before){
    Anchor a=(Anchor)0;
    if(!h.face||load.normal<=0||load.sliding)return a;
    a.face=h.face;
    float3 target=before+h.move-h.bias;
    if(h.face==scalpFace)a.local=inHead(headFrameH(),target);
    else if(h.face==slabFace)a.local=target;
    else{
        TriH t=triH[h.face-1];
        float3 u=t.a.xyz,v=t.b.xyz,w=t.c.xyz,N=cross(v-u,w-u);
        if(!any(N))return (Anchor)0;
        a.local=barycentric(target,u,v,w,N);
        // Edge contacts outside a finite face can otherwise acquire an
        // arbitrarily long lever arm on the next animated triangle.
        if(any(a.local<0))a.local=h.bary;
    }
    return a;
}
float3 edgeBary(float3 p,float3 a,float3 b,float3 ba,float3 bb){
    float3 edge=b-a;
    return lerp(ba,bb,saturate(dot(p-a,edge)/dot(edge,edge)));
}
// Same moving-face test for a fold and a fibre. Interpolate the material
// coordinates at the change of side. Passing a free edge is not a crossing.
bool panelCrossing(float3 prev,float3 p,TriH t,float3 oldN,float3 N,
                   float prior,float now,out float3 crossing){
    crossing=0;
    if(prior*now>=0||dot(oldN,N)<=0)return false;
    float3 before=barycentric(prev,t.oldA.xyz,t.oldB.xyz,t.oldC.xyz,oldN);
    float3 after=barycentric(p,t.a.xyz,t.b.xyz,t.c.xyz,N);
    crossing=lerp(before,after,prior/(prior-now));
    return all(crossing>=0);
}
void candidate(inout Hit hit,TriH t,uint4 src,float3 prev,float3 from,float3 x,
               float radius,float2 time,uint self,uint leaf){
    uint part=src.w;
    bool pair=part==5&&self!=~0u;
    uint opposite=3;
    if(pair){
        if(any(src.xyz==self))return;
        // A sewn point cannot collide with itself. Across an actual hinge
        // only the portion folded over the opposing face can make contact.
        bool adjacent=false;
        [loop]for(uint j=adjacency[self];j<adjacency[self+1];j+=3){
            bool3 left=src.xyz==adjacency[j],right=src.xyz==adjacency[j+1];
            if(!any(left)&&!any(right))continue;
            if(t.oldA.w==0)return; // original cuts exclude the whole ring
            adjacent=true;
            if(any(left)&&any(right)){
                opposite=!(left.x||right.x)?0:!(left.y||right.y)?1:2;
                break;
            }
        }
        if(adjacent&&opposite==3)return;
    }
    float3 a=lerp(t.oldA.xyz,t.a.xyz,time.y),b=lerp(t.oldB.xyz,t.b.xyz,time.y),c=lerp(t.oldC.xyz,t.c.xyz,time.y);
    float3 u=lerp(t.oldA.xyz,t.a.xyz,time.x),v=lerp(t.oldB.xyz,t.b.xyz,time.x),w=lerp(t.oldC.xyz,t.c.xyz,time.x);
    float3 N=cross(b-a,c-a),M=cross(v-u,w-u);
    if(!any(N)||!any(M))return;
    float3 n=normalize(N);
    float old=dot(prev-u,normalize(M));
    // Both textile queries use the full step. A signed distance alone
    // cannot establish that a point crossed a finite panel.
    bool crossed=false;
    float3 crossing=0;
    if(part==5){
        float now=dot(x-a,n);
        crossed=panelCrossing(prev,x,t,M,N,old,now,crossing);
        if(!crossed)old=now;
    }
    if(part>=3&&old<0){old=-old;n=-n;}
    float gap=radius+t.b.w;
    float dist=dot(x-a,n),depth=gap-dist;
    // Include near, still separated skin planes for the later tension
    // solve and for fibres whose roots are offset from the guide.
    float margin=part<5?max(0.,-hit.depth):0;
    if(depth<=-margin)return;
    // Closest surface point, or a crossing of a moving face during the step.
    float3 bc=crossed?crossing:barycentric(x,a,b,c,N);
    // A point on its own side of the hinge has not folded over, even
    // if an obtuse corner makes a non-shared edge the nearest feature.
    if(opposite<3){
        if(bc[opposite]<=0)return;
    }
    if(any(bc<0)){
        float3 probe=from;
        float side=dot(probe-a,n);
        if(old>=0&&old>dist){
            float3 oldBary=barycentric(prev,u,v,w,M);
            probe=a*oldBary.x+b*oldBary.y+c*oldBary.z+n*old;
            side=old;
        }
        if(!pair&&side>=0&&side>dist)bc=barycentric(lerp(probe,x,saturate((side-gap)/(side-dist))),a,b,c,N);
        if(any(bc<0)){
            float3 ex=float3(1,0,0),ey=float3(0,1,0),ez=float3(0,0,1);
            float3 p=edgeBary(x,a,b,ex,ey),q=edgeBary(x,b,c,ey,ez),r=edgeBary(x,c,a,ez,ex);
            float da=length(x-(p.x*a+p.y*b)),db=length(x-(q.y*b+q.z*c)),dc=length(x-(r.z*c+r.x*a));
            bc=da<db&&da<dc?p:db<dc?q:r;
            float3 diff=x-(a*bc.x+b*bc.y+c*bc.z);
            if(dot(diff,n)<0)return;
            depth=gap-length(diff);
            if(depth<=-margin)return;
            n=unitH(diff,n);
        }
    }
    // With zero weight across the hinge, the closest point belongs
    // to the shared seam itself. There is no second thickness there.
    if(opposite<3){
        if(bc[opposite]<=0)return;
    }
    if(pair&&t.oldA.w>0){
        // Radius of the querying point plus that of the opposing sheet
        // at the material contact. A thicker seam cannot inflate a full face.
        float facing=dot(bc,float3(t.oldA.w,t.oldB.w,t.oldC.w));
        depth-=t.b.w-facing;
        if(depth<=0)return;
    }
    if(old<0&&dist< -gap&&dot(from-a,n)<0&&dist< -gap-margin)return;
    if(hit.depth>=depth)return;
    hit.n=n;hit.depth=depth;hit.bary=bc;hit.part=part;hit.face=leaf+1;
    hit.move=(a-u)*bc.x+(b-v)*bc.y+(c-w)*bc.z;
    hit.w=0;
    if(part==5)hit.ids=src.xyz+bases.w;
    else if(part<3){
        hit.ids=src.xyz+bases[part];
        float3 inv=float3(body[hit.ids.x].contactInv,body[hit.ids.y].contactInv,body[hit.ids.z].contactInv);
        hit.w=dot(bc*bc,inv);
    }
}
// One simultaneous support per surface family, plus the analytic ground.
void queryH(inout Contacts hits,bool textile,float3 prev,float3 from,float3 x,float r,float2 time,uint self,float brush){
    uint size=textile?clothTree.x:countsH.x,base=textile?2*countsH.x:0;
    if(!size)return;
    float reach=textile?r:r+max(brush+max(0.,-hits.glove.depth),max(0.,-hits.skin.depth));
    float3 lo=min(prev,min(from,x))-reach,hi=max(prev,max(from,x))+reach;
    uint k=1;
    [loop]while(k){
        BoxH box=boxH[base+k].swept;
        if(any(hi<box.lo.xyz)||any(lo>box.hi.xyz)){k=nextH(k);continue;}
        if(k<size){k*=2;continue;}
        uint idx=k-size;k=nextH(k);
        if(textile){
            candidate(hits.fabric,triH[countsH.y+idx],uint4(clothFaces[idx].ids,5),prev,from,x,r,time,self,countsH.y+idx);
        }else{
            uint4 src=sourceH[idx];
            if(src.w<3)candidate(hits.skin,triH[idx],src,prev,from,x,r,time,self,idx);
            else candidate(hits.glove,triH[idx],src,prev,from,x,r+brush,time,self,idx);
        }
    }
}
// The particle at a textile vertex is shared by every contacting fibre and fold.
// Split its mass for parallel Jacobi contact solves. The final gather uses
// the unsplit mass and the sum of the equal-and-opposite impulses.
RWStructuredBuffer<Hit> guideHit:register(u8);
void countFabric(Hit hit){
    [unroll]for(uint j=0;j<3;j++)
        if(hit.bary[j]>0)InterlockedAdd(reaction[degreeIndex(hit.ids[j]-bases.w)],1);
}
float splitInverse(uint i){return cloth[i].w*reaction[degreeIndex(i)];}
// The swept displacement was needed for crossing and wake-up only.
// Use the physical velocity of the selected triangle for every response.
void fabricMotion(inout Hit hit){
    float3 v=0;
    hit.w=0;
    [unroll]for(uint j=0;j<3;j++){
        uint i=hit.ids[j]-bases.w;
        float b=hit.bary[j];
        v+=b*cloth[i].v;
        hit.w+=b*b*splitInverse(i);
    }
    hit.move=extentH.z*v;
}
// Integrate in world space. Only the transverse component presents the
// lateral area of a cylinder. For N fibres the area-equivalent circular
// bundle has diameter d sqrt(N), mass N times that of one fibre.
float3 predictGuide(NodeH old,float3 edge,float diameter,float rho,uint count,float dt){
    float3 air=(configH.w&1)!=0?float3(0,0,positionH.w):0;
    float3 v=old.velocity-float3(0,physicsH.y*dt,0);
    float3 lateral=tangentH(v-air,unitH(edge,0));
    float drag=2*1.225/(3.14159265*rho*diameter*sqrt(float(max(1u,count))));
    float loss=dt*drag*length(lateral);
    return old.p+dt*(v-lateral*(loss/(1+loss)));
}
// Neighbourhood fixed once on the scalp, contact tested on the moving
// sections. Pair impulses oppose tangential slip only while touching.
// Use the same Coulomb proxy as for the fibre with the surface.
float3 fibreSlip(uint i,RootH r,NodeH s,uint level){
    uint g=i/HAIR_POINTS,row=i%HAIR_POINTS,base=countsH.z;
    uint2 fan=population[base+g].xy;
    float mass=population[g][level]*r.drop*r.diameter*r.diameter;
    float3 dv=0;
    [loop]for(uint j=0;j<fan.y;j++){
        uint other=population[fan.x+j].x;
        RootH b=physicalRoot(other);
        uint count=population[other][level];
        if(!count)continue;
        NodeH t=storeH[other*HAIR_POINTS+row];
        float3 d=t.p-s.p;
        float width=asfloat(r.guide)+asfloat(b.guide);
        float dd=dot(d,d);
        if(dd<=0||dd>=width*width)continue;
        float3 n=d*rsqrt(dd);
        float3 slip=t.velocity-s.velocity;
        slip-=n*dot(slip,n);
        float speed=length(slip);
        if(speed==0)continue;
        float normalSpeed=(width-sqrt(dd))/extentH.z;
        float m=count*b.drop*b.diameter*b.diameter;
        uint degree=max(fan.y,population[base+other].y);
        dv+=slip*(m/(mass+m))*saturate(.14*normalSpeed/speed)/degree;
    }
    return dv;
}
[numthreads(64,1,1)]
void FibreContacts(uint i:SV_DispatchThreadID){
    if(i>=countsH.z*HAIR_POINTS)return;
    uint guide=i/HAIR_POINTS,base=guide*HAIR_POINTS,prior=guide*groom.w;
    // Carry the brushed tangent in the free root slot before HairSolve
    // repacks the variable-stride state in place. No cross-group read there.
    if(i==base){
        if(groom.w!=HAIR_POINTS)workH[i]=storeH[prior].velocity;
        return;
    }
    RootH r=physicalRoot(guide);
    float rho=physicsH.z*((configH.w&2)?1.30:1);
    float ratio=hairLengthRatio;
    if(ratio!=1||groom.w!=HAIR_POINTS){
        float spacing=ratio*(groom.w-1)/(HAIR_POINTS-1);
        float u=(i-base)*spacing;
        // Resample the free tail from the same material attachment. The
        // new number of proximal edges can differ by a rounding interval.
        if(groom.x&&!groom.y){
            float ds=r.drop*physicsH.x/(HAIR_POINTS-1);
            uint pin=clasp(guide,ds);
            if(i-base>pin){
                float d=clipPaths[clipStart(guide)].w;
                uint oldPin=max(2u,uint(ceil(d*spacing/ds)));
                if(oldPin<groom.w)u=oldPin+(i-base-pin)*spacing;
            }
        }
        uint edge=min(uint(u),groom.w-2);
        float3 a=storeH[prior+edge].p,b=storeH[prior+edge+1].p;
        float3 q=lerp(a,b,min(1.,u-edge));
        if(u>groom.w-1){
            float oldStep=r.drop*physicsH.x/(ratio*(groom.w-1));
            q+=unitH(b-a,float3(0,-1,0))*oldStep*(u-(groom.w-1));
        }
        workH[i]=q+(rootH(r)-storeH[prior].p);
        return;
    }
    NodeH old=storeH[i];
    // A discontinuous pose sample transports the groom by its follicle
    // displacement without turning that displacement into velocity.
    float3 carry=clothTree.w?rootH(r)-storeH[guide*HAIR_POINTS].p:0;
    old.p+=carry;
    uint level=firstbithigh(configH.z)-29;
    if(population[guide][level])old.velocity+=fibreSlip(i,r,old,level);
    uint count=population[guide][level];
    float3 edge=storeH[i].p-storeH[i-1].p;
    float3 x=predictGuide(old,edge,r.diameter,rho,count,extentH.z);
    workH[i]=x;
    float3 from=rootH(r);
    if(i%HAIR_POINTS>1)from=predictGuide(storeH[i-1],storeH[i-1].p-storeH[i-2].p,
                                        r.diameter,rho,count,extentH.z)+carry;
    Contacts hits=(Contacts)0;
    if(!count)return;
    ContactMemory memory=(ContactMemory)0;
    if(!clothTree.w)memory=fibreStep[i].memory;
    if(!(configH.y&firstH.w&24))memory.hand=(Anchor)0;
    // The post-solve skin projection handles follower clearance. Sweeping
    // the guide radius here keeps large bundles out of the narrow phase.
    float brush=(firstH.w&24)?asfloat(r.guide):0;
    // A tangent touch has zero penetration in the predictor. Keep its
    // finite plane available: tension can pull the bundle back into the
    // glove in this very solve. A separated plane exerts no pressure.
    if(firstH.w&24)hits.glove.depth=-(brush+.5*r.diameter);
    // Retain a tangent plane through small breathing separations.
    if(memory.skin.face)hits.skin.depth=-.5*r.diameter;
    queryH(hits,false,old.p,from,x,r.diameter*.5,float2(0,1),~0u,brush);
    // The guide-wide solve owns the analytic scalp planes. Keep this
    // finite-triangle candidate until both adjacent chords are available.
    recall(hits.skin,memory.skin,old.p);
    recall(hits.glove,memory.hand,old.p);
    guideHit[i]=hits.skin;
    if(firstH.w&24)guideHit[i+countsH.z*HAIR_POINTS]=hits.glove;
}
static const float clothFriction=.91;
float3 loadVector(Hit hit,Lambda L){return hit.n*L.normal+L.tangent;}
void frictionDisk(inout Lambda L,float3 slip,float3 axis,float denom){
    float mu=any(axis)?(dot(slip,axis)>0?.14:.23):clothFriction;
    float3 tangent=-slip/denom;
    float limit=mu*L.normal;
    L.sliding=dot(tangent,tangent)>limit*limit;
    if(L.sliding)tangent*=limit/length(tangent);
    L.tangent=tangent;
}
// Incident travel is velocity times dt, with positional repairs excluded.
// A contact can cancel approach but cannot turn overlap into rebound.
Lambda fabricImpact(float3 incident,float3 axis,float inv,Hit hit,float pressure){
    Lambda L=(Lambda)0;
    float3 rel=incident-hit.move;
    float vn=dot(rel,hit.n);
    if(vn<0&&pressure>0){
        float denom=inv+hit.w;
        L.normal=min(pressure,-vn/denom);
        frictionDisk(L,rel-vn*hit.n+hit.bias,axis,denom);
    }
    return L;
}
// XPBD unilateral constraint with a Coulomb disk, Lagrange multipliers in kg m.
// inv is the particle inverse mass, hit.w is the opposite patch effective inverse mass.
void support(inout float3 p,float3 before,float3 predicted,float3 axis,float inv,Hit hit,inout Lambda L){
    if(hit.depth<=0&&!any(hit.n))return;
    float3 n=hit.n;
    // Series compliance gives a fraction of the full reaction, even when
    // the same multiplier is revisited on every solver sweep.
    if(hit.part==3||hit.part==4){
        float trigger=control[hit.part-3];
        if(trigger<=0)return;
        hit.w=inv*(1-trigger)/trigger;
    }
    float denom=inv+hit.w;
    float depth=hit.depth+dot(predicted-p,n)-hit.w*L.normal;
    float pressure=max(0.,L.normal+depth/denom);
    float3 slip=p-before-hit.move;
    slip-=dot(n,slip)*n;
    float3 freeSlip=slip+hit.bias-inv*L.tangent;
    // Published proxies from Hair02, dry cotton/skin and directional fibre/film.
    float prior=L.normal;
    float3 priorTangent=L.tangent;
    L.normal=pressure;
    frictionDisk(L,freeSlip,axis,denom);
    p+=inv*((pressure-prior)*n+L.tangent-priorTangent);
}
// Inelastic impact: separate pre-existing overlap from the momentum
// exchange. Do not launch a particle with a positional repair velocity.
void inelastic(inout float3 travel,Hit hit,float inv,inout Lambda L){
    if(L.normal<=0)return;
    float separation=dot(travel-hit.move,hit.n)+hit.w*L.normal;
    float repair=min(L.normal,max(0.,separation)/(inv+hit.w));
    // Remove the same fraction of tangential impulse to preserve Coulomb.
    float3 frictionRepair=L.tangent*(repair/L.normal);
    travel-=inv*(repair*hit.n+frictionRepair);
    L.normal-=repair;L.tangent-=frictionRepair;
}
void transmit(Hit hit,Lambda L,float h,uint eventId){
    if(L.normal<=0)return;
#ifdef LARA_TRACE
    if(recordEvents){
        InterlockedAdd(eventsH[eventId],1);
        InterlockedAdd(eventsH[L.sliding?3:2],1);
    }
#endif
    if(hit.w>0){
        float3 impulse=-loadVector(hit,L)/h;
        [unroll]for(uint j=0;j<3;j++)addForce(hit.ids[j],impulse*hit.bary[j]);
    }
}
Hit floorHit(float3 x,float radius){
    Hit hit=(Hit)0;
    hit.n=float3(0,1,0);hit.face=slabFace;hit.depth=max(0.,floorH(x)+radius-x.y);
    return hit;
}
// Remove only the incident component supported by the final motion.
// A clearance correction cannot supply kinetic energy in the support frame.
float3 projectedTravel(float3 incident,float3 accepted,float3 carrier){
    float3 relative=accepted-carrier;
    float sq=dot(relative,relative);
    return carrier+(sq>0?saturate(dot(incident-carrier,relative)/sq):0)*relative;
}
#ifdef LARA_TRACE
#include "lara_trace.hlsli"
#endif
[numthreads(64,1,1)]
void ApplyLoads(uint i:SV_DispatchThreadID){
    if(i>=bases.w)return;
    float3 impulse=forceAt(i);
    Particle b=body[i];
    b.v+=b.w*impulse;
    b.p+=extentH.z*b.w*impulse;
    b.old=posed(i)+b.p;
    body[i]=b;
    skinH[skinIndex(i)].p=b.old-positionH.xyz;
}

// Normal packing uses 30 bits. Only actual skin planes support a chord.
static const uint skinPlaneBit=1u<<30;
static const uint latePlaneBit=1u<<31;
uint packH(float3 v){
    uint3 bits=uint3(round(saturate(v*.5+.5)*1023));
    return bits.x|(bits.y<<10)|(bits.z<<20);
}
float3 unpackH(uint packed){
    return (float3(uint3(packed,packed>>10,packed>>20)&1023)/1023)*2-1;
}
groupshared float3 positionsH[HAIR_GROUP];
groupshared float4 gatesH[HAIR_GROUP+1];
groupshared float4 brushH[HAIR_GROUP];
groupshared float3 combH;
groupshared uint wakeH;
groupshared float4 equations[2][HAIR_GROUP];
groupshared float3 direction[HAIR_GROUP];
groupshared float deltaLength[HAIR_GROUP];
groupshared uint movingH;
[numthreads(HAIR_GROUP,1,1)]
void HairSolve(uint3 group:SV_GroupID,uint j:SV_GroupIndex){
    RootH r=physicalRoot(group.x);
    uint index=group.x*HAIR_POINTS+j;
    float3 root=rootH(r);
    float3 a=skinH[r.v.x].p,b=skinH[r.v.y].p,c=skinH[r.v.z].p;
    float3 normal=unitH(cross(b-a,c-a),float3(0,1,0));
    float wet=(configH.w&2)!=0?1:0;
    float g=physicsH.y,rho=physicsH.z*(1+.30*wet),E=physicsH.w;
    float length0=r.drop*physicsH.x;
    float ds=length0/(HAIR_POINTS-1),dt=extentH.z;
    float diameter=r.diameter;
    float3 x,prev,carry=0;
    bool resize=(hairLengthRatio!=1||groom.w!=HAIR_POINTS)&&dt>0;
    uint pin=clasp(group.x,ds);
    bool fitting=pin<HAIR_POINTS&&(groom.y||resize);
    bool integrate=dt>0&&!configH.x&&!resize&&!groom.y;
    if(configH.x!=0){
        float3 left=skinH[firstH.x+landmarksH.x].p,right=skinH[firstH.x+landmarksH.y].p;
        float3 side=unitH(right-left,float3(1,0,0));
        float3 rear=skinH[firstH.x+landmarksH.w].p-skinH[firstH.x+landmarksH.z].p;
        // Sweep backwards continuously at reset. Only a brush stroke
        // writes the persistent material direction below.
        float3 back=unitH(rear-side*dot(rear,side),float3(0,0,1));
        float3 comb=unitH(normal+back,normal);
        float3 axis=unitH(float3(comb.x,0,comb.z),unitH(float3(back.x,0,back.z),side));
        float turn=length(right-left)*.5;
        float start=atan2(comb.y,length(comb.xz));
        float arc=(start+1.57079632679)*turn;
        float along=j*ds,theta=start-min(along,arc)/turn;
        x=root+axis*turn*(sin(start)-sin(theta));
        x.y+=turn*(cos(theta)-cos(start));
        float tail=max(0.,along-arc);
        x.y-=tail;
        prev=x;
    }else{
        if(resize){x=j?workH[index]:root;prev=x;}
        else{
            NodeH old=storeH[index];prev=old.p;
            if(clothTree.w)carry=root-storeH[index-j].p;
            prev+=carry;
            x=j&&dt>0?workH[index]:prev;
        }
    }
    // Only the span up to the clasp has a fitted shape. Preserve the
    // existing free lengths relative to the new pin on a style change.
    // At reset there is no previous shape, so start them under gravity.
    [branch]if(pin<HAIR_POINTS&&(j==pin||(fitting&&(j<pin||groom.y)))){
        HeadFrame hf=headFrameH();
        uint start=clipStart(group.x);
        float3 q=clipPaths[start+fitSamples-1].xyz;
        if(j<pin){
            float u=j*clipPaths[start+1].w/pin;
            uint k=min(uint(u),fitSamples-2);
            q=lerp(clipPaths[start+k].xyz,clipPaths[start+k+1].xyz,u-k);
        }
        x=onHead(hf,q);
        if(j>pin){
            if(configH.x||resize)x.y-=(j-pin)*ds;
            else x+=prev-storeH[index-j+pin].p-carry;
        }
        prev=x;
    }
    // Predict in world coordinates. The departure direction is applied
    // below once all lanes have contributed to the stroke.
    positionsH[j]=j==0?root:x;
    GroupMemoryBarrierWithGroupSync();
    uint strands=population[group.x][firstbithigh(configH.z)-29];
    float inv=4/(3.14159265*diameter*diameter*ds*rho*max(1u,strands));
    Contacts hits=(Contacts)0;
    float3 axis=0;
    if(j>0){
        axis=x-positionsH[j-1];
        if(strands&&integrate){
            hits.skin=guideHit[index];
            if(firstH.w&24)hits.glove=guideHit[index+countsH.z*HAIR_POINTS];
        }
    }
    // The root is kinematic. Its otherwise unused velocity stores the
    // brushed exit tangent in the animated follicle's material frame.
    float3 U=unitH(b-a,float3(1,0,0)),V=cross(normal,U);
    ContactMemory memory=(ContactMemory)0;
    if(j&&integrate&&!clothTree.w)memory=fibreStep[index].memory;
    if(!(configH.y&firstH.w&24))memory.hand=(Anchor)0;
    // A sleeping guide still observes its supports and every new stroke.
    // Never cache a changed boundary, including the loss of an old contact.
    if(!j)wakeH=0;
    brushH[j]=0;
    if(hits.glove.depth>0){
        float pressure=control[hits.glove.part-3];
        brushH[j]=float4(hits.glove.move*pressure,pressure);
    }
    GroupMemoryBarrierWithGroupSync();
    float radius2=.25*diameter*diameter;
    if(integrate){
        NodeH anchor=storeH[index-j];
        if(anchor.gate.w!=0){
            float3 delta=root-anchor.p;
            if(pin<HAIR_POINTS||fabricH.w||any(delta)||clothTree.z||clothTree.w||configH.w||
               ((firstH.w^configH.y)&24)||any(anchor.gate.xy!=control.xy)||
               any(hits.glove.move)||hits.skin.depth>0||
               (hits.glove.depth>0&&anchor.gate.z==0)||
               (memory.skin.face&&!samePatch(memory.skin.face,hits.skin.face))||
               (memory.hand.face&&!samePatch(memory.hand.face,hits.glove.face))||
               any(hits.skin.move))InterlockedOr(wakeH,1);
            GroupMemoryBarrierWithGroupSync();
            if(!wakeH)return;
        }
    }
    bool touched=false;
    if(!j){
        float3 local=0;
        if(!configH.x)local=groom.w!=HAIR_POINTS?workH[index]:storeH[index].velocity;
        combH=local.x*U+local.y*V+local.z*normal;
        if(firstH.w&24){
            float4 stroke=0;
            uint touches=0;
            [loop]for(uint h=1;h<HAIR_POINTS;h++){
                stroke+=brushH[h];
                touches+=uint(brushH[h].w>0);
            }
            touched=touches!=0;
            // A stationary hand does not re-comb the part when Lara breathes.
            if(stroke.w>0&&dot(stroke.xyz,stroke.xyz)>radius2*stroke.w*stroke.w){
                float3 headStep=configH.x?0:root-storeH[index].p;
                float3 motion=(stroke.xyz-stroke.w*headStep)/touches;
                motion-=normal*dot(motion,normal);
                if(dot(motion,motion)>radius2){
                    float3 start=unitH(positionsH[1]-root,normal);
                    float3 tangent=unitH(combH,start);
                    tangent-=min(0.,dot(tangent,normal))*normal;
                    // Move along the short arc through the outward
                    // hemisphere, including reversal of an existing part.
                    float angle=atan2(length(motion),ds);
                    float3 target=normalize(motion);
                    float3 turn=target-tangent*dot(target,tangent);
                    float theta=min(angle,acos(clamp(dot(target,tangent),-1.,1.)));
                    combH=unitH(cos(theta)*tangent+sin(theta)*unitH(turn,normal),normal);
                    local=float3(dot(combH,U),dot(combH,V),dot(combH,normal));
                }
            }
        }
        // Store material coordinates only on an actual stroke. Repeated
        // local/world round trips used to change the part even at rest.
        brushH[0]=float4(local,0);
    }
    Lambda skin=(Lambda)0,glove=(Lambda)0,ground=(Lambda)0;
    GroupMemoryBarrierWithGroupSync();
    // A brushed root is a boundary direction, not a spring that loses
    // against gravity. Leave the rest of the guide completely free.
    uint fixedEnd=any(combH)?1:0;
    if(fixedEnd&&j==1&&dt>0){
        float3 departure=unitH(combH,normal);
        if(pin<HAIR_POINTS){
            // Limit only the applied direction to the reachable cone. The
            // stored stroke survives release of the barrette unchanged.
            float3 to=positionsH[pin]-root;
            float d=length(to),span=(pin-1)*ds;
            float3 axisPin=unitH(to,normal);
            float c=d>0?clamp((d*d+ds*ds-span*span)/(2*d*ds),-1.,1.):-1;
            float h=dot(departure,axisPin);
            if(h<c)departure=c*axisPin+sqrt(saturate(1-c*c))*unitH(departure-h*axisPin,unitH(normal-dot(normal,axisPin)*axisPin,U));
        }
        positionsH[1]=root+ds*departure;
    }
    // A resting tip starts the length solve on its support. Letting the
    // gravity predictor fall through first would pull the whole chain
    // before the ground cancels that same displacement on every step.
    if(integrate&&j!=pin&&j>fixedEnd&&x.y<=max(groundH.x,groundH.y)+.5*diameter){
        Hit floor=floorHit(x,.5*diameter);
        recall(floor,memory.slab,prev);
        if(floor.depth>0)support(positionsH[j],prev,x,axis,inv,floor,ground);
    }
    GroupMemoryBarrierWithGroupSync();
    // Select one common separating plane per chord and keep it through
    // length, bending, contact and follower reconstruction. Re-selecting
    // from a different midpoint after the solve can toggle between planes.
    if(!j){gatesH[0]=0;gatesH[HAIR_POINTS]=0;}
    else{
        float3 left=positionsH[j-1],right=positionsH[j];
        float reach=asfloat(r.guide)+.5*diameter;
        float3 probe=fixedEnd&&j==2?left:(left+right)*.5;
        float4 plane=headPlaneH(headFrameH(),probe,reach+.5*length(right-left));
        if(any(plane.xyz)&&min(headGap(plane,left),headGap(plane,right))>reach)plane=0;
        gatesH[j]=plane;
    }
    GroupMemoryBarrierWithGroupSync();
    // Choose the most restrictive of the two chord planes for the
    // unilateral friction solve. The other remains a geometric inequality.
    float4 shell=gatesH[j];
    if(any(gatesH[j+1].xyz)&&(!any(shell.xyz)||headGap(gatesH[j+1],x)<headGap(shell,x)))
        shell=gatesH[j+1];
    if(j&&integrate&&strands&&any(shell.xyz)){
        float depth=.5*diameter-headGap(shell,x);
        // Real pressure against either face of a pinna must survive even
        // when an offset follower also reaches the convex skull underneath.
        bool localSkin=hits.skin.face!=0&&earRegion(headFrameH(),x,x,asfloat(r.guide));
        if(depth>=hits.skin.depth-(localSkin?0:asfloat(r.guide))){
            hits.skin=(Hit)0;
            hits.skin.n=shell.xyz;hits.skin.depth=depth;
            hits.skin.face=scalpFace;
            // Rigid velocity at this contact, not at the follicle.
            float3 q=x-headGap(shell,x)*shell.xyz;
            if(!clothTree.w)hits.skin.move=q-onHead(priorHead(),inHead(headFrameH(),q));
            recall(hits.skin,memory.skin,prev);
            guideHit[index]=hits.skin;
        }
    }
    Hit slab=(Hit)0;slab.n=float3(0,1,0);slab.depth=diameter*.5;slab.face=slabFace;
    recall(slab,memory.slab,prev);
    if(integrate){
        // A kinematic glove can sweep right through the scalp. Release
        // the side of the glove if even a fully straightened guide cannot
        // reach its plane. Otherwise incompatible constraints keep pulling
        // the strand apart until the hand is removed.
        if(j>fixedEnd&&j!=pin&&any(hits.glove.n)){
            float reachable=dot(positionsH[fixedEnd]-x,hits.glove.n)+(j-fixedEnd)*ds;
            if(pin<HAIR_POINTS)reachable=min(reachable,dot(positionsH[pin]-x,hits.glove.n)+abs(int(j)-int(pin))*ds);
            if(hits.glove.depth>reachable){
                hits.glove=(Hit)0;
                guideHit[index+countsH.z*HAIR_POINTS]=(Hit)0;
            }
        }
        // N independent strands carry N times mass, EA and EI. Their ratio
        // cancels here, while actual represented mass enters every contact.
        float stretch=rho*ds*ds/(E*dt*dt);
        float bend=16*stretch*ds*ds/(diameter*diameter);
        // Length and bending multipliers belong to one lane for the
        // entire solve. Only the neighbouring rows need shared storage.
        float lengthLambda=0;
        float3 bendLambda=0;
        [loop]for(uint sweep=0;sweep<(HAIR_GROUP+1)/2;sweep++){
            float3 startSweep=positionsH[j];
            // All lanes have read the previous convergence flag and
            // captured their position before any of the three colors.
            GroupMemoryBarrierWithGroupSync();
            if(!j)movingH=0;
            [unroll]for(uint color=0;color<3;color++){
                if(j>0&&j+1<HAIR_POINTS&&j%3==color){
                    bool freeA=j>fixedEnd+1&&j-1!=pin,freeB=j>fixedEnd&&j!=pin,freeC=j+1!=pin;
                    float3 second=positionsH[j-1]-2*positionsH[j]+positionsH[j+1];
                    float3 dl=(-second-bend*bendLambda)/(float(freeA)+4*float(freeB)+float(freeC)+bend);
                    bendLambda+=dl;
                    if(freeA)positionsH[j-1]+=dl;
                    if(freeB)positionsH[j]-=2*dl;
                    if(freeC)positionsH[j+1]+=dl;
                }
                GroupMemoryBarrierWithGroupSync();
            }
            // Tridiagonal XPBD length block via parallel cyclic reduction.
            // A tension correction travels the entire strand WITHIN a sweep.
            float3 edge=positionsH[j]-positionsH[j?j-1:0];
            direction[j]=unitH(edge,normal);
            GroupMemoryBarrierWithGroupSync();
            float4 row=0;
            if(j>fixedEnd){
                float lower=j>fixedEnd+1&&j-1!=pin?-dot(direction[j],direction[j-1]):0;
                float upper=j!=pin&&j+1<HAIR_GROUP?-dot(direction[j],direction[min(j+1,HAIR_GROUP-1)]):0;
                row=float4(lower,float(j>fixedEnd+1&&j-1!=pin)+float(j!=pin)+stretch,upper,ds-length(edge)-stretch*lengthLambda);
                if(recordEvents&&!sweep){
                    uint error=WaveActiveMax(asuint(abs(length(edge)-ds)));
                    if(WaveIsFirstLane())InterlockedMax(eventsH[5],error);
                }
            }
            // Publish the input of each stride. Alternating buffers keep
            // earlier reads intact. The final row has no neighbour reader.
            uint read=0;
            [unroll]for(uint stride=1;stride<HAIR_GROUP;stride*=2){
                if(j>fixedEnd)equations[read][j]=row;
                GroupMemoryBarrierWithGroupSync();
                if(j>fixedEnd){
                    float4 next=float4(0,row.y,0,row.w);
                    if(j>stride+fixedEnd){
                        float4 left=equations[read][j-stride];
                        next.xyw-=left.xzw*(row.x/left.y);
                    }
                    if(j+stride<HAIR_GROUP){
                        float4 right=equations[read][j+stride];
                        next.yzw-=right.xzw*(row.z/right.y);
                    }
                    row=next;
                }
                read=1-read;
            }
            if(j>fixedEnd){
                float dl=row.w/row.y;
                deltaLength[j]=dl;
                lengthLambda+=dl;
            }
            GroupMemoryBarrierWithGroupSync();
            if(j>fixedEnd&&j!=pin){
                float3 p=positionsH[j]+direction[j]*deltaLength[j];
                if(j+1<HAIR_POINTS)p-=direction[j+1]*deltaLength[j+1];
                support(p,prev,x,axis,inv,hits.glove,glove);
                support(p,prev,x,axis,inv,hits.skin,skin);
                p=outsideHead(p,gatesH[j],gatesH[j+1],diameter*.5);
                // Above both surfaces a new ground reaction is impossible.
                // Always release a multiplier from a previous sweep.
                [branch]if(ground.normal>0||p.y<=max(groundH.x,groundH.y)+diameter*.5){
                    float3 reference=float3(p.x,floorH(p),p.z);
                    support(p,prev,reference,axis,inv,slab,ground);
                }
                positionsH[j]=p;
                float3 step=p-startSweep;
                if(WaveActiveAnyTrue(dot(step,step)>diameter*diameter*.25)&&WaveIsFirstLane())
                    InterlockedOr(movingH,1);
            }
            GroupMemoryBarrierWithGroupSync();
            if(!movingH)break;
        }
    }
    NodeH next=(NodeH)0;
    next.p=positionsH[j];
    if(dt==0&&!configH.x){
        next=storeH[index];
        next.p+=carry;
    }
    if(j>fixedEnd&&j!=pin&&integrate){
        // Keep the remaining normal clearance, including a frictionless
        // positional repair. An inelastic impulse can already be zero here.
        if(any(hits.skin.n)){
            next.contact=packH(hits.skin.n)|skinPlaneBit;
            next.load=max(0.,dot(next.p-x,hits.skin.n)-hits.skin.depth);
        }else if(glove.normal+ground.normal>0)
            next.contact=packH(unitH(glove.normal*hits.glove.n+
                float3(0,ground.normal,0),float3(0,1,0)));
    }
    if(!j){
        next.velocity=brushH[0].xyz;
        next.gate.z=float(touched);
        next.contact=packH(normal)|skinPlaneBit;
    }
    if(j&&(dt>0||configH.x)){
        FibreStep step=(FibreStep)0;
        step.memory=memory;
        step.before=prev;step.solved=next.p;step.shell=shell;
        step.skin=skin;step.hand=glove;step.ground=ground;
        fibreStep[index]=step;
        next.gate=gatesH[j];
    }
    storeH[index]=next;
}
// Closest point on a finite oriented triangle. Prefer the face normal on
// its interior and the outward radial direction on its Voronoi edges.
float3 closestSkin(float3 p,float3 a,float3 b,float3 c,float3 N){
    float3 bc=barycentric(p,a,b,c,N);
    if(all(bc>=0))return bc;
    float3 ex=float3(1,0,0),ey=float3(0,1,0),ez=float3(0,0,1);
    float3 ab=edgeBary(p,a,b,ex,ey),bcEdge=edgeBary(p,b,c,ey,ez),ca=edgeBary(p,c,a,ez,ex);
    float3 u=p-a-(b-a)*ab.y,v=p-b-(c-b)*bcEdge.z,w=p-c-(a-c)*ca.x;
    float du=dot(u,u),dv=dot(v,v),dw=dot(w,w);
    return du<dv&&du<dw?ab:dv<dw?bcEdge:ca;
}
float boxDistance2(float3 p,BoxH box){
    float3 d=max(0,max(box.lo.xyz-p,p-box.hi.xyz));
    return dot(d,d);
}
// Three equal intervals per local rest edge. The longest central cut gives
// 15.08 mm / 3 < the 6.1 mm opening in the reference ear section. Exact
// finite-face intersections below also cover a rim between two samples.
// These sites have no state, mass, integration step or independent length.
struct EarSite {float d2;float3 closest,normal;};
void earSite(inout EarSite site,float3 p,float3 a,float3 b,float3 c,float3 N){
    float3 bc=closestSkin(p,a,b,c,N);
    float3 q=a+(b-a)*bc.y+(c-a)*bc.z;
    float d=dot(p-q,p-q);
    if(d<site.d2){site.d2=d;site.closest=q;site.normal=N;}
}
void considerEar(EarSite site,float3 p,float u,float radius,inout float clearance,
                 inout float4 supportPlane,inout float location){
    if(!any(site.normal))return;
    float3 delta=p-site.closest;
    bool inside=dot(delta,site.normal)<0;
    float gap=(inside?-1:1)*sqrt(site.d2)-radius;
    if(gap>=clearance)return;
    float3 n=normalize(site.normal);
    if(!inside)n=unitH(delta,n);
    supportPlane=float4(n,dot(n,site.closest));
    location=u;clearance=gap;
}
// After longitudinal and bending corrections the guide can lie behind
// another triangle. Recompute the finite surface and follower clearance
// here. This is a position repair, never a second contact impulse.
[numthreads(64,1,1)]
void HairProject(uint i:SV_DispatchThreadID){
    if(i>=countsH.z*HAIR_POINTS||i%HAIR_POINTS==0)return;
    if(storeH[i-i%HAIR_POINTS].gate.w!=0)return;
    RootH r=physicalRoot(i/HAIR_POINTS);
    NodeH s=storeH[i];
    float3 p=s.p;
    float radius=.5*r.diameter;
    float reach=asfloat(r.guide)+radius;
    // At startup search one segment around each point. The closed head
    // handles deep overlaps separately. Use actual travel thereafter.
    float3 ref=fibreStep[i].before;
    float ds=r.drop*physicsH.x/(HAIR_POINTS-1);
    if(i%HAIR_POINTS==clasp(i/HAIR_POINTS,ds))return;
    float bound=max(reach,(configH.x?ds:length(p-ref))+radius);
    HeadFrame frame=headFrameH();
    float3 parent=solvedParent(i);
    bool localEar=earRegion(frame,parent,p,reach);
    float4 shell=fibreStep[i].shell;
    // An edge that moved into the head during length resolution can
    // fall outside the predictor's coverage. Only then find a new plane.
    if(!any(shell.xyz))shell=headPlaneH(frame,p,reach);
    if(any(shell.xyz)&&headGap(shell,p)<=reach){
        float gap=headGap(shell,p)-radius;
        // Keep the skull and eye inequalities active even inside the ear box.
        if(gap<0){
            s.p-=gap*shell.xyz;
            if(recordEvents&&gap< -radius)InterlockedAdd(eventsH[15],1);
        }
        s.contact=packH(shell.xyz)|skinPlaneBit;
        if(gap<0&&extentH.z>0&&!configH.x&&!clothTree.w){
            float3 q=s.p-radius*shell.xyz;
            s.velocity=(q-onHead(priorHead(),inHead(frame,q)))/extentH.z;
            s.contact|=latePlaneBit;
        }
        s.load=max(0.,gap);
        if(!localEar){storeH[i]=s;return;}
        p=s.p;
    }
    float best=bound*bound;
    float3 siteA=lerp(parent,p,1./3.),siteB=lerp(parent,p,2./3.);
    EarSite A=(EarSite)0,B=(EarSite)0;
    A.d2=B.d2=reach*reach;
    float entry=1,exitU=0;
    float4 entrance=0;
    float3 edgeLo=min(parent,p)-reach,edgeHi=max(parent,p)+reach;
    float3 closest=0,normal=0,move=0;
    // A direct child was just admitted using this point, chord and
    // best distance. Only a deferred sibling needs retesting: another
    // leaf may have tightened best while we were away.
    uint k=1,pending=0;
    bool admitted=false,onEdge=false;
    [loop]while(k){
        [branch]if(!admitted){
            BoxH box=boxH[k].skin;
            onEdge=localEar&&all(box.hi>=edgeLo)&&all(box.lo<=edgeHi);
            admitted=onEdge||boxDistance2(p,box)<=best;
        }
        if(admitted){
            if(k<countsH.x){
                BoxH l=boxH[2*k].skin,rBox=boxH[2*k+1].skin;
                float left=boxDistance2(p,l),right=boxDistance2(p,rBox);
                bool edgeL=false,edgeR=false;
                [branch]if(onEdge){
                    edgeL=all(l.hi>=edgeLo)&&all(l.lo<=edgeHi);
                    edgeR=all(rBox.hi>=edgeLo)&&all(rBox.lo<=edgeHi);
                }
                bool takeL=edgeL||left<=best,takeR=edgeR||right<=best;
                if(takeL&&takeR)pending|=1u<<firstbithigh(k);
                if(takeL||takeR){
                    bool goRight=!takeL||(takeR&&right<left);
                    k=2*k+uint(goRight);
                    onEdge=goRight?edgeR:edgeL;
                    continue;
                }
            }else if(sourceH[k-countsH.x].w<3){
                TriH t=triH[k-countsH.x];
                float3 a=t.a.xyz,b=t.b.xyz,c=t.c.xyz;
                float3 N=cross(b-a,c-a);
                if(any(N)){
                    // Reuse the same BVH leaf for all three sites, without
                    // shrinking the chord search to the nearest endpoint.
                    [branch]if(onEdge){
                        // Same final-pose bounds as HairFaces, directly
                        // from the three vertices already in registers.
                        BoxH box;
                        box.lo=min(a,min(b,c));box.hi=max(a,max(b,c));
                        if(boxDistance2(siteA,box)<=A.d2)earSite(A,siteA,a,b,c,N);
                        if(boxDistance2(siteB,box)<=B.d2)earSite(B,siteB,a,b,c,N);
                        float left=dot(parent-a,N),right=dot(p-a,N);
                        if(left*right<0){
                            float u=left/(left-right);
                            if(all(barycentric(lerp(parent,p,u),a,b,c,N)>=0)){
                                if(left>0&&u<entry){
                                    float3 n=normalize(N);
                                    entrance=float4(n,dot(n,a));entry=u;
                                }
                                if(right>0)exitU=max(exitU,u);
                            }
                        }
                    }
                    float3 bc=closestSkin(p,a,b,c,N);
                    float3 q=a+(b-a)*bc.y+(c-a)*bc.z;
                    float d=dot(p-q,p-q);
                    if(d<=best){
                        best=d;closest=q;normal=N;
                        move=(a-t.oldA.xyz)*bc.x+(b-t.oldB.xyz)*bc.y+(c-t.oldC.xyz)*bc.z;
                    }
                }
            }
        }
        if(!pending)break;
        uint level=firstbithigh(pending);
        pending^=1u<<level;
        k=(k>>(firstbithigh(k)-level-1))^1u;
        admitted=false;
    }
    if(any(normal)){
        float3 delta=p-closest;
        bool inside=dot(delta,normal)<0;
        if(inside||best<=reach*reach){
            float3 n=inside?normalize(normal):unitH(delta,normalize(normal));
            float gap=(inside?-1:1)*sqrt(best)-radius;
            if(gap<0){
                s.p=closest+radius*n;
                if(extentH.z>0&&!configH.x)
                    s.velocity=move/extentH.z; // late plane carrier, consumed by HairFinish
                if(recordEvents&&inside)InterlockedAdd(eventsH[15],1);
            }
            s.contact=packH(n)|skinPlaneBit;
            if(gap<0)s.contact|=latePlaneBit;
            s.load=max(0.,gap);
        }
    }
    if(localEar){
        // A newly found support stays active after a real-skin correction.
        if(any(shell.xyz)&&headGap(shell,p)<=reach&&!any(s.gate.xyz))s.gate=shell;
        float4 ear=0;
        float u=0,clearance=reach;
        considerEar(A,siteA,1./3.,radius,clearance,ear,u);
        considerEar(B,siteB,2./3.,radius,clearance,ear,u);
        // Two external endpoints can straddle the entire thin rim.
        // Keep the entry side for a finite through-crossing.
        if(entry<exitU&&clearance>=0){ear=entrance;u=(entry+exitU)*.5;}
        fibreStep[i].earPlane=ear;
        fibreStep[i].earU=u;
    }
    storeH[i]=s;
}

float rankH(uint id){return (float((id*0x9e3779b9u)>>8)+.5)/16777216.;}
// The VS coverage is the norm of a projected unit ribbon normal. Bound it
// over every possible side and root displacement in a ball around the node.
// A perspective divide can magnify both the derivative and the width.
float boundH(float3 p,float radius,float halfDiameter,uint eye){
    float4 clipPos=mul(float4(p,1),vpH[eye]);
    float3x4 m=(float3x4)vpH[eye];
    float3 w=m._m03_m13_m23;
    float wMin=clipPos.w-radius*length(w);
    if(wMin<=0)return 1;
    float3 dx=m._m00_m10_m20-w*(clipPos.x/clipPos.w);
    float3 dy=m._m01_m11_m21-w*(clipPos.y/clipPos.w);
    // Largest singular value of the 2 x 3 pixel Jacobian. The old
    // Frobenius norm included both axes even for an isotropic view.
    dx*=extentH.x;dy*=extentH.y;
    float a=dot(dx,dx),b=dot(dy,dy),c=dot(dx,dy);
    float major=sqrt(.5*(a+b+length(float2(a-b,2*c))));
    // ||J(p+d)|| <= ||J(p)|| * w(p)/wMin before the final divide.
    return major*(halfDiameter/wMin)*(clipPos.w/wMin);
}
// Points outside a convex surface can still form a chord through it.
// Use the two already computed supporting planes. The combination
// b*n0 + a*n1 is orthogonal to the edge, so its signed clearance is
// constant along the segment. Nonnegative clearance puts every point
// outside at least one of the two planes, including between nodes.
groupshared float4 skinPlaneH[HAIR_GROUP];
groupshared float4 earPlanes[HAIR_GROUP+1];
groupshared float earLocations[HAIR_GROUP+1];
// Map a virtual contact to the free endpoints. The denominator is the
// squared barycentric gradient with equal nodal masses. A fixed endpoint
// contributes no inverse mass. Separated sites restrict follower offsets only.
float4 earLimit(uint edge,uint lane,uint fixedEnd,float radius,float ds){
    float4 plane=earPlanes[edge];
    if(!any(plane.xyz)||lane<=fixedEnd)return 0;
    float u=earLocations[edge];
    float a=edge-1>fixedEnd?1-u:0,b=u;
    float w=edge==lane?b:a;
    if(w==0)return 0;
    float gap=headGap(plane,lerp(positionsH[edge-1],positionsH[edge],u))-radius;
    // At a fixed follicle a crossing very near u=0 can request an
    // arbitrarily long edge. Only enforce attainable half-spaces.
    if(a==0&&headGap(plane,positionsH[edge-1])+u*ds<radius)return 0;
    float change=gap<0?-gap*w/(a*a+b*b):-gap/(a+b);
    return float4(plane.xyz,dot(positionsH[lane],plane.xyz)+change);
}
float3 supportEdge(uint j,float3 dp){
    float4 A=skinPlaneH[j-1],B=skinPlaneH[j];
    float3 edge=positionsH[j]-positionsH[j-1];
    if(j==1){
        // A follicle is fixed on the skin. The first edge must leave its
        // tangent plane outwards, even if the other end is already free.
        return dp-A.xyz*min(0.,dot(edge+dp,A.xyz));
    }
    if(dot(A.xyz,B.xyz)<=0)return dp;
    float a=-dot(edge,A.xyz),b=dot(edge,B.xyz);
    if(a<=0||b<=0)return dp;
    float3 normal=b*A.xyz+a*B.xyz;
    float depth=a*b-b*A.w-a*B.w;
    return dp+normal*max(0.,(depth-dot(normal,dp))/dot(normal,normal));
}

[numthreads(HAIR_GROUP,1,1)]
void HairFinish(uint guide:SV_GroupID,uint lane:SV_GroupIndex){
    uint base=guide*HAIR_POINTS,index=base+lane;
    NodeH follicle=storeH[base];
    if(follicle.gate.w!=0)return;
    NodeH node=storeH[index];
    RootH r=physicalRoot(guide);
    float radius=.5*r.diameter,dt=extentH.z;
    uint count=population[guide][firstbithigh(configH.z)-29];
    uint fixedEnd=any(follicle.velocity)?1:0;
    uint pin=clasp(guide,r.drop*physicsH.x/(HAIR_POINTS-1));
    bool advance=dt>0&&!configH.x&&!groom.y&&hairLengthRatio==1&&groom.w==HAIR_POINTS;
    positionsH[lane]=node.p;
    float3 n=(node.contact&skinPlaneBit)?normalize(unpackH(node.contact)):0;
    skinPlaneH[lane]=float4(n,node.load);
    gatesH[lane]=lane?node.gate:0;
    if(!lane){
        movingH=0;gatesH[HAIR_POINTS]=0;
        earPlanes[0]=earPlanes[HAIR_POINTS]=0;
    }else{
        earPlanes[lane]=fibreStep[index].earPlane;
        earLocations[lane]=fibreStep[index].earU;
    }
    GroupMemoryBarrierWithGroupSync();
    float3 p=node.p;
    if(lane){
        FibreStep step=fibreStep[index];
        float3 dp=0;
        // The closed scalp already supplies both planes to HairSolve.
        // Use the triangle chord construction only away from that shell.
        if(!any(gatesH[lane].xyz)&&!any(gatesH[lane+1].xyz)){
            if(lane+1<HAIR_POINTS&&!(fixedEnd&&lane==1))dp=supportEdge(lane+1,dp);
            dp=supportEdge(lane,dp);
        }else if(lane==1)dp=supportEdge(1,dp);
        p+=dp;
        Contacts hits=(Contacts)0;
        if(advance&&count&&lane>fixedEnd&&lane!=pin){
            hits.skin=guideHit[index];
            if(firstH.w&24)hits.glove=guideHit[index+countsH.z*HAIR_POINTS];
            if(any(hits.glove.n)&&control[hits.glove.part-3]==1)
                p+=max(0.,hits.glove.depth-dot(p-workH[index],hits.glove.n))*hits.glove.n;
        }
        // Resolve local offsets after the glove, before enforcing the
        // protected skull. Never feed this clearance back as velocity.
        float4 ear=0;
        [branch]if(lane>fixedEnd&&(any(earPlanes[lane].xyz)||any(earPlanes[lane+1].xyz))){
            float ds=r.drop*physicsH.x/(HAIR_POINTS-1);
            float4 a=earLimit(lane,lane,fixedEnd,radius,ds);
            float4 b=earLimit(lane+1,lane,fixedEnd,radius,ds);
            // Unlike adjacent convex supports, opposite sides of a fold
            // need not intersect. Never invert their nearly singular pair.
            p-=min(0.,headGap(a,p))*a.xyz;
            p-=min(0.,headGap(b,p))*b.xyz;
            ear=(!any(a.xyz)||(any(b.xyz)&&headGap(b,p)<headGap(a,p)))?b:a;
        }
        p=outsideHead(p,gatesH[lane],gatesH[lane+1],radius);
        p.y=max(p.y,floorH(p)+radius);
        ContactMemory memory=(ContactMemory)0;
        float3 v=0;
        if(lane==pin){p=node.p;ear=0;}
        if(advance&&lane>fixedEnd&&lane!=pin){
            float ds=r.drop*physicsH.x/(HAIR_POINTS-1);
            float rho=physicsH.z*((configH.w&2)?1.30:1);
            float inv=4/(3.14159265*r.diameter*r.diameter*ds*rho*max(1u,count));
            float3 prev=step.before;
            Hit floor=floorHit(p,radius);
            recall(floor,step.memory.slab,prev);
            // Keep the physical step and its contact loads together.
            // Neither HairProject nor the final chord clearance is motion
            // that can be given back to the body or the cloth as an impulse.
            float3 travel=step.solved-prev;
            inelastic(travel,hits.skin,inv,step.skin);
            inelastic(travel,hits.glove,inv,step.hand);
            inelastic(travel,floor,inv,step.ground);
            // Express the actual and predicted steps in the same moving
            // frame. A free flight (predicted == accepted) remains inertial.
            // No node is parented to the head or assigned its angular speed.
            float3 carrier=clothTree.w?0:onHead(headFrameH(),inHead(priorHead(),prev))-prev;
            bool stuck=false;
            if(step.skin.normal>0){carrier=hits.skin.move-hits.skin.w*loadVector(hits.skin,step.skin);stuck=!step.skin.sliding;}
            if(step.hand.normal>0){carrier=hits.glove.move;stuck=!step.hand.sliding;}
            if(step.ground.normal>0){carrier=0;stuck=!step.ground.sliding;}
            float3 incident=stuck?carrier:projectedTravel(workH[index]-prev,travel,carrier);
            Lambda impact=(Lambda)0;
            v=incident/dt;
#ifdef LARA_TRACE
            if(index==trackedAt(HAIR_POINTS)){
                GuideSample info=(GuideSample)0;
                traceLoads(info,step.skin,step.hand,step.ground,impact);
                info.carrier=carrier/dt;
                info.velocity=v; // before the late plane and floor velocity projection
                info.prediction=incident/dt;
                info.strands=1; // the moving branch actually ran
                traceH.Store<GuideSample>(guideImpulse*guideBytes,info);
            }
#endif
            if(node.contact&latePlaneBit)
                v-=min(0.,dot(v-node.velocity,n))*n;
            if(p.y<=floorH(p)+radius)v.y=max(0.,v.y);
            transmit(hits.skin,step.skin,dt,0);transmit(hits.glove,step.hand,dt,1);
            transmit(floor,step.ground,dt,4);
            memory.skin=remember(hits.skin,step.skin,prev);
            memory.hand=remember(hits.glove,step.hand,prev);
            memory.slab=remember(floor,step.ground,prev);
            float3 motion=p-prev;
            // Reuse an exact fixed point only. A moving support, an active
            // contact exchange or a nonzero velocity must still be resolved.
            if(any(motion)||any(v)||step.skin.normal>0||step.hand.normal>0||impact.normal>0)
                InterlockedOr(movingH,1);
#ifdef LARA_TRACE
            if(recordEvents&&lane==HAIR_POINTS-1)InterlockedMax(eventsH[7],asuint(length(motion)));
#endif
        }
        fibreStep[index].memory=memory;
        storeH[index].p=p;
        // Reconstruct followers on the same side of the ear. Their skull
        // planes are independently enforced in HairVS.
        if(any(ear.xyz)&&(!node.contact||headGap(ear,p)<node.load)){
            node.contact=packH(ear.xyz)|skinPlaneBit;
            storeH[index].load=max(0.,headGap(ear,p));
        }
        storeH[index].contact=node.contact&~latePlaneBit;
        storeH[index].velocity=v;
    }
    GroupMemoryBarrierWithGroupSync();
#ifdef LARA_TRACE
    // Only the Y pipeline reads final edge residuals. The barrier above
    // still publishes movingH for the sleep decision in both pipelines.
    if(recordEvents){
        positionsH[lane]=p;
        GroupMemoryBarrierWithGroupSync();
        if(lane>fixedEnd&&advance){
            float residual=abs(length(p-positionsH[lane-1])-r.drop*physicsH.x/(HAIR_POINTS-1));
            uint error=WaveActiveMax(asuint(residual));
            if(WaveIsFirstLane())InterlockedMax(eventsH[6],error);
        }
    }
#endif
    if(!lane&&pin==HAIR_POINTS&&!movingH&&advance&&!configH.w)
        storeH[index].gate=float4(control.xy,follicle.gate.z,1);
}
groupshared uint radiusBits,coverageBits;
groupshared float3 liftNormal,liftAlong;
groupshared float ribbonWidth;
groupshared float3 lockX,lockY,lockZ;
groupshared uint lockPin;
groupshared float lockSpan,lockRatio;
// On leaving the scalp, a flat translation along the comb direction
// puts neighbouring hairs on top of each other. Roll that component
// out from the skin, keeping the lateral spacing and the original radius.
// The projected tangent vanishes continuously at normal incidence.
float3 liftRoot(float3 offset){
    float3 n=liftNormal;
    float3 flat=offset-dot(offset,liftAlong)*liftAlong;
    flat-=dot(flat,n)*n;
    return flat+sqrt(max(0.,dot(offset,offset)-dot(flat,flat)))*n;
}
float3 fibreColour(uint id,float2 dye){
    float hue=lerp(dye.x,dye.y,finishH.y);
    float3 tint=lerp(colours[id%4].rgb,colours[hue<0?4:5].rgb,abs(hue)*finishH.x);
    uint3 rgb=uint3(round(tint));
    // Preserve the same 8-bit quantization before conversion to linear.
    return pow(float3(rgb&255)/255.,2.2);
}
// Tail after the maximum draw range. One light field for all fibres of
// this section and both eyes. The direction is the first angular moment.
uint drawCapacity(){return countsH.w;}
uint lightAt(uint i){return visibleAt(drawCapacity())+2*i;}
void addScalpLight(ScalpLight light,float3 p,inout float3 flux,inout float3 moment){
    // scene.hlsl ShadeLight: same directional bit, finite source, range
    // and spotlight cone. This pass does not sample the scene shadow atlas.
    bool sun=(uint(light.parameters.z)&2u)!=0;
    float3 d=sun?-light.directionOuter.xyz:light.positionRadius.xyz-p;
    float d2=dot(d,d),r=light.positionRadius.w;
    if(d2<=0||(!sun&&d2>=r*r)||light.colorPower.w<=0)return;
    float3 l=d*rsqrt(d2);
    float power=light.colorPower.w;
    if(!sun){
        float ratio2=d2/(r*r);
        float fade=saturate(1-ratio2*ratio2);
        power*=fade*fade/max(16.9667263,d2);
        if(light.directionOuter.w>-1&&(uint(light.parameters.z)&8u)==0)
            power*=saturate((dot(-l,light.directionOuter.xyz)-light.directionOuter.w)/
                             max(.00001,light.parameters.x-light.directionOuter.w));
    }
    float3 rgb=light.colorPower.rgb*power;
    flux+=rgb;
    moment+=l*(rgb.r+rgb.g+rgb.b);
}
// Pinch the drawn section to the area of its fibres and then let it
// open again. Return radius scale and its derivative per guide edge.
float2 clipSection(uint j){
    if(lockPin>=HAIR_POINTS)return float2(1,0);
    float d=(float(j)-lockPin)/lockSpan;
    float t=saturate(abs(d));
    return float2(lerp(lockRatio,1,t*t*(3-2*t)),(1-lockRatio)*6*t*(1-t)*sign(d)/lockSpan);
}
// Optical support counts the whole drawable population, before coverage
// selection. Turning an eye must not change the amount of light in a lock.
// Count, root buffer start and draw list start for this density.
uint3 drawRange(uint g){return population[(2+fabricH.x)*countsH.z+g].xyz;}
// Cross-section of the local lock. The packed area sets the lower
// bound on breadth even at a clasp or at the end of a wet guide.
float sectionBreadth(uint g,float n,float width,float scale){
    return max(2*asfloat(guidesH[g].guide)*scale,sqrt(n)*width);
}
float sectionVisibility(uint guide,uint j,float count,float3 p,float3 l,float pinch){
    float u=float(j)/(HAIR_POINTS-1);
    float wet=(configH.w&2)?1-u:1;
    float span=sectionBreadth(guide,count,ribbonWidth,wet*pinch);
    float taper=sqrt(saturate((1-u)*(fitSamples-1)));
    // Average exp(-tau*x) over the full cross-section. A lone fibre
    // cannot shadow itself. Subtract it before evaluating the optical path.
    float tau=max(0.,count-1)*ribbonWidth*taper/span;
    float own=tau>0?(1-exp(-tau))/tau:1;
    float depth=0;
    // Use the existing scalp neighbourhood, but after HairFinish and
    // ApplyLoads. It is a local estimate, not a scene-wide shadow query.
    uint2 fan=population[countsH.z+guide].xy;
    [loop]for(uint k=0;k<fan.y;k++){
        uint g=population[fan.x+k].x;
        float n=drawRange(g).x;
        if(!n)continue;
        float width=control.w;
        float other=sectionBreadth(g,n,width,wet);
        float radius=(span+other)*.5;
        float3 d=storeH[g*HAIR_POINTS+j].p-p;
        float along=dot(d,l);
        // A parabolic projected footprint integrates to half a disc.
        // Double its weight so the kernel preserves total optical area.
        float overlap=saturate(1-dot(d,d)/(radius*radius));
        float front=saturate(.5+.5*along/radius);
        depth+=2*overlap*front*n*width*other/(radius*radius)*taper;
    }
    return own*exp(-depth);
}
// Blending needs repeatable submission order at 1x. Store one header per
// guide, two 32-bit masks per 64 roots and a compact list of drawing slots.
// Each guide starts on its own mask boundary even for sparse populations.
uint guideAt(uint g){return lightAt(countsH.z*HAIR_POINTS)+g;}
uint masksAt(uint g,uint start){return guideAt(countsH.z+g)+start/64;}
uint orderAt(uint dst){return masksAt(countsH.z,drawCapacity())+1+dst;}
// Append a second copy of the packed node lighting only
// for the wisps of a lead guide. The vertex shader reads one of the two.
uint wispAt(uint i){return orderAt(drawCapacity())+2*i;}
uint frameAt(uint i){return wispAt(countsH.z*HAIR_POINTS)+i;}
static const uint wispBit=0x80000000u;
struct CrownLock {
    uint leader;
    float radius,lift,gather;
    float side,back,phase,cycles;
};
StructuredBuffer<CrownLock> crownLocks:register(t7);
groupshared CrownLock crown;
groupshared float3 crownCenter,crownPin;
groupshared float crownStep,crownReach,claspRoom;
groupshared uint leaderPin;
groupshared float3 silhouette[64],escape[64];

// Both displacements are relative to the final simulated position. All
// coordinates follow the moving scalp or the current section of a lock.
void shapeCrown(uint guide,uint j,uint index){
    silhouette[j]=escape[j]=0;
    // No leader attraction, crest or scripted loop below a clasp.
    if(j<=1||j>=lockPin||crown.radius<=0)return;
    NodeH node=storeH[index];
    // A supported hand/floor sample follows the physical brush exactly.
    if(node.contact!=0&&(node.contact&skinPlaneBit)==0)return;
    float3 p=node.p,radial=unitH(p-crownCenter,liftNormal);
    float3 outAxis=crown.side*lockX+crown.back*lockZ;
    float radius=crown.radius,diameter=2*radius;
    float distance=(j-1)*crownStep;
    float open=smoothstep(0,diameter,distance);
    float u=float(j)/(HAIR_POINTS-1);
    // The root and brushed departure are untouched. Let the crown rise
    // across one lock diameter and subside over the width of the head.
    float crest=1-smoothstep(diameter,diameter+2*crownReach,distance);
    uint mode=passH&3;
    float volume=exp2(float((passH>>2)&15)/10.);
    float3 offset=radial*(crown.lift*crest*volume);
    // Only Ondulé has a common planar wave. Curly fibres turn around
    // the transported axis instead of amplifying that wave.
    float wave=mode==1?sin(6.28318530718*(crown.phase+u*physicsH.x*crown.cycles)):0;
    offset+=outAxis*(radius*.5*(wave+crest)*volume);

    // Draw neighbouring guides towards the moving leader. If brushing
    // separates the trajectories by a lock diameter, the attraction
    // at that sample is zero. No write to the guide or contact buffers.
    if(guide!=crown.leader&&(lockPin<HAIR_POINTS)==(leaderPin<HAIR_POINTS)){
        float3 d=storeH[crown.leader*HAIR_POINTS+j].p-p;
        float join=1-smoothstep(radius,diameter,length(d));
        // Divergent strokes open the part wherever the player combs.
        uint leader=crown.leader*HAIR_POINTS,base=guide*HAIR_POINTS;
        float3 here=unitH(storeH[base+1].p-storeH[base].p,liftNormal);
        float3 there=unitH(storeH[leader+1].p-storeH[leader].p,here);
        offset+=d*(crown.gather*join*saturate(dot(here,there)));
    }

    // Pin position and capture length come from the current fit. Gather
    // the full lock in the plane of its clasp, peaking just upstream.
    float freeSection=1;
    if(lockPin<HAIR_POINTS){
        float t=saturate(abs(float(j)-lockPin)/lockSpan);
        freeSection=t*t*(3-2*t);
        offset*=freeSection;
        if(j<lockPin){
            float3 n=unitH(crownPin-crownCenter,lockZ);
            float3 toPin=crownPin-p;
            float peak=4*freeSection*(1-freeSection);
            offset+=(toPin-n*dot(n,toPin))*(1-freeSection)+radial*(radius*peak);
        }
    }
    // An outward loop leaves a small cohort of a leading guide and
    // rejoins it with zero slope, either before the pin or at the tip.
    float3 loop=0;
    if(mode==1&&guide==crown.leader&&(configH.w&2)==0){
        float end=float(lockPin<HAIR_POINTS?lockPin:HAIR_POINTS-1);
        // Vary the departure along the lock. One wavelength is enough
        // to lift and return. On a short section use the available span.
        float waves=max(1.,crown.cycles*physicsH.x*(end-1)/(HAIR_POINTS-1));
        float arc=saturate((j-1)*waves/(end-1)-crown.phase*(waves-1));
        float window=4*arc*(1-arc);
        float3 away=unitH(outAxis+radial*crest,outAxis);
        loop=away*(diameter*window*window*freeSection);
    }
    // Prevent inward motion near the skull even when the original guide
    // was too far from the skin to need a contact plane. The usual gate,
    // ear, floor and hand clips still run on the final vertex positions.
    float slack=max(0.,length(p-crownCenter)-crownReach);
    offset-=radial*min(0.,dot(offset,radial)+slack);
    loop-=radial*min(0.,dot(loop,radial));
    // Preserve the space around the helix. Fade across the group's
    // physical radius instead of snapping as the head crosses a sample.
    float3 h=p-crownCenter;
    float3 local=float3(abs(dot(h,lockX)),dot(h,lockY),dot(h,lockZ));
    float3 ear=max(earLo.xyz-local,max(local-earHi.xyz,0));
    open*=smoothstep(0,diameter,length(ear));
    open*=smoothstep(0,diameter,p.y-floorH(p));
    float3 bodyShift=offset*open,tuftShift=(offset+loop)*open;
    if(node.contact!=0){
        float3 n=normalize(unpackH(node.contact));
        bodyShift-=min(dot(bodyShift,n)+node.load,0)*n;
        tuftShift-=min(dot(tuftShift,n)+node.load,0)*n;
    }
    // Match the coordinates HairVS unpacks when bounding the ribbons.
    silhouette[j]=f16tof32(f32tof16(bodyShift));
    escape[j]=f16tof32(f32tof16(tuftShift));
}
// Only the span from follicle to clasp is re-spaced. Work on the two
// visible centre lines, including wet convergence, never on storeH.
groupshared float3 clipEdge[64],evenMain[64],evenTuft[64];
groupshared float2 fitMain,fitTuft;
float wetScale(uint j){return (configH.w&2)?1-float(j)/(HAIR_POINTS-1):1;}
float3 drawnShift(uint j,bool tuft){
    return (tuft?escape[j]:silhouette[j])*wetScale(j);
}
// Let a long edge give up half its difference with its shorter neighbour.
// The point slides along the longer edge, at most to its midpoint and
// never beyond the amount added to that edge. Keep both ends, the brush
// direction, hand contacts and the protected ear region in place.
float3 balanceEdges(uint j,bool tuft){
    float3 x=drawnShift(j,tuft);
    if(j<=1||j==lockPin||!any(x))return x;
    float3 a=clipEdge[j]+x-drawnShift(j-1,tuft);
    float3 b=clipEdge[j+1]+drawnShift(j+1,tuft)-x;
    float left=length(a),right=length(b);
    float longer=max(left,right);
    float rest=length(left>right?clipEdge[j]:clipEdge[j+1]);
    if(longer<=rest)return x;
    float shift=min(longer-rest,.5*abs(left-right));
    return x+(left>right?-a:b)*(shift/longer);
}
float3 evenShift(uint j,bool tuft){return tuft?evenTuft[j]:evenMain[j];}
// One wave sums arc lengths across the entire captured section, even if
// the hardware wave is narrower than the guide. Return weights of the
// original and re-spaced profiles, relative to the physical guide.
float2 fitExtraLength(bool tuft){
    uint first=1+WavePrefixCountBits(true),stride=WaveActiveCountBits(true);
    float3 lengths=0;
    for(uint j=first;j<=lockPin;j+=stride){
        float3 e=clipEdge[j];
        lengths+=float3(length(e),length(e+drawnShift(j,tuft)-drawnShift(j-1,tuft)),
                        length(e+evenShift(j,tuft)-evenShift(j-1,tuft)));
    }
    lengths=WaveActiveSum(lengths);
    if(claspRoom==0)return 0;
    if(lengths.y<=lengths.x)return float2(1,0);
    float target=lengths.x+(lengths.y-lengths.x)*((2./3.)*claspRoom);
    // If redistribution already trimmed more than requested, blend back
    // towards the initial shape. Otherwise blend towards the bare guide.
    bool restore=lengths.z<target;
    float t=1;
    // Sum of norms of affine edges is convex. Newton from the longer
    // end approaches the target from above. Stop at one fibre radius or
    // when the next value cannot be represented at smaller magnitude.
    [loop]while(true){
        float2 arc=0;
        for(uint k=first;k<=lockPin;k+=stride){
            float3 even=evenShift(k,tuft)-evenShift(k-1,tuft);
            float3 delta=restore?drawnShift(k,tuft)-drawnShift(k-1,tuft)-even:even;
            float3 edge=clipEdge[k]+(restore?even:0)+t*delta;
            float len=length(edge);
            arc+=float2(len,len>0?dot(edge,delta)/len:0);
        }
        arc=WaveActiveSum(arc);
        float error=arc.x-target;
        if(!(error>ribbonWidth*.5&&arc.y>0))break;
        float next=max(0.,t-error/arc.y);
        if(!(next<t))break;
        t=next;
    }
    return restore?float2(t,1-t):float2(0,t);
}
void trimAtClasp(uint guide,uint lane){
    bool tuft=(passH&3)==1&&guide==crown.leader&&(configH.w&2)==0;
    if(lane<=lockPin){
        evenMain[lane]=balanceEdges(lane,false);
        if(tuft)evenTuft[lane]=balanceEdges(lane,true);
    }
    GroupMemoryBarrierWithGroupSync();
    if(WaveActiveAnyTrue(lane==0)){
        float2 body=fitExtraLength(false);
        if(!lane)fitMain=body;
        if(tuft){
            float2 loose=fitExtraLength(true);
            if(!lane)fitTuft=loose;
        }
    }
    GroupMemoryBarrierWithGroupSync();
    if(lane>1&&lane<lockPin){
        float3 main=fitMain.x*silhouette[lane]+fitMain.y*evenMain[lane]/wetScale(lane);
        silhouette[lane]=f16tof32(f32tof16(main));
        if(tuft)escape[lane]=f16tof32(f32tof16(fitTuft.x*escape[lane]+fitTuft.y*evenTuft[lane]));
    }
    GroupMemoryBarrierWithGroupSync();
}
float3 crownSlope(uint j,bool fly){
    if(j>=lockPin)return 0;
    uint a=j-uint(j!=0),b=min(j+1,HAIR_POINTS-1);
    float3 d=fly?escape[b]-escape[a]:silhouette[b]-silhouette[a];
    return d/(b-a);
}
// HairVS consumes just two uint4 loads per node. Store
// local metre deltas and their per-edge derivatives beside half-float
// lighting. World coordinates and the actual simulated state remain FP32.
void crownProfile(uint at,uint4 incoming,uint4 energy,float3 shift,float3 slope){
    drawList[at]=uint4(incoming.xyz|(f32tof16(shift)<<16),incoming.w);
    drawList[at+1]=uint4(energy.xyz|(f32tof16(slope)<<16),energy.w);
}
void storeScalpLight(uint guide,uint j,float count,float3 centre,float2 section){
    float3 p=centre+drawnShift(j,false);
    float3 flux=0,moment=0;
    [loop]for(uint k=0;k<localLights;k++)addScalpLight(scalpLights[k],p,flux,moment);
    if(hasSun)addScalpLight(scalpSun,p,flux,moment);
    float total=flux.r+flux.g+flux.b;
    float direct=total>0?saturate(length(moment)/total):0;
    float3 l=unitH(moment,float3(0,1,0));
    float transmission=count>0?sectionVisibility(guide,j,count,centre,l,section.x):1;
    uint at=lightAt(guide*HAIR_POINTS+j);
    uint4 incoming=uint4(f32tof16(l),f32tof16(direct)|(f32tof16(transmission)<<16));
    uint4 energy=uint4(f32tof16(flux),f32tof16(section.x)|(f32tof16(section.y)<<16));
    crownProfile(at,incoming,energy,silhouette[j],crownSlope(j,false));
    if((passH&3)==1&&guide==crown.leader&&(configH.w&2)==0)
        crownProfile(wispAt(guide*HAIR_POINTS+j),incoming,energy,escape[j],crownSlope(j,true));
}
// One moving normal plane per solved node, shared by all its fibres
// and both eyes. Reflect the previous transverse axis in the tangent
// bisector to transport it without adding twist. No camera or frame seed.
groupshared float3 pathT[64],pathU[64];
void carryAxes(uint guide){
    RootH r=guidesH[guide];
    float3 u=unitH(skinH[r.v.y].p-skinH[r.v.x].p,lockX);
    float3 prev=liftNormal;
    [loop]for(uint k=0;k<HAIR_POINTS;k++){
        float3 t=pathT[k],bisector=unitH(prev+t,0);
        u-=2*dot(u,bisector)*bisector;
        u=unitH(u-t*dot(t,u),u);
        pathU[k]=u;
        prev=t;
    }
}
groupshared uint selectedMask[2];
groupshared uint selectedCount;
[numthreads(64,1,1)]
void HairCull(uint guide:SV_GroupID,uint lane:SV_GroupIndex){
    uint3 slots=drawRange(guide);
    uint count=slots.x,inputBase=slots.y,outputBase=slots.z;
    uint index=guide*HAIR_POINTS+lane;
    float3 origin=storeH[guide*HAIR_POINTS].p;
    bool ordered=layerH==1;
    if(!count){
        if(ordered&&!lane)drawList[guideAt(guide)]=0;
        return;
    }
    if(!lane){
        selectedCount=0;selectedMask[0]=selectedMask[1]=0;
        radiusBits=0;coverageBits=0;
        // Nominal width before individual grain and longitudinal modulation.
        ribbonWidth=control.w;
        liftNormal=normalize(unpackH(storeH[index].contact));
        float3 departure=unitH(storeH[index+1].p-origin,liftNormal);
        liftAlong=departure-dot(departure,liftNormal)*liftNormal;
        HeadFrame h=headFrameH();
        lockX=h.X;lockY=h.Y;lockZ=h.Z;
        float ds=guidesH[guide].drop*physicsH.x/(HAIR_POINTS-1);
        lockPin=clasp(guide,ds);
        CrownLock group=crownLocks[guide];
        crown=group;crownCenter=h.center;crownReach=headMapH[0].y;crownStep=ds;
        float leaderStep=guidesH[group.leader].drop*physicsH.x/(HAIR_POINTS-1);
        leaderPin=clasp(group.leader,leaderStep);
        if(lockPin<HAIR_POINTS){
            crownPin=storeH[index+lockPin].p;
            float span=2*asfloat(guidesH[guide].guide);
            // Geometric mean of lock breadth and length. Clamp to the
            // actual distance to the root so it cannot move the follicle.
            lockSpan=min(float(lockPin),max(1.,sqrt((HAIR_POINTS-1)*span/ds)));
            // The first segment belongs to the brush. A full arch needs
            // one diameter to open, then the taper into the clasp. Use
            // the fitted distance, without rounding up to a whole edge.
            float room=clipPaths[clipStart(guide)].w-ds;
            float space=saturate(room/(2*group.radius+lockSpan*ds));
            // Increasing Bouffant restores more of the drawn arc.
            float puff=float(passH>>6)/10.;
            claspRoom=puff<=.5?2*puff*space:lerp(space,1.,2*puff-1);
            lockRatio=span>0?saturate(ribbonWidth*sqrt(float(count))/span):1;
        }
    }
    GroupMemoryBarrierWithGroupSync();
    float reach=asfloat(guidesH[guide].guide);
    uint largest=asuint(reach);
    float3 firstOffset=0;
    for(uint k=lane;k<count;k+=64){
        float3 offset=drawRootH(rootsH[inputBase+k])-origin;
        if(k==lane)firstOffset=offset;
        // A real skin attachment may be outside the physical disk at
        // node zero. Include it in projection bounds without moving it.
        largest=max(largest,asuint(length(offset)));
    }
    if(lane<HAIR_POINTS){
        shapeCrown(guide,lane,index);
        uint before=uint(lane>0),after=uint(lane+1<HAIR_POINTS);
        pathT[lane]=unitH(storeH[index+after].p-storeH[index-before].p,liftNormal);
    }
    bool captured=lockPin<HAIR_POINTS&&lockPin>2;
    if(captured&&lane&&lane<=lockPin)clipEdge[lane]=storeH[index].p-storeH[index-1].p;
    uint radiusMax=WaveActiveMax(largest);
    if(WaveIsFirstLane())InterlockedMax(radiusBits,radiusMax);
    GroupMemoryBarrierWithGroupSync();
    if(!lane)carryAxes(guide);
    GroupMemoryBarrierWithGroupSync();
    if(captured)trimAtClasp(guide,lane);
    if(lane<HAIR_POINTS){
        float3 p=storeH[index].p;
        float3 u=pathU[lane],v=cross(pathT[lane],u);
        drawList[frameAt(index)]=uint4(f32tof16(u)|(f32tof16(v)<<16),0);
        storeScalpLight(guide,lane,float(count),p,clipSection(lane));
        // Move the projection centre with each lock. Enlarging every
        // guide's radius by the full lift would overdraw fine fibres at
        // close range. Only lead guides have a second centre to bound.
        float3 centre=p+drawnShift(lane,false);
        float width=0,halfWidth=ribbonWidth*(1+gaugeStep)*.5;
        for(uint eye=0;eye<uint(control.z);eye++){
            width=max(width,boundH(centre,asfloat(radiusBits),halfWidth,eye));
            if((passH&3)==1&&guide==crown.leader&&(configH.w&2)==0)
                width=max(width,boundH(p+escape[lane],asfloat(radiusBits),halfWidth,eye));
        }
        uint coverageMax=WaveActiveMax(asuint(width));
        if(WaveIsFirstLane())InterlockedMax(coverageBits,coverageMax);
    }
    GroupMemoryBarrierWithGroupSync();
    // For a circular arc the chord error is at most R*angle^2/8.
    // Use the larger eye projection and half a pixel (or half a
    // resolved hair width). Only the dry curl draw is subdivided.
    // Keep the root-to-brush edge and all original guide vertices.
    if(!lane&&(passH&3)>=2&&(configH.w&2)==0){
        float pixels=reach*saturate(asfloat(coverageBits))/(ribbonWidth*(1+gaugeStep));
        float turns=sqrt(2.*(fitSamples-1));
        uint steps=max(1u,uint(ceil(3.14159265*turns*sqrt(pixels)/(HAIR_POINTS-1))));
        InterlockedMax(drawList[0].x,2u*(2u+(HAIR_POINTS-2)*steps));
    }
    for(uint block=0;block<count;block+=64){
        uint j=block+lane;
        DrawRootH item=rootsH[inputBase+min(j,count-1)];
        uint id=item.id;
        // The filtered rank extends at most to the diagonal of a pixel.
        // Keep the whole transition band for either eye, including tips.
        bool keep=j<count&&rankH(id)<=sqrt(2.)*asfloat(coverageBits);
        uint dst=outputBase+j;
        if(ordered){
            if(keep)InterlockedOr(selectedMask[lane/32],1u<<(lane%32));
            GroupMemoryBarrierWithGroupSync();
            if(!lane){
                uint2 bits=uint2(selectedMask[0],selectedMask[1]);
                drawList[masksAt(guide,outputBase)+block/64]=uint4(bits,0,0);
                selectedCount+=countbits(bits.x)+countbits(bits.y);
                selectedMask[0]=selectedMask[1]=0;
            }
            GroupMemoryBarrierWithGroupSync();
        }else{
            uint survivors=WaveActiveCountBits(keep),base=0;
            if(WaveIsFirstLane()&&survivors){
                InterlockedAdd(drawList[0].y,survivors,base);
                if(recordEvents)InterlockedMax(eventsH[14],base+survivors);
            }
            dst=WaveReadLaneFirst(base)+WavePrefixCountBits(keep);
        }
        if(keep){
            // After ApplyLoads the UAV contains the final rendered skin.
            // Reconstruct once for both eyes and all ribbon vertices.
            float3 offset=firstOffset;
            [branch]if(j!=lane)offset=drawRootH(item)-origin;
            float3 loft=(configH.w&2)?offset:liftRoot(offset);
            if(dot(loft,loft)>reach*reach)loft=unitH(loft,0)*reach;
            FibreDetail strand=rootDetails[id];
            // One full turn, random material orientation. Smooth varies
            // within one follicle spacing, waves at the geometric mean
            // of spacing and radius, curls throughout the guide disk.
            uint mode=passH&3;
            float spacing=rsqrt(float(max(1u,population[guide].z)));
            float amount=mode==0?spacing:mode==1?sqrt(spacing):1;
            float angle=6.28318530718*strand.turn;
            float3 spin=float3(cos(angle),sin(angle),amount);
            float radius=reach*sqrt(strand.amplitude);
            float polished=saturate(finishH.z*(1+strand.grain*gaugeStep));
            float rough=lerp(.71,.34,polished);
            uint at=visibleAt(dst);
            uint start=guide*HAIR_POINTS;
            // A stable Halton subset of the leader leaves together.
            // Fraction = guide radius / lock diameter. The phase is
            // independent of both coverage rank and density selection.
            if(mode==1&&guide==crown.leader&&(configH.w&2)==0&&
               strand.phase.x<(1-crown.gather)*.5)start|=wispBit;
            drawList[at]=uint4(start,asuint(offset));
            drawList[at+1]=uint4(asuint(ribbonWidth),f32tof16(loft)|(f32tof16(spin)<<16));
            drawList[at+2]=uint4(id,asuint(fibreColour(id,item.dye)));
            // Cycles per cut, computed once per visible fibre. Reuse the
            // reference wave scale and its geometric midpoint. Rates vary
            // continuously over an octave of squared frequency.
            float refCycles=sqrt(float(fitSamples-1));
            float pace=mode==0?1.:mode==1?sqrt(refCycles):sqrt(2.)*refCycles;
            float2 rates=pace*rsqrt(1+strand.rate);
            float4 lo=float4(strand.phase,radius,strand.grain);
            float4 hi=float4(rates,strand.aspect,rough);
            drawList[at+3]=f32tof16(lo)|(f32tof16(hi)<<16);
        }
    }
    if(ordered&&!lane)drawList[guideAt(guide)]=uint4(selectedCount,outputBase,count,0);
}
// A single group performs an exclusive scan over the small guide directory.
// 1024 is D3D12's thread-group capacity, not a cap on the number of guides.
// The stable list contains indices only. No vertex or light data is copied.
#define ORDER_THREADS 1024
groupshared uint prefixH[2][ORDER_THREADS];
[numthreads(ORDER_THREADS,1,1)]
void HairOrder(uint lane:SV_GroupIndex){
    uint start=0;
    for(uint groupStart=0;groupStart<countsH.z;groupStart+=ORDER_THREADS){
        uint g=groupStart+lane;
        uint4 entry=0;
        if(g<countsH.z)entry=drawList[guideAt(g)];
        uint bank=0,sum=entry.x;
        prefixH[bank][lane]=sum;
        GroupMemoryBarrierWithGroupSync();
        [unroll]for(uint stride=1;stride<ORDER_THREADS;stride*=2){
            if(lane>=stride)sum+=prefixH[bank][lane-stride];
            bank^=1;
            prefixH[bank][lane]=sum;
            GroupMemoryBarrierWithGroupSync();
        }
        uint dst=start+sum-entry.x;
        start+=prefixH[bank][ORDER_THREADS-1];
        GroupMemoryBarrierWithGroupSync();
        for(uint block=0;block<entry.z;block+=64){
            uint2 bits=drawList[masksAt(g,entry.y)+block/64].xy;
            [unroll]for(uint k=0;k<2;k++){
                uint mask=bits[k];
                while(mask){
                    uint j=block+32*k+firstbitlow(mask);
                    drawList[orderAt(dst++)]=uint4(visibleAt(entry.y+j),0,0,0);
                    mask&=mask-1;
                }
            }
        }
    }
    if(!lane){
        drawList[0].y=start;
        if(recordEvents)eventsH[14]=start;
    }
}
#undef ORDER_THREADS
struct RasterH {
    float4 pos:SV_Position;
    float4 color:COLOR0;
    nointerpolation float rank:TEXCOORD0;
    noperspective float2 edge:TEXCOORD1;
    nointerpolation uint rotation:TEXCOORD2;
};
RasterH projectRibbon(uint v,uint eye,float3 p,float3 tangent,float diameter,uint id,bool scalp){
    RasterH o=(RasterH)0;
    float3 side=unitH(cross(tangent,eyeH[eye].xyz-p),float3(1,0,0));
    float4 center=mul(float4(p,1),vpH[eye]);
    float4 edge=mul(float4(side*diameter*.5,0),vpH[eye]);
    // Expand only in the image plane. Never amplify clip depth or w at a
    // grazing angle, and leave behind-eye vertices for homogeneous clipping.
    float width=0;
    o.pos=center;
    if(center.w>0){
        float2 delta=edge.xy-center.xy*(edge.w/center.w);
        width=length(delta*extentH.xy)/center.w;
        if(width>0){
            float signSide=(v&1)?1.:-1.;
            if(scalp){
                // In single-sample mode the pixel footprint reaches half
                // a pixel past each edge. MSAA supplies its own edge mask.
                float support=max(width,1.)+float(layerH==1);
                o.pos.xy+=delta*(signSide*support/width);
                o.edge=float2(signSide,1)*(.5*support);
            }else o.pos.xy+=delta*signSide/saturate(width);
        }
    }
    // One stable coverage rank per render fibre, shared by both eyes.
    // Golden-ratio permutation, independent of pixels, time and head pose.
    o.rank=rankH(id);
    if(scalp)o.rotation=(id>>2)&3;
    o.color.a=saturate(width);
    return o;
}
// Fixed facial and body fibres keep their original material.
RasterH ribbonH(uint v,uint eye,float3 p,float3 tangent,float diameter,uint id,float3 tint){
    RasterH o=projectRibbon(v,eye,p,tangent,diameter,id,false);
    float3 light=normalize(float3(-1.35,2.99,3.18)-p);
    float cosine=dot(tangent,light);
    float diffuse=sqrt(saturate(1-cosine*cosine));
    float3 lamp=float3(1,.83,.67);
    float3 lit=tint*(1+lamp*diffuse);
    [branch]if(finishH.z>0){
        // Longitudinal lobe on the hair tangent. Use the roughness range
        // of Lara17's existing matte and polished materials.
        float3 h=unitH(light+unitH(eyeH[eye].xyz-p,light),light);
        float th=dot(tangent,h);
        float rough=lerp(.71,.34,finishH.z);
        lit+=lamp*finishH.z*pow(saturate(1-th*th),1/(rough*rough)-1);
    }
    o.color.rgb=lit*finishH.w;
    return o;
}
// R, TT, TRT in the longitudinal plane, evaluated for the actual eye.
// Compact adaptation of PBRT 4 section 9.9 (eta 1.55, scale tilt 2 degrees).
// The chosen swatch is a two-crossing tint. One crossing uses its square root.
// Use the two existing Lara roughness endpoints and a Gaussian in sine space.
float3 scalpLighting(uint4 incoming,uint3 power,float3 t,float3 view,float3 tint,float rough){
    float3 energy=f16tof32(power);
    float direct=f16tof32(incoming.w),transmission=f16tof32(incoming.w>>16);
    float3 l=f16tof32(incoming.xyz);
    float tl=dot(t,l),tv=dot(t,view);
    float incidence=sqrt(saturate(1-tl*tl));
    float projected=sqrt(saturate(1-tv*tv));
    float cosPair=dot(view,l)-tv*tl;
    float back=saturate((incidence*projected-cosPair)*.5);
    float forward=saturate((incidence*projected+cosPair)*.5);
    float slope=(tl+tv)*.5;
    const float tilt=radians(2.);
    const float eta=1.55,f0=((eta-1)*(eta-1))/((eta+1)*(eta+1));
    float f=f0+(1-f0)*pow(1-incidence,5);
    float3 angle=float3(slope+sin(2*tilt),slope-sin(tilt),slope-sin(4*tilt));
    float3 lobes=exp(-.5*angle*angle/(rough*rough));
    float3 r=finishH.z*f*lobes.x*forward;
    float3 a=sqrt(tint);
    float3 tt=a*lobes.y;
    float3 trt=finishH.z*f*tint*lobes.z*forward;
    float3 scattered=lerp(tint,tt,back);
    float3 response=incidence*(r+(1-f)*(1-f)*(scattered+trt));
    // Opposing lights cancel the directional moment, never their energy.
    // The sky uses the mean of the scene's up/down ambient endpoints.
    float3 fill=tint*((.026+.018*.5)*skyAmbient+energy*(1-direct));
    // Split incident energy instead of adding a second light. Sum repeated
    // diffuse returns with single-crossing attenuation a and occlusion q:
    // T * (1 + q*a + (q*a)^2 + ...). Stable also for white dye and T=0.
    float3 loss=1-a;
    // FLT_MIN guards only the removable white/zero-transmission singularity.
    float3 survival=1-(1-transmission)*loss/max(loss+transmission*a,asfloat(0x00800000u));
    float3 bounce=tint*max(0,survival-transmission);
    return finishH.w*(survival*fill+energy*direct*(transmission*response+bounce));
}
// Two continuous parabolic waves and their derivatives per edge.
// Each component is periodic with matching slopes at the wrap.
float2 fibreWave(float2 phase,float2 rate,float u,out float2 slope){
    float2 x=2*frac(phase+rate*u)-1;
    slope=(8./(HAIR_POINTS-1))*rate*(1-2*abs(x));
    return 4*x*(1-abs(x));
}
float2 spinFibre(float2 v,float2 r){
    return float2(v.x*r.x-v.y*r.y,v.x*r.y+v.y*r.x);
}
// Four smooth material controls between successive curls. The same
// boundary value belongs to both intervals, with zero endpoint slope.
float4 curlKnot(uint id,uint knot){
    uint k=id+knot*countsH.w;
    uint4 r=k*4+uint4(0,1,2,3);
    return (float4(((r*r+r)*0x9e3779b9u)>>8)+.5)/16777216.;
}
float2 curlOrbit(uint id,float u,float2 phase,float2 rate,float aspect,bool storm,out float2 velocity){
    const float tau=6.28318530718;
    float handed=phase.y<.5?-1.:1.;
    float angle=tau*(phase.x+rate.x*u),speed=tau*rate.x;
    float radius=1,dr=0,twist=0,dtwist=0;
    float2 center=0,dc=0;
    if(storm){
        // Stretch/compress the pitch, breathe the radius, precess the
        // elliptical section and move the local axis within its disk.
        float track=rate.y*u+phase.y;
        uint k=uint(track);
        float f=frac(track);
        float4 a=curlKnot(id,k),d=curlKnot(id,k+1)-a;
        float4 q=a+d*f*f*(3-2*f),dq=d*(6*f*(1-f)*rate.y);
        angle+=tau*.25*(2*q.x-1);
        speed+=tau*.5*dq.x;
        radius=(1+q.y)*.5;
        dr=.5*dq.y;
        twist=tau*(q.z-.5);
        dtwist=tau*dq.z;
        float2 direction;
        sincos(tau*q.w,direction.y,direction.x);
        center=(1-radius)*direction;
        dc=-dr*direction+(1-radius)*tau*dq.w*float2(-direction.y,direction.x);
    }
    float2 circle;
    sincos(angle,circle.y,circle.x);
    float2 axes=float2(1,handed*rsqrt(1+aspect));
    float2 shape=axes*circle;
    float2 derivative=axes*float2(-circle.y,circle.x)*speed;
    if(storm){
        float2 turn;
        sincos(twist,turn.y,turn.x);
        shape=spinFibre(shape,turn);
        derivative=spinFibre(derivative,turn)+dtwist*float2(-shape.y,shape.x);
    }
    velocity=(dc+dr*shape+radius*derivative)/(HAIR_POINTS-1);
    return center+radius*shape;
}
// Cubic through two simulated positions with the centred endpoint
// tangents. Both derivatives below are relative to one guide edge.
float3 alongGuide(float3 a,float3 b,float3 da,float3 db,float t,out float3 slope){
    float3 c=3*(b-a)-2*da-db,d=da+db-2*(b-a);
    slope=da+t*(2*c+3*t*d);
    return a+t*(da+t*(c+t*d));
}
RasterH HairVS(uint v:SV_VertexID,uint instance:SV_InstanceID,uint eye:SV_ViewID){
    uint at=visibleAt(instance);
    [branch]if(layerH==1)at=visible[orderAt(instance)].x;
    uint4 root=visible[at],colour=visible[at+2];
    uint4 shape=visible[at+1],detail=visible[at+3];
    uint mode=passH&3;
    bool curled=mode>=2&&(configH.w&2)==0;
    uint sampleID=v/2,j=sampleID;
    float f=0;
    if(curled&&sampleID){
        uint steps=(visible[0].x/2-2)/(HAIR_POINTS-2);
        j=1+(sampleID-1)/steps;
        f=float((sampleID-1)%steps)/steps;
    }
    uint idx=(root.x&~wispBit)+j;
    uint lit=(root.x&wispBit)!=0?wispAt(idx):lightAt(idx);
    uint4 incoming=visible[lit],energy=visible[lit+1];
    NodeH s=stateH[idx];
    uint before=uint(j>0),after=uint(j+1<HAIR_POINTS);
    NodeH next=stateH[idx+after];
    float3 axis=(next.p-stateH[idx-before].p)/(before+after);
    float3 shift=f16tof32(incoming.xyz>>16),shiftSlope=f16tof32(energy.xyz>>16);
    float2 section=f16tof32(uint2(energy.w,energy.w>>16));
    float3 position=s.p;
    [branch]if(f>0){
        uint4 lightB=visible[lit+2],energyB=visible[lit+3];
        uint ahead=uint(j+2<HAIR_POINTS);
        float3 endSlope=(stateH[idx+1+ahead].p-s.p)/(1+ahead);
        float3 startSlope=axis,startShift=shift,startShiftSlope=shiftSlope;
        position=alongGuide(s.p,next.p,startSlope,endSlope,f,axis);
        shift=alongGuide(startShift,f16tof32(lightB.xyz>>16),startShiftSlope,
                         f16tof32(energyB.xyz>>16),f,shiftSlope);
        section=lerp(section,f16tof32(uint2(energyB.w,energyB.w>>16)),f);
        // Interpolate the common lighting at the new material samples.
        incoming.xyz=f32tof16(lerp(f16tof32(incoming.xyz),f16tof32(lightB.xyz),f));
        energy.xyz=f32tof16(lerp(f16tof32(energy.xyz),f16tof32(energyB.xyz),f));
        float2 mixLight=lerp(f16tof32(uint2(incoming.w,incoming.w>>16)),
                             f16tof32(uint2(lightB.w,lightB.w>>16)),f);
        incoming.w=f32tof16(mixLight.x)|(f32tof16(mixLight.y)<<16);
    }
    float3 offset=asfloat(root.yzw),loft=f16tof32(shape.yzw);
    float3 spin=f16tof32(shape.yzw>>16);
    float4 lo=f16tof32(detail),hi=f16tof32(detail>>16);
    float edge=float(j)+f,u=edge/(HAIR_POINTS-1);
    float x=2*frac(u*sqrt(float(fitSamples-1))+lo.x)-1;
    float grain=4*x*(1-abs(x));
    float taper=saturate((1-u)*(fitSamples-1));
    float diameter=asfloat(shape.x)*(1+gaugeStep*.5*(lo.w+grain))*sqrt(taper);
    float3 tangentDelta=0;
    if(j){
        offset=loft;
        if(edge>1&&(configH.w&2)==0){
            float2 local,delta;
            if(curled){
                float2 velocity;
                float2 orbit=curlOrbit(colour.x,u,lo.xy,hi.xy,hi.z,mode==3,velocity);
                local=spinFibre(orbit,spin.xy)*lo.z;
                delta=spinFibre(velocity,spin.xy)*lo.z;
            }else{
                float2 slope;
                float2 wave=fibreWave(lo.xy,hi.xy,u,slope);
                float2 axes=float2(1,rsqrt(1+hi.z));
                float2 gain=axes*rsqrt(dot(axes,axes))*spin.z;
                local=spinFibre(float2(1-spin.z,0)+gain*wave,spin.xy)*lo.z;
                delta=spinFibre(gain*slope,spin.xy)*lo.z;
            }
            uint3 frame=visible[frameAt(idx)].xyz;
            float3 axisU=f16tof32(frame),axisV=f16tof32(frame>>16);
            [branch]if(f>0){
                uint3 last=visible[frameAt(idx+1)].xyz;
                float3 t=unitH(axis,cross(axisU,axisV));
                float3 side=lerp(axisU,f16tof32(last),f);
                axisU=unitH(side-t*dot(side,t),axisU);
                axisV=cross(t,axisU);
            }
            float3 curl=local.x*axisU+local.y*axisV;
            float step=sqrt(float(fitSamples-1))/(HAIR_POINTS-1);
            float t=saturate((edge-1)*step),mix=t*t*(3-2*t);
            offset=lerp(loft,curl,mix);
            tangentDelta=(curl-loft)*(6*t*(1-t)*step)+mix*(delta.x*axisU+delta.y*axisV);
        }
        tangentDelta=tangentDelta*section.x+offset*section.y;
        offset*=section.x;
    }else tangentDelta=loft-offset;
    offset+=shift;
    tangentDelta+=shiftSlope;
    // Carry endpoint contact corrections continuously across the edge.
    float3 raw=offset;
    if(j&&s.contact!=0){
        float3 n=normalize(unpackH(s.contact));
        offset-=(1-f)*min(dot(raw,n)+s.load,0)*n;
    }
    if(f>0&&next.contact!=0){
        float3 n=normalize(unpackH(next.contact));
        offset-=f*min(dot(raw,n)+next.load,0)*n;
    }
    if((configH.w&2)!=0){
        tangentDelta=tangentDelta*(1-u)-offset/(HAIR_POINTS-1);
        offset*=1-u;
    }
    float3 p=position+offset;
    if(j){
        float4 following=after?next.gate:0;
        // Inside an edge only its own separating plane spans both ends.
        p=outsideHead(p,f>0?float4(0,0,0,0):s.gate,following,diameter*.5);
        if(p.y<=max(groundH.x,groundH.y)+.5*diameter)
            p.y=max(p.y,floorH(p)+.5*diameter);
    }
    float3 tangent=unitH(axis+tangentDelta,float3(0,-1,0));
    RasterH o=projectRibbon(v,eye,p,tangent,diameter,colour.x,true);
    float3 view=unitH(eyeH[eye].xyz-p,float3(0,0,1));
    o.color.rgb=scalpLighting(incoming,energy.xyz,tangent,view,asfloat(colour.yzw),hi.w);
    return o;
}
// Site ids and layout match HairGroom.h. No contacts, time or history.
// Every point of a short fibre is evaluated on its current skin triangle.
RasterH GroomVS(uint v:SV_VertexID,uint instance:SV_InstanceID,uint eye:SV_ViewID){
    ShortRoot r=attached[instance];
    uint3 ids=r.v;
    float2 uv=r.uv,dir=r.dir;
    [branch]if(r.part>=3&&r.part<upperBase){
        float lift=browTravel[r.part-3];
        bool found=false;
        // Spans are ordered from the outside towards the eye socket.
        [loop]for(uint i=r.v.x;i<r.v.y;i++){
            BrowSpan section=browSpans[i];
            if(lift<section.lo||lift>section.hi)continue;
            ids=firstH.x+section.v;
            uv=section.uv+section.rate*lift;
            dir=section.dir;
            found=true;
            break;
        }
        if(!found)return (RasterH)0;
    }else if(r.part<2)ids+=firstH[r.part];
    SkinH a=finalSkin[ids.x],b=finalSkin[ids.y],c=finalSkin[ids.z];
    float3 ab=b.p-a.p,ac=c.p-a.p;
    float3 origin=positionH.xyz+a.p+uv.x*ab+uv.y*ac;
    float3 n=unitH(a.n+(b.n-a.n)*uv.x+(c.n-a.n)*uv.y,unitH(cross(ab,ac),a.n));
    float3 along=dir.x*ab+dir.y*ac;
    along=unitH(along-n*dot(n,along),unitH(ab,0));
    float t=float(v/2)/layerH;
    // Geometric mean of local rest length and the proportionally cut
    // length, so the full head-hair slider also works on millimetre fibres.
    float extent=r.extent*sqrt(physicsH.x);
    float3 tangent,p;
    if(r.part==2||r.part>=upperBase){
        [branch]if(r.part>=upperBase){
            UpperLash mount=upperLashes[r.part-upperBase];
            float3 xAxis=normalize(ab),zAxis=normalize(cross(ab,ac));
            float3x3 frame=float3x3(xAxis,cross(zAxis,xAxis),zAxis);
            // Open at the visible rim, close on the rolling lid itself.
            origin+=mul(mount.shift,frame)*(1-asfloat(passH));
            n=normalize(mul(mount.forward,frame));
            along=mul(mount.up,frame);
        }
        // Both rows follow the lid. Launch upper lashes out of the
        // opening before curling upward, not into the overlying fold.
        float sn,cs;sincos(t*r.turn,sn,cs);
        tangent=n*cs+along*sn;
        p=origin+(r.turn>0?(n*sn+along*(1-cs))*(extent/r.turn):n*t*extent);
    }else{
        // Circular arc of prescribed length. The front rows lie against
        // the forehead, body curls alternate their lateral winding.
        float3 bend=n;
        if(r.part<2)bend=unitH(n+cross(n,along)*r.turn,n);
        float angle=abs(r.turn);
        float s0,c0,s1,c1;
        sincos(angle*.5,s0,c0);
        sincos(angle*(.5-t),s1,c1);
        tangent=along*c1+bend*s1;
        p=origin+(angle>0?(along*(s0-s1)+bend*(c1-c0))*(extent/angle):along*t*extent);
    }
    uint id=countsH.w+instance;
    float diameter=control.w*sqrt(saturate(1-t*t));
    return ribbonH(v,eye,p,tangent,diameter,id,fibreColour(id,r.dye));
}
// Symmetric integration of the binary rank over a band from the side
// to the diagonal of a square pixel. Its mean over all ranks is coverage.
// Never use the pixel, eye or frame number to select a different hair.
float filteredRank(float coverage,float rank){
    float w=saturate(coverage);
    float band=min((sqrt(2.)-1)*w,1-w);
    if(band<=0)return w;
    return saturate(.5+(w-rank)/(2*band));
}
float4 ScalpPS(RasterH f):SV_Target0{
    // Box-filter the one-pixel-or-wider strip across its projected normal.
    // Only positive coverage can modify the existing scene and its depth.
    float footprint=saturate(f.edge.y-abs(f.edge.x));
    float alpha=filteredRank(f.color.a*footprint,f.rank);
    if(alpha<=0)discard;
    return float4(f.color.rgb,alpha);
}
float4 ScalpMsaaPS(RasterH f,uint raster:SV_Coverage,out uint mask:SV_Coverage):SV_Target0{
    // OASIS supports 1x and 4x. Intersect the rotated per-strand mask with
    // the triangle samples. Accepted samples retain actual reverse-Z depth.
    float alpha=filteredRank(f.color.a,f.rank);
    uint samples=uint(round(4*alpha));
    uint bits=(1u<<samples)-1u;
    mask=raster&((bits<<f.rotation)|(bits>>(4-f.rotation)));
    return float4(f.color.rgb,1);
}
float4 HairPS(RasterH f):SV_Target0{
    // A covered sample owns its real depth. Uncovered samples leave BOTH
    // color and depth intact, including sky pixels and transparent glazing.
    clip(f.color.a-f.rank);
    return float4(f.color.rgb,1);
}

// Pins use the final skin buffer so their pose is shared by both eyes.
struct RasterClip {float4 pos:SV_Position;float3 rgb:COLOR0;};
RasterClip ClipVS(uint i:SV_VertexID,uint eye:SV_ViewID){
    ClipVertex v=clipMesh[i];
    HeadFrame h=scalpFrame(positionH.xyz+finalSkin[firstH.x+landmarksH.x].p,
                          positionH.xyz+finalSkin[firstH.x+landmarksH.y].p,
                          finalSkin[firstH.x+landmarksH.w].p-finalSkin[firstH.x+landmarksH.z].p);
    float3 p=onHead(h,v.p.xyz);
    float3 n=v.n.x*h.X+v.n.y*h.Y+v.n.z*h.Z;
    float3 lamp=normalize(float3(-1.35,2.99,3.18)-p);
    float3 halfWay=normalize(lamp+normalize(eyeH[eye].xyz-p));
    // The elastic uses the dark enamel dye with the matte fibre finish.
    float3 color=v.p.w==1?float3(218,163,89):float3(38,26,33);
    float rough=v.p.w==2?.71:.34;
    RasterClip o;o.pos=mul(float4(p,1),vpH[eye]);
    o.rgb=pow(color/255.,2.2)*(1+saturate(dot(n,lamp)))+pow(saturate(dot(n,halfWay)),2/(rough*rough)-2);
    return o;
}
float4 ClipPS(RasterClip f):SV_Target0{return float4(f.rgb,1);}
