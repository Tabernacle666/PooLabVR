// All positions are in metres, time in seconds. Triangles use per-vertex
// histories (including rotation and strain), never centroid velocities.
struct RootH { uint3 v; uint guide; float u,w,diameter,drop; };
struct SkinH {float3 p,n;float2 uv,uv1;};
struct TriH {float4 a,b,c,oldA,oldB,oldC;};
struct NodeH {float3 p;uint contact;float3 velocity;float load;};
struct BoxH {float4 lo,hi;};
struct Pattern {uint4 bind;float3 offset;float w;float3 initial;float radius;};
struct Row {uint4 ids;float4 u,v;};
struct Particle {float3 p;float w;float3 v;float radius;float3 old;uint supportFace;};
struct Patch {float mass,k,damping;uint part;float chest;};
StructuredBuffer<SkinH> rendered:register(t0);
StructuredBuffer<float3> handsH:register(t1);
StructuredBuffer<uint4> sourceH:register(t2);
StructuredBuffer<RootH> guidesH:register(t3);
StructuredBuffer<RootH> rootsH:register(t4);
StructuredBuffer<NodeH> stateH:register(t5);
StructuredBuffer<Pattern> pattern:register(t6);
StructuredBuffer<Row> rows:register(t7);
StructuredBuffer<uint> batches:register(t8);
StructuredBuffer<Patch> patches:register(t9);
StructuredBuffer<uint> adjacency:register(t10);
StructuredBuffer<uint4> population:register(t11);
struct ClothFace {uint3 ids;uint draw,rim;float plies;uint part,row;};
StructuredBuffer<ClothFace> clothFaces:register(t12);
RWStructuredBuffer<BoxH> boxH:register(u0);
RWStructuredBuffer<TriH> triH:register(u1);
RWStructuredBuffer<NodeH> storeH:register(u2);
RWStructuredBuffer<uint> eventsH:register(u3);
RWStructuredBuffer<SkinH> skinH:register(u4);
RWStructuredBuffer<Particle> cloth:register(u5);
RWStructuredBuffer<uint> reaction:register(u6);
RWStructuredBuffer<Particle> body:register(u7);
RWStructuredBuffer<uint> drawList:register(u9);
StructuredBuffer<uint> visible:register(t13);
// Reused in disjoint passes for a correction per face, then a prediction per guide node.
RWStructuredBuffer<float3> workH:register(u10);
cbuffer FrameH:register(b0){
    row_major float4x4 vpH[4],gloveH[2];
    float4 eyeH[4],positionH,extentH;
    uint4 firstH,configH,countsH,landmarksH;
    float4 physicsH,padBoundsH,groundH;
    uint4 fabricH; // render offset, particle count, first bottom node, reserved
    uint4 bases; // first compact vertex for each skin part, skin count
    uint4 clothTree; // leaf capacity, triangle count, reset cloth, body discontinuity
    float4 tensor; // C11,C12,C22,C33
    float4 bottomTensor;
    float4 control; // index triggers, views, elastic tape stiffness ratio
    float4 failure; // critical tensile work per area of each piece, J/m²
};
cbuffer Pass:register(b1){uint layerH,passH;}
#define HAIR_POINTS 38
float3 unitH(float3 v,float3 fallback){
    float d=dot(v,v);return d>0?v*rsqrt(d):fallback;
}
float3 rootH(RootH r){
    float3 a=skinH[r.v.x].p;
    return positionH.xyz+a+(skinH[r.v.y].p-a)*r.u+(skinH[r.v.z].p-a)*r.w;
}
float3 drawnRoot(RootH r){
    float3 a=rendered[r.v.x].p;
    return positionH.xyz+a+(rendered[r.v.y].p-a)*r.u+(rendered[r.v.z].p-a)*r.w;
}
float floorH(float3 x){
    if(all(abs(x.xz-padBoundsH.xy)<=padBoundsH.zw))return groundH.x;
    return all(abs(x.xz)<=groundH.zw)?groundH.y:-3.402823466e+38F;
}
float hCloth(){return extentH.z;}
uint skinIndex(uint i){uint part=patches[i].part;return firstH[part]+i-bases[part];}
float3 posed(uint i){return skinH[skinIndex(i)].p+positionH.xyz;}
// Layout: skin and textile impulses, position-only textile corrections,
// fibre contact degrees, and the persistent damage flags.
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
[numthreads(64,1,1)]
void PredictSkin(uint i:SV_DispatchThreadID){
    if(i<19)eventsH[i]=0;
    if(i<4)drawList[i]=i==0?HAIR_POINTS*2:0;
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
        b.w=rcp(m.mass+dt*(m.damping+dt*m.k));
        // The chest channel carries its share of gravity under physical
        // garments. Support comes back through the same triangle impulses.
        if(fabricH.y)b.v.y-=dt*physicsH.y*m.chest;
        b.v=(m.mass*b.v-dt*m.k*b.p)*b.w;
        b.p+=dt*b.v;
    }else b.w=0;
    body[i]=b;
}
[numthreads(64,1,1)]
void Dress(uint i:SV_DispatchThreadID){
    if(i>=fabricH.y)return;
    clearForce(bases.w+i);
    clearForce(repairSlot(i));
    reaction[degreeIndex(i)]=0;
    Particle p=(Particle)0;
    if(clothTree.z){
        for(uint f=i;f<clothTree.y;f+=fabricH.y)reaction[damageIndex(f)]=0;
        Pattern cut=pattern[i];
        uint3 v=cut.bind.xyz+bases[cut.bind.w];
        float3 a=posed(v.x),b=posed(v.y),c=posed(v.z);
        float3 axis=unitH(b-a,float3(1,0,0));
        float3 n=unitH(cross(axis,c-a),float3(0,0,1));
        p.p=a+axis*cut.offset.x+cross(n,axis)*cut.offset.y+n*cut.offset.z;
        p.w=cut.w;p.radius=cut.radius;
    }else p=cloth[i];
    p.old=p.p;
    cloth[i]=p;
}
float3 atH(uint index,uint part){
    if(part<3){uint i=index+bases[part];return posed(i)+body[i].p;}
    if(part==5)return cloth[index].p;
    return mul(float4(handsH[index],1),gloveH[part-3]).xyz;
}
float3 priorH(uint i,uint part,float3 now,float3 last){
    if(part<3)return body[i+bases[part]].old;
    if(part==5)return cloth[i].old;
    return (configH.y&(1u<<part))&& !clothTree.w?last:now;
}
[numthreads(64,1,1)]
void HairFaces(uint k:SV_DispatchThreadID){
    bool textile=passH!=0;
    uint size=textile?clothTree.x:countsH.x;
    if(k>=size)return;
    BoxH b;b.lo=3.402823466e+38F;b.hi=-b.lo;
    if(k<(textile?clothTree.y:countsH.y)){
        uint4 src;
        if(textile){
            ClothFace face=clothFaces[k];
            src=uint4(face.ids,5);
            if(failure[face.part]>0&&!clothTree.z&&!broken(face.draw)){
                // Material axes of the rest pattern. Evaluate only after
                // the last contact step, never on the donning envelope.
                Row row=rows[face.row];
                float3 a=cloth[src.x].p,ab=cloth[src.y].p-a,ac=cloth[src.z].p-a;
                float3 u=ab*row.u.y+ac*row.u.z,v=ab*row.v.y+ac*row.v.z;
                float2 strain=max(0,float2(length(u),length(v))-1);
                float4 C=face.part?bottomTensor:tensor;
                float work=.5*face.plies*dot(strain,C.xz*strain+
                                             C.y*strain.yx);
                if(row.u.w>0&&work>=failure[face.part])reaction[damageIndex(face.draw)]=1;
            }
            if(broken(face.draw)){
                boxH[2*countsH.x+size+k]=b;
                return;
            }
        }else src=sourceH[k];
        uint s=src.w,index=k+(textile?countsH.y:0);
        if((firstH.w&(1u<<s))!=0){
            TriH t=(TriH)0,old=(TriH)0;
            if(s>=3&&s<5&&(configH.y&(1u<<s))&&!clothTree.w)old=triH[index];
            t.a=float4(atH(src.x,s),s);t.b=float4(atH(src.y,s),0);t.c=float4(atH(src.z,s),0);
            t.oldA.xyz=priorH(src.x,s,t.a.xyz,old.a.xyz);
            t.oldB.xyz=priorH(src.y,s,t.b.xyz,old.b.xyz);
            t.oldC.xyz=priorH(src.z,s,t.c.xyz,old.c.xyz);
            float pad=0;
            if(textile)pad=max(cloth[src.x].radius,max(cloth[src.y].radius,cloth[src.z].radius));
            t.b.w=pad;
            triH[index]=t;
            b.lo.xyz=min(min(t.a.xyz,min(t.b.xyz,t.c.xyz)),min(t.oldA.xyz,min(t.oldB.xyz,t.oldC.xyz)))-pad;
            b.hi.xyz=max(max(t.a.xyz,max(t.b.xyz,t.c.xyz)),max(t.oldA.xyz,max(t.oldB.xyz,t.oldC.xyz)))+pad;
        }
    }
    boxH[(textile?2*countsH.x:0)+size+k]=b;
}
// Each lane first joins its two children. Successive even lanes reduce
// contiguous sibling pairs locally, leaving one subtree per workgroup.
groupshared BoxH childrenH[64];
[numthreads(64,1,1)]
void HairParents(uint i:SV_DispatchThreadID,uint lane:SV_GroupIndex){
    uint k=i+layerH,base=passH?2*countsH.x:0;
    BoxH a=(BoxH)0;
    if(i<layerH){
        a=boxH[base+k*2];
        BoxH b=boxH[base+k*2+1];
        a.lo=min(a.lo,b.lo);a.hi=max(a.hi,b.hi);
        boxH[base+k]=a;
        childrenH[lane]=a;
    }
    for(uint stride=1;stride<min(layerH,64u);stride*=2){
        GroupMemoryBarrierWithGroupSync();
        if(i<layerH&&(lane&(2*stride-1))==0){
            BoxH other=childrenH[lane+stride];
            a.lo=min(a.lo,other.lo);a.hi=max(a.hi,other.hi);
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
    uint part;
};
struct Contacts {Hit skin,glove,fabric;uint skinFace;};
float3 barycentric(float3 q,float3 a,float3 b,float3 c,float3 crossN){
    float3 d=crossN/dot(crossN,crossN);
    float u=dot(cross(q-a,c-a),d),v=dot(cross(b-a,q-a),d);
    return float3(1-u-v,u,v);
}
float3 edgeBary(float3 p,float3 a,float3 b,float3 ba,float3 bb){
    float3 edge=b-a;
    return lerp(ba,bb,saturate(dot(p-a,edge)/dot(edge,edge)));
}
void candidate(inout Hit hit,TriH t,uint4 src,float3 prev,float3 from,float3 x,
               float radius,float2 time,uint self){
    uint part=src.w;
    bool pair=part==5&&self!=~0u;
    if(pair){
        if(any(src.xyz==self))return;
        // Exclude the one-ring: a folded binding must not repel its own seam.
        [loop]for(uint j=adjacency[self];j<adjacency[self+1];j+=3)
            if(any(src.xyz==adjacency[j])||any(src.xyz==adjacency[j+1]))return;
    }
    float3 a=lerp(t.oldA.xyz,t.a.xyz,time.y),b=lerp(t.oldB.xyz,t.b.xyz,time.y),c=lerp(t.oldC.xyz,t.c.xyz,time.y);
    float3 u=lerp(t.oldA.xyz,t.a.xyz,time.x),v=lerp(t.oldB.xyz,t.b.xyz,time.x),w=lerp(t.oldC.xyz,t.c.xyz,time.x);
    float3 N=cross(b-a,c-a),M=cross(v-u,w-u);
    if(!any(N)||!any(M))return;
    float3 n=normalize(N);
    float old=dot(prev-u,normalize(M));
    // Local triangles can rotate through one another between samples. For
    // self-contact choose the closest side now, never an infinite old plane.
    if(pair)old=dot(x-a,n);
    if(part>=3&&old<0){old=-old;n=-n;}
    float gap=radius+t.b.w;
    float dist=dot(x-a,n),depth=gap-dist;
    // Include near, still separated skin planes for the later tension
    // solve and for fibres whose roots are offset from the guide.
    float margin=part<3?max(0.,-hit.depth):0;
    if(depth<=-margin)return;
    // Closest surface point, or a crossing of a moving face during the step.
    float3 bc=barycentric(x,a,b,c,N);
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
    if(old<0&&dist< -gap&&dot(from-a,n)<0&&dist< -gap-margin)return;
    if(hit.depth>=depth)return;
    hit.n=n;hit.depth=depth;hit.bary=bc;hit.part=part;
    hit.move=(a-u)*bc.x+(b-v)*bc.y+(c-w)*bc.z;
    hit.w=0;
    if(part<3||part==5){
        hit.ids=src.xyz+bases[part==5?3:part];
        float3 inv;
        if(part==5)inv=float3(cloth[src.x].w,cloth[src.y].w,cloth[src.z].w);
        else inv=float3(body[hit.ids.x].w,body[hit.ids.y].w,body[hit.ids.z].w);
        hit.w=dot(bc*bc,inv);
    }
}
// One simultaneous support per surface family, plus the analytic ground.
void queryH(inout Contacts hits,bool textile,float3 prev,float3 from,float3 x,float r,float2 time,uint self,float brush){
    uint size=textile?clothTree.x:countsH.x,base=textile?2*countsH.x:0;
    if(!size)return;
    float reach=textile?r:r+max(brush,max(0.,-hits.skin.depth));
    float3 lo=min(prev,min(from,x))-reach,hi=max(prev,max(from,x))+reach;
    uint k=1;
    [loop]while(k){
        BoxH box=boxH[base+k];
        if(any(hi<box.lo.xyz)||any(lo>box.hi.xyz)){k=nextH(k);continue;}
        if(k<size){k*=2;continue;}
        uint idx=k-size;k=nextH(k);
        if(textile){
            candidate(hits.fabric,triH[countsH.y+idx],uint4(clothFaces[idx].ids,5),prev,from,x,r,time,self);
        }else{
            uint4 src=sourceH[idx];
            if(src.w<3){
                float oldDepth=hits.skin.depth;
                candidate(hits.skin,triH[idx],src,prev,from,x,r,time,self);
                if(hits.skin.depth>oldDepth)hits.skinFace=idx+1;
            }else candidate(hits.glove,triH[idx],src,prev,from,x,r+brush,time,self);
        }
    }
}
// The particle at a textile vertex is shared by every contacting fibre.
// Split its mass for parallel Jacobi contact solves. The final gather uses
// the unsplit mass and the sum of the equal-and-opposite impulses.
RWStructuredBuffer<Hit> guideHit:register(u8);
float3 predictGuide(NodeH old,float diameter,float rho,float dt){
    float3 air=(configH.w&1)!=0?float3(0,0,positionH.w):0;
    float3 rel=old.velocity-float3(0,physicsH.y*dt,0)-air;
    float drag=2*1.225/(3.14159265*rho*diameter);
    return old.p+(air+rel/(1+dt*drag*length(rel)))*dt;
}
// Neighbourhood fixed once on the scalp, contact tested on the moving
// sections. Pair impulses oppose tangential slip only while touching.
// Use the same Coulomb proxy as for the fibre with the surface.
float3 fibreSlip(uint i,RootH r,NodeH s,uint level){
    uint g=i/HAIR_POINTS,row=i%HAIR_POINTS,base=countsH.z+countsH.w;
    uint2 fan=population[base+g].xy;
    float mass=population[g][level]*r.drop*r.diameter*r.diameter;
    float3 dv=0;
    [loop]for(uint j=0;j<fan.y;j++){
        uint other=population[fan.x+j].x;
        RootH b=guidesH[other];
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
    if(i>=countsH.z*HAIR_POINTS||i%HAIR_POINTS==0)return;
    uint guide=i/HAIR_POINTS;
    RootH r=guidesH[guide];
    float rho=physicsH.z*((configH.w&2)?1.30:1);
    NodeH old=storeH[i];
    // A discontinuous pose sample transports the groom by its follicle
    // displacement without turning that displacement into velocity.
    float3 carry=clothTree.w?rootH(r)-storeH[guide*HAIR_POINTS].p:0;
    old.p+=carry;
    uint level=firstbithigh(configH.z)-29;
    if(population[guide][level])old.velocity+=fibreSlip(i,r,old,level);
    float3 x=predictGuide(old,r.diameter,rho,extentH.z);
    workH[i]=x;
    float3 from=i%HAIR_POINTS==1?rootH(r):predictGuide(storeH[i-1],r.diameter,rho,extentH.z)+carry;
    Contacts hits=(Contacts)0;
    if(!population[guide][firstbithigh(configH.z)-29])return;
    // The post-solve skin projection handles follower clearance. Sweeping
    // the guide radius here keeps large bundles out of the narrow phase.
    float brush=(firstH.w&24)?asfloat(r.guide):0;
    queryH(hits,false,old.p,from,x,r.diameter*.5,float2(0,1),~0u,brush);
    guideHit[i]=hits.skin;
    if(firstH.w&24)guideHit[i+countsH.z*HAIR_POINTS]=hits.glove;
    if(!fabricH.y)return;
    if(!clothTree.z)queryH(hits,true,old.p,from,x,r.diameter*.5,float2(0,1),~0u,0);
    Hit hit=hits.fabric;
    if(hit.depth>0){
        [unroll]for(uint j=0;j<3;j++)InterlockedAdd(reaction[degreeIndex(hit.ids[j]-bases.w)],1);
    }
    guideHit[i+2*countsH.z*HAIR_POINTS]=hit;
}
struct Lambda {float normal;float3 tangent;bool sliding;};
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
    float3 freeSlip=slip-inv*L.tangent;
    // Published proxies from Hair02, dry cotton/skin and directional fibre/film.
    float mu=any(axis)?(dot(freeSlip,axis)>0?.14:.23):.91;
    float3 tangent=-freeSlip/denom;
    float limit=mu*pressure;
    L.sliding=dot(tangent,tangent)>limit*limit;
    if(L.sliding)tangent*=limit/length(tangent);
    p+=inv*((pressure-L.normal)*n+tangent-L.tangent);
    L.normal=pressure;L.tangent=tangent;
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
    InterlockedAdd(eventsH[eventId],1);
    InterlockedAdd(eventsH[L.sliding?3:2],1);
    if(hit.w>0){
        float3 impulse=-(hit.n*L.normal+L.tangent)/h;
        [unroll]for(uint j=0;j<3;j++)addForce(hit.ids[j],impulse*hit.bary[j]);
    }
}
Hit floorHit(float3 x,float radius){
    Hit hit=(Hit)0;
    hit.n=float3(0,1,0);hit.depth=max(0.,floorH(x)+radius-x.y);
    return hit;
}
#include "garment.hlsli"
// Normal packing uses 30 bits. Only actual skin planes support a chord.
static const uint skinPlaneBit=1u<<30;
uint packH(float3 v){
    uint3 bits=uint3(round(saturate(v*.5+.5)*1023));
    return bits.x|(bits.y<<10)|(bits.z<<20);
}
float3 unpackH(uint packed){
    return (float3(uint3(packed,packed>>10,packed>>20)&1023)/1023)*2-1;
}
groupshared float3 positionsH[HAIR_POINTS];
groupshared float4 brushH[HAIR_POINTS];
groupshared float3 combH;
groupshared float4 equations[2][HAIR_POINTS];
groupshared float3 direction[HAIR_POINTS];
groupshared float deltaLength[HAIR_POINTS];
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
    float3 x,prev,carry=0;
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
        if(clothTree.w)carry=root-storeH[index-j].p;
        prev+=carry;
        x=j&&dt>0?workH[index]:prev;
    }
    // Only the follicle is kinematic. Use the predicted world-space motion
    // of each other point, including during fast rotations of the head.
    positionsH[j]=j==0?root:x;
    lengthsH[j]=0;bendsH[j]=0;
    GroupMemoryBarrierWithGroupSync();
    uint strands=population[group.x][firstbithigh(configH.z)-29];
    float inv=4/(3.14159265*diameter*diameter*ds*rho*max(1u,strands));
    Contacts hits=(Contacts)0;
    float3 axis=0;
    if(j>0){
        axis=x-positionsH[j-1];
        if(strands&&!configH.x&&dt>0){
            hits.skin=guideHit[index];
            if(firstH.w&24)hits.glove=guideHit[index+countsH.z*HAIR_POINTS];
            if(fabricH.y){
                hits.fabric=guideHit[index+2*countsH.z*HAIR_POINTS];
                if(hits.fabric.depth>0){
                    hits.fabric.w=0;
                    [unroll]for(uint k=0;k<3;k++){
                        uint v=hits.fabric.ids[k]-bases.w;
                        float weight=hits.fabric.bary[k];
                        hits.fabric.w+=weight*weight*cloth[v].w*reaction[degreeIndex(v)];
                    }
                }
            }
        }
    }
    // The root is kinematic. Its otherwise unused velocity stores the
    // brushed exit tangent in the animated follicle's material frame.
    float3 U=unitH(b-a,float3(1,0,0)),V=cross(normal,U);
    brushH[j]=0;
    if(hits.glove.depth>0){
        float pressure=control[hits.glove.part-3];
        brushH[j]=float4(hits.glove.move*pressure,pressure);
    }
    GroupMemoryBarrierWithGroupSync();
    if(!j){
        float3 local=0;
        if(!configH.x)local=storeH[index].velocity;
        combH=local.x*U+local.y*V+local.z*normal;
        if(firstH.w&24){
            float4 stroke=0;
            uint touches=0;
            [loop]for(uint h=1;h<HAIR_POINTS;h++){
                stroke+=brushH[h];
                touches+=uint(brushH[h].w>0);
            }
            if(stroke.w>0){
                float3 headStep=configH.x?0:root-storeH[index].p;
                float3 motion=(stroke.xyz-stroke.w*headStep)/touches;
                motion-=normal*dot(motion,normal);
                if(any(motion)){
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
                }
            }
        }
    }
    Lambda skin=(Lambda)0,glove=(Lambda)0,fabric=(Lambda)0,ground=(Lambda)0;
    GroupMemoryBarrierWithGroupSync();
    if(dt>0&&configH.x==0){
        // N independent strands carry N times mass, EA and EI. Their ratio
        // cancels here, while actual represented mass enters every contact.
        float stretch=rho*ds*ds/(E*dt*dt);
        float bend=16*stretch*ds*ds/(diameter*diameter);
        [loop]for(uint sweep=0;sweep<(HAIR_POINTS+1)/2;sweep++){
            // Clamped-end bending from the same EI as the free segments.
            // Colour zero never writes point one, so this needs no extra barrier.
            if(j==1&&any(combH)){
                float3 dl=(root+ds*combH-positionsH[1]-bend*bendsH[0])/(1+bend);
                bendsH[0]+=dl;
                positionsH[1]+=dl;
            }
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
            // Tridiagonal XPBD length block via parallel cyclic reduction.
            // A tension correction travels the entire strand WITHIN a sweep.
            float3 edge=positionsH[j]-positionsH[j?j-1:0];
            direction[j]=unitH(edge,normal);
            GroupMemoryBarrierWithGroupSync();
            if(j){
                float lower=j>1?-dot(direction[j],direction[j-1]):0;
                float upper=j+1<HAIR_POINTS?-dot(direction[j],direction[min(j+1,HAIR_POINTS-1)]):0;
                equations[0][j]=float4(lower,(j==1?1:2)+stretch,upper,ds-length(edge)-stretch*lengthsH[j]);
                if(!sweep){
                    uint error=WaveActiveMax(asuint(abs(length(edge)-ds)));
                    if(WaveIsFirstLane())InterlockedMax(eventsH[5],error);
                }
            }
            GroupMemoryBarrierWithGroupSync();
            uint read=0;
            [unroll]for(uint stride=1;stride<HAIR_POINTS;stride*=2){
                if(j){
                    float4 eq=equations[read][j],next=float4(0,eq.y,0,eq.w);
                    if(j>stride){
                        float4 left=equations[read][j-stride];
                        next.xyw-=left.xzw*(eq.x/left.y);
                    }
                    if(j+stride<HAIR_POINTS){
                        float4 right=equations[read][j+stride];
                        next.yzw-=right.xzw*(eq.z/right.y);
                    }
                    equations[1-read][j]=next;
                }
                read=1-read;
                GroupMemoryBarrierWithGroupSync();
            }
            if(j){
                float4 eq=equations[read][j];
                deltaLength[j]=eq.w/eq.y;
                lengthsH[j]+=deltaLength[j];
            }
            GroupMemoryBarrierWithGroupSync();
            if(j){
                float3 p=positionsH[j]+direction[j]*deltaLength[j];
                if(j+1<HAIR_POINTS)p-=direction[j+1]*deltaLength[j+1];
                support(p,prev,x,axis,inv,hits.skin,skin);
                support(p,prev,x,axis,inv,hits.glove,glove);
                support(p,prev,x,axis,inv,hits.fabric,fabric);
                float3 reference=float3(p.x,floorH(p),p.z);
                Hit slab=(Hit)0;slab.n=float3(0,1,0);slab.depth=diameter*.5;
                support(p,prev,reference,axis,inv,slab,ground);
                positionsH[j]=p;
            }
            GroupMemoryBarrierWithGroupSync();
        }
    }
    NodeH next=(NodeH)0;
    next.p=positionsH[j];
    if(dt==0&&!configH.x){
        next=storeH[index];
        next.p+=carry;
    }
    if(j&&dt>0&&!configH.x){
        float3 travel=next.p-prev;
        inelastic(travel,hits.skin,inv,skin);inelastic(travel,hits.glove,inv,glove);
        inelastic(travel,hits.fabric,inv,fabric);
        inelastic(travel,floorHit(next.p,diameter*.5),inv,ground);
        transmit(hits.skin,skin,dt,0);transmit(hits.glove,glove,dt,1);
        transmit(hits.fabric,fabric,dt,8);transmit(floorHit(next.p,diameter*.5),ground,dt,4);
        // Keep the remaining normal clearance, including a frictionless
        // positional repair. An inelastic impulse can already be zero here.
        if(any(hits.skin.n)){
            next.contact=packH(hits.skin.n)|skinPlaneBit;
            next.load=max(0.,dot(next.p-x,hits.skin.n)-hits.skin.depth);
        }else if(glove.normal+fabric.normal+ground.normal>0)
            next.contact=packH(unitH(glove.normal*hits.glove.n+
                fabric.normal*hits.fabric.n+float3(0,ground.normal,0),float3(0,1,0)));
        next.velocity=travel/dt;
        uint error=WaveActiveMax(asuint(abs(length(next.p-positionsH[j-1])-ds)));
        if(WaveIsFirstLane())InterlockedMax(eventsH[6],error);
        if(j==HAIR_POINTS-1)InterlockedMax(eventsH[7],asuint(length(next.p-prev)));
    }
    if(!j){
        next.velocity=float3(dot(combH,U),dot(combH,V),dot(combH,normal));
        next.contact=packH(normal)|skinPlaneBit;
    }
    storeH[index]=next;
    if(j){
        // The pre-solve contact has been consumed. Freeze both endpoints
        // for the parallel post-solve projection.
        guideHit[index].move=prev;
        guideHit[index].bary=positionsH[j-1];
    }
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
// A point between skin and cloth can be clear of both surfaces even
// though the strand crossed a panel. Retain the exterior side at the
// moment of dressing and check both the temporal and spatial segment.
// Only a finite triangle can block passage. Free edges stay open.
void outerFabric(inout NodeH s,float3 prev,float3 from,float radius,float reach,float ds){
    if(!clothTree.x)return;
    bool dressing=clothTree.z||configH.x;
    float3 p=s.p;
    float extent=dressing?max(ds,reach):reach;
    float3 lo=min(p,min(from,prev))-extent,hi=max(p,max(from,prev))+extent;
    uint k=1;
    float best=3.402823466e+38F;
    float3 normal=0,move=0;
    float clearance=0;
    [loop]while(k){
        BoxH box=boxH[2*countsH.x+k];
        if(any(hi<box.lo.xyz)||any(lo>box.hi.xyz)){k=nextH(k);continue;}
        if(k<clothTree.x){k*=2;continue;}
        uint j=k-clothTree.x;k=nextH(k);
        TriH t=triH[countsH.y+j];
        float3 a=t.a.xyz,b=t.b.xyz,c=t.c.xyz;
        float3 N=cross(b-a,c-a);
        if(!any(N))continue;
        float3 n=normalize(N);
        float gap=t.b.w+radius;
        float d=dot(p-a,n);
        if(d>t.b.w+reach||abs(d)>=best)continue;
        float3 bc=barycentric(p,a,b,c,N);
        float3 u=t.oldA.xyz,v=t.oldB.xyz,w=t.oldC.xyz;
        float3 oldN=cross(v-u,w-u);
        float prior=dot(prev-u,unitH(oldN,n));
        float side=dot(from-a,n);
        if(d<0&&!dressing&&prior<0&&side<0)continue;
        if(any(bc<0)){
            // The endpoint may itself have passed the edge after a
            // crossing. Interpolate barycentrics on the moving triangle.
            bool crossed=false;
            if(d<=0&&side>0){
                bc=barycentric(lerp(from,p,side/(side-d)),a,b,c,N);
                crossed=all(bc>=0);
            }
            if(!crossed&&d<=0&&prior>0&&any(oldN)){
                bc=lerp(barycentric(prev,u,v,w,oldN),barycentric(p,a,b,c,N),prior/(prior-d));
                crossed=all(bc>=0);
            }
            if(!crossed)continue;
        }
        best=abs(d);normal=n;clearance=d-gap;
        move=(a-u)*bc.x+(b-v)*bc.y+(c-w)*bc.z;
    }
    if(!any(normal))return;
    if(clearance<0){
        s.p-=clearance*normal;
        if(extentH.z>0&&!dressing)
            s.velocity-=min(0.,dot(s.velocity-move/extentH.z,normal))*normal;
    }
    if(!s.contact||clearance<=s.load){
        s.contact=packH(normal);
        s.load=max(0.,clearance);
    }
}
// After longitudinal and bending corrections the guide can lie behind
// another triangle. Recompute the finite surface and follower clearance
// here. This is a position repair, never a second contact impulse.
[numthreads(64,1,1)]
void HairProject(uint i:SV_DispatchThreadID){
    if(i>=countsH.z*HAIR_POINTS||i%HAIR_POINTS==0)return;
    RootH r=guidesH[i/HAIR_POINTS];
    NodeH s=storeH[i];
    float3 p=s.p;
    float radius=.5*r.diameter;
    float reach=asfloat(r.guide)+radius;
    // At reset there is no previous exterior sample. The follicle gives
    // an upper bound on distance to the skin. Otherwise use the swept
    // support and displacement since the last accepted position.
    float3 ref=configH.x?rootH(r):guideHit[i].move;
    float bound=max(reach,length(p-ref)+radius);
    float best=bound*bound;
    float3 closest=0,normal=0,move=0;
    // Near child first. One pending-sibling bit per depth replaces a stack.
    uint k=1,pending=0;
    [loop]while(k){
        if(boxDistance2(p,boxH[k])<=best){
            if(k<countsH.x){
                float left=boxDistance2(p,boxH[2*k]),right=boxDistance2(p,boxH[2*k+1]);
                if(max(left,right)<=best)pending|=1u<<firstbithigh(k);
                if(min(left,right)<=best){k=2*k+uint(right<left);continue;}
            }else if(sourceH[k-countsH.x].w<3){
                TriH t=triH[k-countsH.x];
                float3 a=t.a.xyz,b=t.b.xyz,c=t.c.xyz;
                float3 N=cross(b-a,c-a);
                if(any(N)){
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
                    s.velocity-=min(0.,dot(s.velocity-move/extentH.z,n))*n;
                if(inside)InterlockedAdd(eventsH[15],1);
            }
            s.contact=packH(n)|skinPlaneBit;s.load=max(0.,gap);
        }
    }
    outerFabric(s,guideHit[i].move,guideHit[i].bary,radius,reach,r.drop*physicsH.x/(HAIR_POINTS-1));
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
    float2 axes=extentH.xy*float2(length(dx),length(dy));
    // ||J(p+d)|| <= ||J(p)|| * w(p)/wMin before the final divide.
    return length(axes)*(halfDiameter/wMin)*(clipPos.w/wMin);
}
// Points outside a convex surface can still form a chord through it.
// Use the two already computed supporting planes. The combination
// b*n0 + a*n1 is orthogonal to the edge, so its signed clearance is
// constant along the segment. Nonnegative clearance puts every point
// outside at least one of the two planes, including between nodes.
groupshared float4 skinPlaneH[HAIR_POINTS];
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
groupshared uint radiusBits,coverageBits;
[numthreads(64,1,1)]
void HairCull(uint guide:SV_GroupID,uint lane:SV_GroupIndex){
    uint4 range=population[guide];
    uint count=range[firstbithigh(configH.z)-29];
    // Reuse the existing guide-wide synchronization before visibility.
    // Write the corrected centreline to persistent state, with no extra
    // collision traversal, vertex subdivision or repair velocity.
    uint index=guide*HAIR_POINTS+lane;
    NodeH node=(NodeH)0;
    if(lane<HAIR_POINTS){
        node=storeH[index];
        positionsH[lane]=node.p;
        float3 n=(node.contact&skinPlaneBit)?normalize(unpackH(node.contact)):0;
        skinPlaneH[lane]=float4(n,node.load);
    }
    if(!lane){radiusBits=0;coverageBits=0;}
    GroupMemoryBarrierWithGroupSync();
    float3 origin=positionsH[0];
    for(uint k=lane;k<count;k+=64)
        InterlockedMax(radiusBits,asuint(length(rootH(rootsH[population[countsH.z+range.w+k].x])-origin)));
    GroupMemoryBarrierWithGroupSync();
    if(lane<HAIR_POINTS){
        float3 p=node.p;
        if(lane&&(extentH.z>0||configH.x)){
            float3 dp=0;
            if(lane+1<HAIR_POINTS)dp=supportEdge(lane+1,dp);
            dp=supportEdge(lane,dp);
            p+=dp;
            storeH[index].p=p;
        }
        float width=0;
        for(uint eye=0;eye<uint(control.z);eye++)
            width=max(width,boundH(p,asfloat(radiusBits),guidesH[guide].diameter*.5,eye));
        InterlockedMax(coverageBits,asuint(width));
    }
    GroupMemoryBarrierWithGroupSync();
    for(uint j=lane;j<count;j+=64){
        uint id=population[countsH.z+range.w+j].x;
        // A triangle interpolates three endpoint widths. If none reaches
        // this rank in any view the pixel shader would discard every sample.
        bool keep=rankH(id)<=asfloat(coverageBits);
        uint survivors=WaveActiveCountBits(keep),base=0;
        if(WaveIsFirstLane()&&survivors){
            InterlockedAdd(drawList[1],survivors,base);
            InterlockedMax(eventsH[14],base+survivors);
        }
        uint dst=WaveReadLaneFirst(base)+WavePrefixCountBits(keep);
        if(keep)drawList[4+dst]=id;
    }
}
struct RasterH {float4 pos:SV_Position;float4 color:COLOR0;nointerpolation float rank:TEXCOORD0;};
RasterH HairVS(uint v:SV_VertexID,uint instance:SV_InstanceID,uint eye:SV_ViewID){
    RasterH o=(RasterH)0;
    uint id=visible[4+instance];
    RootH r=rootsH[id];
    uint j=v/2,idx=(r.guide&0x1fffffff)*HAIR_POINTS+j;
    NodeH s=stateH[idx];
    float3 guideRoot=stateH[idx-j].p;
    float3 offset=drawnRoot(r)-guideRoot;
    if(j&&s.contact!=0){
        float3 n=normalize(unpackH(s.contact));
        offset-=min(dot(offset,n)+s.load,0)*n;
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
    o.rank=rankH(id);
    float3 palette[4]={float3(48,25,17),float3(55,32,22),float3(68,39,28),float3(83,46,29)};
    float3 tint=pow(palette[id%4]/255.,2.2);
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
