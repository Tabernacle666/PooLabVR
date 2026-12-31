// One frame prediction. A reverse membrane sweep uses the same XPBD
// multipliers and the contact response at the current trial position.
struct ClothSupport {
    Hit skin,glove;
    float3 predicted,lift,delta;
    uint active,node;
    ContactMemory memory;
    float skinForce; // last sticking normal force (N), predictor only
    float3 warm; // projection used only to condition the membrane predictor
    float3 origin; // physical position at contact detection
    float3 physical;
};
RWStructuredBuffer<ClothSupport> textileHit:register(u12);
void clearTextileMemory(uint i){textileHit[i]=(ClothSupport)0;}
// xyz stores XPBD membrane multipliers. The last word is exclusively
// either the open binding multiplier or the collective loop strain.
struct MembraneState {float4 lambda;float3 b,c;};
RWStructuredBuffer<MembraneState> tensionH:register(u13);
float3 trialPoint(uint i,float3 delta);
groupshared float4 P[32768/16];
// XPD4. Bits 0..1 are plies, the next two fields are extension in
// hundredths of a percent in pattern coordinates. Bit 31 tags sewn tape.
float maxAcross(uint tag){return 1+float((tag>>2)&0x3fffu)/10000.;}
float maxAlong(uint tag){return 1+float((tag>>16)&0x3fffu)/10000.;}
bool closedTape(uint tag){return (tag&0xc0000000u)==0xc0000000u;}
float tapeArea(Row r){return rcp(r.u.w*float(r.ids.w&3u));}
float tapeStiffness(uint tag){
    // The area in row.u.w includes the plies. A casing has just one tape.
    return (tag&0x80000000u)?control.w/float(tag&3u):0;
}
void membrane(Row row,float4 fabric,float limit,uint indices,bool balance){
    if(limit>0&&broken(uint(row.v.w)))return;
    uint3 id=row.ids.xyz;
    float3 w=float3(P[id.x].w,P[id.y].w,P[id.z].w);
    uint face=uint(row.v.w);
    MembraneState state=(MembraneState)0;
    if(balance)state=tensionH[face];
    float4 lambda=state.lambda;
    float3 x[3],start[3];
    [unroll]for(uint k=0;k<3;k++){
        float3 q=P[id[k]].xyz;
        if(balance)q=trialPoint(batches[indices+id[k]],q);
        x[k]=start[k]=q;
    }
    // Only open bindings have an independent local elastic. For a closed
    // tape this sweep solves the fabric casing and leaves its rubber to
    // the global gradient, so no triangle pulls twice on the same strain.
    if((row.ids.w&0xc0000000u)==0x80000000u){
        float3 u=(x[1]-x[0])*row.u.y+(x[2]-x[0])*row.u.z;
        float l=length(u);
        if(l>0&&(l>1||lambda.w<0)){
            float alphaTape=row.u.w/(extentH.z*extentH.z*tapeStiffness(row.ids.w));
            // Only the total multiplier is unilateral. Release tension
            // that the new support configuration no longer requires.
            float dl=min(-lambda.w,(1-l-alphaTape*lambda.w)/(dot(w,row.u.xyz*row.u.xyz)+alphaTape));
            lambda.w+=dl;
            [unroll]for(uint q=0;q<3;q++)x[q]+=w[q]*row.u[q]*dl*(u/l);
        }
    }
    float mix=fabric.y/fabric.x;
    float3 alpha=(row.u.w/(extentH.z*extentH.z))/float3(fabric.x,fabric.z-mix*fabric.y,fabric.w);
    // Solve the three scalar material modes sequentially. Re-linearize each
    // one, also for a mould with zero compliance. In particular a stretched
    // triangle must not reuse the shear Jacobian from before the length solve.
    [unroll]for(uint mode=0;mode<3;mode++){
        float3 a=x[0],b=x[1],c=x[2];
        float3 u=(b-a)*row.u.y+(c-a)*row.u.z,v=(b-a)*row.v.y+(c-a)*row.v.z;
        float lu=length(u),lv=length(v);
        if(lu==0||lv==0)break;
        float3 du=u/lu,dv=v/lv;
        float error=mode==0?lu-1+mix*(lv-1):mode==1?lv-1:dot(u,v);
        float3 g[3];
        float denom=alpha[mode];
        [unroll]for(uint k=0;k<3;k++){
            float3 U=du*row.u[k],V=dv*row.v[k];
            g[k]=mode==0?U+mix*V:mode==1?V:v*row.u[k]+u*row.v[k];
            denom+=w[k]*dot(g[k],g[k]);
        }
        if(denom>0){
            float dl=-(error+alpha[mode]*lambda[mode])/denom;
            lambda[mode]+=dl;
            [unroll]for(uint j=0;j<3;j++)x[j]+=w[j]*g[j]*dl;
        }
    }
    state.lambda=lambda;
    state.b+=(x[1]-start[1])/w.y;
    state.c+=(x[2]-start[2])/w.z;
    tensionH[face]=state;
    [unroll]for(uint j=0;j<3;j++){
        // Store just the elastic increment. Each neighbouring block sees
        // it through the contact law, never as another contact impulse.
        if(balance)P[id[j]].xyz+=x[j]-start[j];
        else P[id[j]].xyz=x[j];
    }
}
#ifdef OASIS_TEXTILE_PREDICT
#include "garment_curvature.hlsli"
#include "garment_fold.hlsli"
// An adhered point starts the membrane sweep in the frame of the actual
// support. Remove this predictor contribution before measuring the new
// pressure: adhesion has to pay for itself again at the end of the step.
void predictSupported(inout float3 q,Particle a,Anchor anchor,float normalForce){
    if(!anchor.face)return;
    Hit hit=(Hit)0;
    if(anchor.face==slabFace){
        if(floorH(q)!=floorH(a.p))return;
        hit=floorHit(q,a.radius);
    }else{
        uint leaf=anchor.face-1;
        uint part=sourceH[leaf].w;
        if(!(firstH.w&configH.y&(1u<<part)))return;
        TriH t=triH[leaf];
        float3 old=t.oldA.xyz+(t.oldB.xyz-t.oldA.xyz)*anchor.local.y+(t.oldC.xyz-t.oldA.xyz)*anchor.local.z;
        float3 target=triangleAt(t,anchor.local);
        float3 n=unitH(cross(t.b.xyz-t.a.xyz,t.c.xyz-t.a.xyz),0);
        if(!any(n))return;
        if(part>=3&&dot(a.p-old,cross(t.oldB.xyz-t.oldA.xyz,t.oldC.xyz-t.oldA.xyz))<0)n=-n;
        hit.n=n;hit.move=target-old;hit.depth=a.radius-dot(q-target,n);
        hit.part=part;hit.face=anchor.face;
    }
    if(hit.depth<0)return;
    recall(hit,anchor,a.p);
    // A stationary, stretched band can press on skin without approaching
    // it. Use the last load to estimate available tangential traction on
    // that same material point, even at zero normal speed. Never transfer
    // this force to the body or pull a separating point back to the skin.
    if(normalForce>0){
        Lambda guess=(Lambda)0;
        guess.normal=max(hit.depth/a.w,normalForce*extentH.z*extentH.z);
        frictionDisk(guess,tangentH(q-a.p-hit.move,hit.n)+hit.bias,0,a.w);
        q+=hit.depth*hit.n+a.w*guess.tangent;
        return;
    }
    if(hit.depth==0)return;
    Lambda L=(Lambda)0;
    float3 pred=q;
    support(q,a.p,pred,0,a.w,hit,L);
}
[numthreads(256,1,1)]
void Textile(uint group:SV_GroupID,uint j:SV_GroupIndex){
    uint header=6*(layerH+group);
    uint begin=batches[header],middle=batches[header+1],end=batches[header+2];
    uint indices=batches[header+3],n=batches[header+4],part=batches[header+5];
    float4 fabric=part?bottomTensor:tensor;
    float limit=failure[part];
    float h=extentH.z;
    for(uint i=j;i<n;i+=256){
        uint k=batches[indices+i];
        Particle a=cloth[k];
        // Gravity acts once, in the interior dispatch. The seam dispatch
        // resumes the same frame from the corrected velocity.
        float3 free=a.p+h*(a.v-float3(0,layerH?0:physicsH.y*h,0));
        float3 q=free;
        if(!layerH){
            if(!clothTree.z){
                ContactMemory memory=textileHit[k].memory;
                predictSupported(q,a,memory.skin,textileHit[k].skinForce);
                predictSupported(q,a,memory.hand,0);
                predictSupported(q,a,memory.slab,0);
            }
            textileHit[k].warm=q-free;
#ifdef LARA_TRACE
            ClothSample warm=stateY(q,(q-a.p)/h);
            warm.repair=q-free;
            saveY(warmStep,k,warm);
#endif
        }
        P[i]=float4(q,a.w);
    }
    GroupMemoryBarrierWithGroupSync();
    [loop]for(uint c=begin;c<middle;c++){
        for(uint r=batches[c]+j;r<batches[c+1];r+=256)membrane(rows[r],fabric,limit,indices,false);
        GroupMemoryBarrierWithGroupSync();
    }
    [loop]for(uint colour=middle;colour<end;colour++){
        for(uint t=batches[colour]+j;t<batches[colour+1];t+=256)fold(rows[t],limit);
        GroupMemoryBarrierWithGroupSync();
    }
    for(uint i=j;i<n;i+=256){
        uint k=batches[indices+i];
        cloth[k].v=(P[i].xyz-cloth[k].p)/h;
        // Unload the predictor once, including corners that cross a tile.
        workH[k]=P[i].xyz-textileHit[k].warm;
#ifdef LARA_TRACE
        // A seam touches only part of a layer. Seed its state from the
        // interior, then overwrite exactly the points owned by this seam.
        float3 unloaded=P[i].xyz-textileHit[k].warm;
        ClothSample trial=stateY(unloaded,(unloaded-cloth[k].p)/h);
        trial.repair=-textileHit[k].warm;
        if(!layerH)saveY(tilesStep,k,trial);
        saveY(seamsStep,k,trial);
#endif
    }
}
#endif // OASIS_TEXTILE_PREDICT
bool detached(uint i){
    if(failure[uint(i>=fabricH.z)]<=0)return false;
    [loop]for(uint k=adjacency[i];k<adjacency[i+1];k+=3)
        if(!broken(adjacency[k+2]))return false;
    return true;
}
// This view of the scratch buffer is used only before the hair passes.
// The columns are cloth vertices. Each owner shares its list of skin leaves
// with the faces starting at that vertex. A full list never discards a hit.
RWStructuredBuffer<uint> patchH:register(u11);
static const uint patchHeader=7; // count followed by lower and upper XYZ
void clothContacts(uint i,Particle a,float3 x,inout Contacts hits){
    uint n=fabricH.y;
    uint start=adjacency[n+1+i],end=adjacency[n+2+i];
    bool share=start<end&&fabricH.w>patchHeader;
    // Retain near planes out to one material thickness in this same
    // traversal. A negative depth applies no pressure until the gap closes.
    hits.skin.depth=hits.glove.depth=-a.radius;
    float3 supported=x+textileHit[i].warm;
    float3 lo=min(a.p,min(x,supported))-2*a.radius,hi=max(a.p,max(x,supported))+2*a.radius;
    float3 patchLo=x,patchHi=x;
    float pad=a.radius;
    if(share){
        [loop]for(uint j=start;j<end;j++){
            uint other=adjacency[j];
            float3 q=workH[other];
            patchLo=min(patchLo,q);
            patchHi=max(patchHi,q);
            pad=max(pad,pattern[other].radius);
        }
        // Cover one full fabric thickness around the predicted panel.
        // The exact face test still uses the original half-thickness.
        patchLo-=2*pad;
        patchHi+=2*pad;
    }
    uint count=0,k=1;
    [loop]while(k){
        BoxH box=boxH[k];
        bool pointHit=all(lo<=box.hi.xyz)&&all(hi>=box.lo.xyz);
        bool panelHit=share&&all(patchLo<=box.hi.xyz)&&all(patchHi>=box.lo.xyz);
        if(!pointHit&&!panelHit){k=nextH(k);continue;}
        if(k<countsH.x){k*=2;continue;}
        uint idx=k-countsH.x;k=nextH(k);
        uint4 src=sourceH[idx];
        if(panelHit&&src.w<3){
            if(patchHeader+count<fabricH.w)patchH[(patchHeader+count)*n+i]=idx;
            count++;
        }
        if(pointHit){
            float2 time=clothTree.z?float2(1,1):float2(0,1);
            if(src.w<3)candidate(hits.skin,triH[idx],src,a.p,a.p,x,a.radius,time,i,idx);
            else candidate(hits.glove,triH[idx],src,a.p,a.p,x,a.radius,time,i,idx);
        }
    }
    if(share){
        patchH[i]=count;
        [unroll]for(uint d=0;d<3;d++){
            patchH[(1+d)*n+i]=asuint(patchLo[d]);
            patchH[(4+d)*n+i]=asuint(patchHi[d]);
        }
    }
}
// Evaluate a total reaction from the same free prediction every time.
// The reference for sliding stays at the start of the frame.
float3 contactPoint(Particle a,ClothSupport s,float3 trial,out Lambda skin,out Lambda hand,out Lambda ground){
    skin=(Lambda)0;hand=(Lambda)0;ground=(Lambda)0;
    float3 p=trial;
    support(p,a.old,s.predicted,0,a.w,s.skin,skin);
    support(p,a.old,s.predicted,0,a.w,s.glove,hand);
    Hit slab=floorHit(p,a.radius);
    recall(slab,s.memory.slab,a.old);
    float3 pred=p;
    support(p,a.old,pred,0,a.w,slab,ground);
    return p;
}
float3 contactTravel(Particle a,ClothSupport s,float3 p,inout Lambda skin,inout Lambda hand,inout Lambda ground){
    float3 travel=p-a.old;
    inelastic(travel,s.skin,a.w,skin);inelastic(travel,s.glove,a.w,hand);
    inelastic(travel,floorHit(p,a.radius),a.w,ground);
    return travel;
}
// Each point contributes through three local vertices and up to two
// collective modes. Interpolate a mode BEFORE forming its effective mass.
float2 chestShape(Hit h){
    float2 b=0;
    [unroll]for(uint j=0;j<3;j++)b+=h.bary[j]*patches[h.ids[j]].blend;
    return b;
}
// Parallel mass splitting, weighted by participating cloth mass. For mode
// k accumulate P_k = sum_j B_jk m_j (kg). At point i the diagonal is
// sum_k B_ik w_k P_k / m_i. This bounds B W B' by weighted Cauchy-Schwarz,
// and reduces to B_i W B_i' for one point. The actual body receives the
// sum of impulses through B' using its original, unsplit mobilities.
void shareSkin(Hit h,float mass){
    [unroll]for(uint j=0;j<3;j++){
        if(h.bary[j]>0)addScalar(shareIndex(h.ids[j]),mass*h.bary[j]);
    }
    float2 sharedMass=WaveActiveSum(mass*chestShape(h));
    if(WaveIsFirstLane()){
        if(sharedMass.x>0)addScalar(shareIndex(bases.w),sharedMass.x);
        if(sharedMass.y>0)addScalar(shareIndex(bases.w+1),sharedMass.y);
    }
}
float skinMobility(Hit h,float inverseMass){
    float w=0;
    [unroll]for(uint j=0;j<3;j++){
        uint id=h.ids[j];
        w+=h.bary[j]*body[id].w*asfloat(reaction[shareIndex(id)]);
    }
    float2 shape=chestShape(h);
    if(any(shape)){
        float2 total=asfloat(uint2(reaction[shareIndex(bases.w)],reaction[shareIndex(bases.w+1)]));
        w+=dot(shape*total,float2(body[bases.w].w,body[bases.w+1].w));
    }
    return inverseMass*w;
}
// One BVH traversal. Include the retained near planes in the partition
// because loading a neighbouring panel can still activate those contacts.
[numthreads(64,1,1)]
void TextilePlanes(uint i:SV_DispatchThreadID){
    if(i>=fabricH.y)return;
    Particle a=cloth[i];
    ClothSupport s=(ClothSupport)0;
    if(!clothTree.z)s.memory=textileHit[i].memory;
    if(!(configH.y&firstH.w&24))s.memory.hand=(Anchor)0;
    s.predicted=a.p;
    if(detached(i)){textileHit[i]=s;return;}
    float3 x=workH[i];
    Contacts hits=(Contacts)0;
    clothContacts(i,a,x,hits);
    s.predicted=x;s.skin=hits.skin;s.glove=hits.glove;
    recall(s.skin,s.memory.skin,a.old);
    if(configH.y&firstH.w&24)recall(s.glove,s.memory.hand,a.old);
    if(s.skin.face)shareSkin(s.skin,rcp(a.w));
    textileHit[i]=s;
}
[numthreads(64,1,1)]
void TextileContact(uint i:SV_DispatchThreadID){
    if(i>=fabricH.y)return;
    Particle a=cloth[i];
    ClothSupport s=textileHit[i];
    if(detached(i)){
#ifdef LARA_TRACE
        saveY(contactStep,i,stateY(a.p,0));
#endif
        cloth[i].v=0;return;
    }
    if(s.skin.face){
        s.skin.w=skinMobility(s.skin,a.w);
        textileHit[i].skin.w=s.skin.w;
    }
    float h=extentH.z;
    float3 x=s.predicted;
    Lambda skin,hand,ground;
    float3 p=contactPoint(a,s,x,skin,hand,ground);
    float3 travel=contactTravel(a,s,p,skin,hand,ground);
    // Provisional geometry and physical motion for the swept mesh. The
    // final solve below is the only one allowed to transmit to the body.
    a.v=clothTree.z?0:travel/h;
    a.p=p;cloth[i]=a;
#ifdef LARA_TRACE
    traceContact(contactStep,i,p,a.v,p-a.old-travel,s.skin,s.glove,skin,hand,ground);
#endif
}
// Project a skin edge onto the cloth face. Intersect its parameter
// interval with the three barycentric half-spaces. The gap, including
// the interpolated material thickness, is linear on the clipped interval.
float edgeGap(float4 a,float4 b){
    float lo=0,hi=1;
    [unroll]for(uint j=0;j<3;j++){
        if(a[j]<0&&b[j]<0)return 0;
        if(a[j]<0)lo=max(lo,a[j]/(a[j]-b[j]));
        if(b[j]<0)hi=min(hi,a[j]/(a[j]-b[j]));
    }
    return lo<=hi?lerp(a.w,b.w,a.w>b.w?lo:hi):0;
}
// Complement cloth-vertex contacts with skin vertices and crossing
// edges in the face interior. Never change the render topology or hide
// the skin. The second pass gathers the constraints on shared particles.
[numthreads(64,1,1)]
void TextileEnvelope(uint i:SV_DispatchThreadID){
    if(i>=clothTree.y)return;
    ClothFace f=clothFaces[i];
    workH[f.draw]=0;
    if(broken(f.draw))return;
    float3 a=cloth[f.ids.x].p,b=cloth[f.ids.y].p,c=cloth[f.ids.z].p;
    float3 N=cross(b-a,c-a);
    if(!any(N))return;
    float3 n=normalize(N);
    float3 r=float3(cloth[f.ids.x].radius,cloth[f.ids.y].radius,cloth[f.ids.z].radius);
    float pad=max(r.x,max(r.y,r.z));
    float3 lo=min(a,min(b,c))-pad,hi=max(a,max(b,c))+pad;
    float lift=0,inward=0;
    // Usually the entire corrected face lies inside the shared search.
    // Only search uncovered space if a contact pushed it outside.
    uint owner=f.ids.x,count=0,k=1,covered=0;
    float3 lower=0,upper=0;
    if(extentH.z>0&&fabricH.w>patchHeader){
        uint total=patchH[owner];
        count=min(total,fabricH.w-patchHeader);
        [unroll]for(uint d=0;d<3;d++){
            lower[d]=asfloat(patchH[(1+d)*fabricH.y+owner]);
            upper[d]=asfloat(patchH[(4+d)*fabricH.y+owner]);
        }
        // Leaves are emitted in tree order. If scratch filled up, continue
        // after its last leaf instead of clipping the set of contacts.
        covered=countsH.x;
        if(count<total)covered=1+patchH[(patchHeader+count-1)*fabricH.y+owner];
        if(all(lo>=lower)&&all(hi<=upper))
            k=count==total?0:nextH(countsH.x+covered-1);
    }
    uint slot=0;
    [loop]while(slot<count||k!=0){
        uint j;
        if(slot<count){
            j=patchH[(patchHeader+slot)*fabricH.y+owner];
            slot++;
        }else{
            BoxH box=boxH[k];
            if(any(hi<box.lo.xyz)||any(lo>box.hi.xyz)){k=nextH(k);continue;}
            if(k<countsH.x){
                if(covered==countsH.x&&all(box.lo.xyz>=lower)&&all(box.hi.xyz<=upper)){
                    k=nextH(k);continue;
                }
                k*=2;continue;
            }
            j=k-countsH.x;k=nextH(k);
            if(j<covered&&all(upper>=box.lo.xyz)&&all(lower<=box.hi.xyz))continue;
            if(sourceH[j].w>=3)continue;
        }
        TriH t=triH[j];
        float3 u=t.a.xyz,v=t.b.xyz,w=t.c.xyz;
        // The body BVH spans the whole step. For the end-of-step
        // correction discard faces that already moved past this panel.
        if(any(hi<min(u,min(v,w)))||any(lo>max(u,max(v,w))))continue;
        // A limb outside a skirt pushes inwards. A hip on the inside
        // pushes outwards. Resolve the two sides using the skin winding.
        float facing=dot(cross(v-u,w-u),N);
        if(facing==0)continue;
        float3 axis=facing>0?n:-n;
        float3 d=float3(dot(u-a,axis),dot(v-a,axis),dot(w-a,axis));
        if(max(d.x,max(d.y,d.z))+pad<=(facing>0?lift:inward))continue;
        float3 x=barycentric(u,a,b,c,N),y=barycentric(v,a,b,c,N),z=barycentric(w,a,b,c,N);
        if(any(max(x,max(y,z))<0))continue;
        float4 A=float4(x,d.x+dot(x,r)),B=float4(y,d.y+dot(y,r)),C=float4(z,d.z+dot(z,r));
        float gap=max(edgeGap(A,B),max(edgeGap(B,C),edgeGap(C,A)));
        if(facing>0)lift=max(lift,gap);
        else inward=max(inward,gap);
    }
    workH[f.draw]=(lift-inward)*n;
}
[numthreads(64,1,1)]
void TextileLift(uint i:SV_DispatchThreadID){
    if(i>=fabricH.y)return;
    float3 dp=0;
    [loop]for(uint j=adjacency[i];j<adjacency[i+1];j+=3){
        float3 gap=workH[adjacency[j+2]];
        float d=dot(gap,gap);
        if(d>0)dp+=gap*max(0.,1-dot(dp,gap)/d);
    }
    // A face overlap describes a blocked direction for the cloth solve.
    // Keep the same physical points for strain, face queries and fold motion.
    textileHit[i].lift=dp;
}
[numthreads(64,1,1)]
void TextilePairs(uint i:SV_DispatchThreadID){
    if(i>=fabricH.y)return;
    Contacts hits=(Contacts)0;
    if(!detached(i)){
        Particle a=cloth[i];
        queryH(hits,true,a.old,a.old,a.p,a.radius,float2(0,1),i,0);
    }
    if(hits.fabric.depth>0){
        InterlockedAdd(reaction[degreeIndex(i)],1);
        countFabric(hits.fabric);
        guideHit[i]=hits.fabric;
    }else guideHit[i].depth=0;
}
void shareClearance(uint i,Hit hit,float3 separation){
    addForce(repairSlot(i),separation);
    [unroll]for(uint j=0;j<3;j++)
        if(hit.bary[j]>0)addForce(repairSlot(hit.ids[j]-bases.w),-hit.bary[j]*separation);
}
[numthreads(64,1,1)]
void TextileResolve(uint i:SV_DispatchThreadID){
    if(i>=fabricH.y)return;
    Hit hit=guideHit[i];
    Anchor prior=textileHit[i].memory.fabric;
    textileHit[i].memory.fabric=(Anchor)0;
    if(hit.depth<=0)return;
    fabricMotion(hit);
    recall(hit,prior,cloth[i].old);
    float inv=splitInverse(i);
    if(inv+hit.w<=0)return;
    float pressure=hit.depth/(inv+hit.w);
    float dt=extentH.z;
    Lambda impact=fabricImpact(dt*cloth[i].v,0,inv,hit,pressure);
    textileHit[i].memory.fabric=remember(hit,impact,cloth[i].old);
    if(impact.normal>0){
        transmit(hit,impact,dt,11);
        addForce(bases.w+i,loadVector(hit,impact)/dt);
    }
    // The pair still owns its normal, depth and material coordinates.
    // Cache the split inverse mass before the pair buffer changes roles.
    guideHit[i].w=inv+hit.w;
    // The impulse probes report the initial overlap, before relative travel.
    if(passH)shareClearance(i,hit,pressure*hit.n);
}
// Displacements on both sides are measured from the same contact snapshot.
float3 foldTravel(uint i){
    ClothSupport s=textileHit[i];
    return s.physical-s.origin;
}
[numthreads(64,1,1)]
void TextileSeparate(uint i:SV_DispatchThreadID){
    if(i>=fabricH.y)return;
    Hit hit=guideHit[i];
    if(hit.depth<=0||hit.w<=0)return;
    float3 pointTravel=foldTravel(i),relative=0;
    [unroll]for(uint j=0;j<3;j++)
        if(hit.bary[j]>0)relative+=hit.bary[j]*(pointTravel-foldTravel(hit.ids[j]-bases.w));
    float remaining=hit.depth-dot(relative,hit.n);
    if(remaining>0)shareClearance(i,hit,(remaining/hit.w)*hit.n);
}
// The envelope supplies an inward constraint while the face gap is closed.
// Opening the gap releases it. No part of the overlap is added to position.
bool panelBlocked(ClothSupport s){
    return any(s.lift)&&dot(s.physical-s.origin,s.lift)<=dot(s.lift,s.lift);
}
uint supportMode(Lambda l){return l.normal>0?(l.sliding?1u:2u):0u;}
// Measure strain on the contact solution.
float3 trialPoint(uint i,float3 delta){
    Particle a=cloth[i];
    float3 motion=extentH.z*a.w*forceAt(bases.w+i);
    ClothSupport s=textileHit[i];
    if(!any(delta)&&!any(motion))return a.p;
    Lambda skin,hand,ground;
    return contactPoint(a,s,s.predicted+delta+motion,skin,hand,ground);
}
// The draw solve uses p first. Assembly replaces the whole record before
// the equilibrium solve uses x for the load and the recovered drive.
struct ElasticNode {
    float3 x,r,p,ap;
    float3x3 response;
    float mass,budget,diagonal;
    uint begin,end;
};
struct ElasticBlock {float block;float3 load;};
struct ElasticEdge {float block;uint neighbour;};
RWStructuredBuffer<ElasticNode> elasticNode:register(u10);
RWStructuredBuffer<ElasticBlock> elasticBlock:register(u8);
RWStructuredBuffer<ElasticEdge> elasticEdge:register(u11);
// The seam and tile sweeps can update different subsets of a pair.
// Publish one coherent trial for the whole garment before each scatter.
[numthreads(64,1,1)]
void TextileFoldState(uint i:SV_DispatchThreadID){
    if(i>=fabricH.y)return;
    // Only the final trial needs the support modes of unpaired vertices.
    if(!passH&&!reaction[degreeIndex(i)])return;
    clearForce(repairSlot(i));
    Particle a=cloth[i];
    ClothSupport s=textileHit[i];
    Lambda skin,hand,ground;
    float3 motion=extentH.z*a.w*forceAt(bases.w+i);
    float3 p=contactPoint(a,s,s.predicted+s.delta+motion,skin,hand,ground);
    textileHit[i].origin=a.p;
    textileHit[i].physical=p;
    if(passH){
        textileHit[i].node=batches[layerH+i];
        textileHit[i].active=supportMode(skin)|(supportMode(hand)<<2)|(supportMode(ground)<<4);
        // Condensed node IDs are a contiguous prefix of the particle IDs.
        elasticNode[i].p=0;
    }
}
// Reverse the colour order to carry the effect of loaded neighbours back
// through the membrane. P.xyz holds elastic increments, not positions.
// Gravity, bending, collision detection and time integration are not repeated.
[numthreads(256,1,1)]
void TextileBalance(uint group:SV_GroupID,uint j:SV_GroupIndex){
    uint header=6*(layerH+group);
    uint begin=batches[header],middle=batches[header+1];
    uint indices=batches[header+3],n=batches[header+4],part=batches[header+5];
    float4 fabric=part?bottomTensor:tensor;
    for(uint i=j;i<n;i+=256){
        uint k=batches[indices+i];
        P[i]=float4(textileHit[k].delta,cloth[k].w);
    }
    GroupMemoryBarrierWithGroupSync();
    [loop]for(uint c=middle;c>begin;c--){
        for(uint r=batches[c-1]+j;r<batches[c];r+=256)membrane(rows[r],fabric,failure[part],indices,true);
        GroupMemoryBarrierWithGroupSync();
    }
    for(uint i=j;i<n;i+=256){
        textileHit[batches[indices+i]].delta=P[i].xyz;
    }
}
// One workgroup per closed band. Integrate the signed material stretch
// over the cut BEFORE taking its positive part. For constant width this
// is (L-L0)/L0. The one-ply area makes it independent of casing thickness.
// U = K A max(0,mean strain)^2 / 2. Its derivative on triangle i is
// K A_i max(0,mean strain) d|u_i|. Sewn vertices share this load through
// the existing sparse graph, including the seam that closes the loop.
uint tapeHeader(uint group){return batches[loopTableH+2+group];}
uint tapeElement(uint face){return batches[loopTableH+1]+4*face;}
float tapeExtension(float3 a,float3 b,float3 c,Row row){
    return length((b-a)*row.u.y+(c-a)*row.u.z)-1;
}
groupshared float3 loopSum[128];
[numthreads(128,1,1)]
void TextileLoops(uint group:SV_GroupID,uint lane:SV_GroupIndex){
    uint header=tapeHeader(group),count=batches[header];
    float3 total=0;
    for(uint j=lane;j<count;j+=128){
        uint f=batches[header+1+j];
        if(broken(f)){total.z=1;continue;}
        uint at=tapeElement(f);
        Row row=rows[batches[at+3]];
        float strain=tapeExtension(textileHit[batches[at]].physical,
            textileHit[batches[at+1]].physical,textileHit[batches[at+2]].physical,row);
        total.xy+=tapeArea(row)*float2(strain,1);
    }
    loopSum[lane]=total;
    GroupMemoryBarrierWithGroupSync();
    for(uint stride=64;stride;stride>>=1){
        if(lane<stride)loopSum[lane]+=loopSum[lane+stride];
        GroupMemoryBarrierWithGroupSync();
    }
    total=loopSum[0];
    // Any break cancels the shared mode. Negative is a state marker for
    // the local law on surviving fragments, never a compressive tension.
    float draw=total.z>0||total.y<=0?-1:max(0.,total.x/total.y);
    for(uint j=lane;j<count;j+=128){
        uint f=batches[header+1+j];
        if(!broken(f))tensionH[f].lambda.w=draw;
    }
}
// Incremental potential of this frame. Use the actual membrane impulse
// already applied, including the directions at which the XPBD modes acted.
// Reconstructing it from multipliers in a rotated frame invents a force.
[numthreads(64,1,1)]
void TextileTangent(uint f:SV_DispatchThreadID){
    if(f>=clothTree.y)return;
    uint at=layerH+4*f;
    uint3 id=uint3(batches[at],batches[at+1],batches[at+2]);
    Row row=rows[batches[at+3]];
    if(row.u.w==0||broken(f)){
        [unroll]for(uint j=0;j<3;j++)elasticBlock[3*f+j]=(ElasticBlock)0;
        return;
    }
    float3 a=textileHit[id.x].physical;
    float3 b=textileHit[id.y].physical-a,c=textileHit[id.z].physical-a;
    float3 u=b*row.u.y+c*row.u.z,v=b*row.v.y+c*row.v.z;
    float lu=length(u),lv=length(v),shear=dot(u,v);
    float4 D=id.x>=fabricH.z?bottomTensor:tensor;
    float h2A=extentH.z*extentH.z/row.u.w;
    MembraneState applied=tensionH[f];
    float tape=tapeStiffness(row.ids.w);
    float draw=closedTape(row.ids.w)&&applied.lambda.w>=0?applied.lambda.w:max(lu-1,0.);
    float su=D.x*(lu-1)+D.y*(lv-1)+tape*draw;
    float sv=D.y*(lu-1)+D.z*(lv-1);
    // A projective metric for changes of direction as well as length.
    // Bound the stretch coupling by |C12| and the shear curvature by
    // ||[v,u]||^2 + |u.v|. Only the gradient above determines rest forces.
    float shearMetric=D.w*(dot(u,u)+dot(v,v)+abs(shear));
    float ku=h2A*(max(D.x+tape+abs(D.y),lu>0?su/lu:0)+shearMetric);
    float kv=h2A*(max(D.z+abs(D.y),lv>0?sv/lv:0)+shearMetric);
    // The local tape diagonal bounds the collective axial curvature by
    // weighted Cauchy-Schwarz. Only su contributes actual tape tension.
    float3 fu=h2A*(su*unitH(u,0)+D.w*shear*v);
    float3 fv=h2A*(sv*unitH(v,0)+D.w*shear*u);
    float3 residual[3];
    residual[1]=row.u.y*fu+row.v.y*fv+applied.b;
    residual[2]=row.u.z*fu+row.v.z*fv+applied.c;
    residual[0]=-residual[1]-residual[2];
    float3 gu=float3(-row.u.y-row.u.z,row.u.yz);
    float3 gv=float3(-row.v.y-row.v.z,row.v.yz);
    [unroll]for(uint i=0;i<3;i++){
        uint j=(i+1)%3;
        ElasticBlock edge;
        edge.block=ku*gu[i]*gu[j]+kv*gv[i]*gv[j];
        edge.load=(residual[j]-residual[i])/3;
        elasticBlock[3*f+i]=edge;
    }
}
static const float3x3 identityCloth=float3x3(1,0,0,0,1,0,0,0,1);
// Eliminate the supported directions in the diagonal metric. The Schur
// complement retains the opposite surface's mobility. Zero mobility gives
// the constrained-direction filter of Baraff & Witkin, section 5.3.
void restrictAxis(inout float3x3 C,float3 axis,float mobility){
    // Store a factor C of S = C C' so the constrained operator stays
    // positive even when a fully blocked direction has zero mobility.
    float3 u=mul(axis,C);
    float d=dot(u,u)+mobility;
    if(d>0){
        float3 q=mul(C,u)/(d+sqrt(d*mobility));
        C-=float3x3(q.x*u,q.y*u,q.z*u);
    }
}
void restrictContact(inout float3x3 S,uint mode,float3 normal,float mobility){
    if(mode==1)restrictAxis(S,normal,mobility);
    if(mode==2){
        if(mobility==0){S=0;return;}
        restrictAxis(S,float3(1,0,0),mobility);
        restrictAxis(S,float3(0,1,0),mobility);
        restrictAxis(S,float3(0,0,1),mobility);
    }
}
float gloveMobility(Hit hit,float inv){
    if(hit.part!=3&&hit.part!=4)return hit.w;
    float trigger=control[hit.part-3];
    return trigger>0?inv*(1-trigger)/trigger:0;
}
[numthreads(64,1,1)]
void TextileAssemble(uint i:SV_DispatchThreadID){
    if(i>=passH)return;
    uint at=layerH+4*i;
    uint edges=batches[at+1],end=batches[at+2];
    ElasticNode node=(ElasticNode)0;
    node.begin=node.end=batches[at+3];
    for(uint j=edges;j<end;){
        ElasticEdge edge;
        edge.neighbour=batches[j++];
        edge.block=0;
        uint count=batches[j++];
        for(uint k=0;k<count;k++){
            uint tag=batches[j++];
            ElasticBlock pair=elasticBlock[tag&0x7fffffffu];
            edge.block+=pair.block;
            node.r+=(tag&0x80000000u)?-pair.load:pair.load;
        }
        node.diagonal-=edge.block;
        elasticEdge[node.end++]=edge;
    }
    for(uint m=batches[at];m<edges;m++){
        Particle a=cloth[batches[m]];
        node.mass+=1/a.w;
        node.budget+=a.radius*a.radius/a.w;
    }
    node.diagonal+=node.mass;
    node.response=identityCloth;
    for(uint m=batches[at];m<edges;m++){
        uint vertex=batches[m];
        ClothSupport s=textileHit[vertex];
        uint flags=s.active;
        if(panelBlocked(s))flags|=64u;
        if(any(forceAt(repairSlot(vertex))))flags|=128u;
        if(flags){
            float d=node.diagonal;
            restrictContact(node.response,flags&3,s.skin.n,d*s.skin.w);
            if(flags&12)restrictContact(node.response,(flags>>2)&3,s.glove.n,d*gloveMobility(s.glove,cloth[vertex].w));
            restrictContact(node.response,(flags>>4)&3,float3(0,1,0),0);
            if(flags&64)restrictAxis(node.response,unitH(s.lift,0),0);
            if(flags&128)restrictAxis(node.response,unitH(forceAt(repairSlot(vertex)),0),0);
        }
    }
    node.x=node.r; // unprojected load, used to recover support reactions
    node.r=mul(node.r,node.response);
    node.p=node.r/node.diagonal;
    elasticNode[i]=node;
}
// One group owns a whole connected component, including the rows crossing
// tile boundaries. Cache directions in group memory, spilling only the tail
// of large pieces. The matrix and all Krylov vectors stay on the GPU.
groupshared float3 cgDirection[2048];
groupshared float4 cgPartial[256];
float4 pieceSum(float4 v,uint lane){
    cgPartial[lane]=v;
    GroupMemoryBarrierWithGroupSync();
    [unroll]for(uint stride=128;stride;stride>>=1){
        if(lane<stride)cgPartial[lane]+=cgPartial[lane+stride];
        GroupMemoryBarrierWithGroupSync();
    }
    float4 total=cgPartial[0];
    GroupMemoryBarrierWithGroupSync();
    return total;
}
float3 directionAt(uint i,uint first){
    if(i-first<2048)return cgDirection[i-first];
    ElasticNode n=elasticNode[i];
    return mul(n.response,n.p);
}
// With diagonal d, off-diagonals B and support mobility C C'/d, solve
// (d I + C' B C) y = C' load. Only C y moves the textile. Keep blocked
// loads out of the Krylov vectors, even on a completely immobile support.
// No additional time, gravity or collision detection inside PCG.
[numthreads(256,1,1)]
void TextileEquilibrium(uint group:SV_GroupID,uint lane:SV_GroupIndex){
    uint first=batches[passH+group],end=batches[passH+group+1];
    float4 local=0;
    for(uint i=first+lane;i<end;i+=256){
        ElasticNode n=elasticNode[i];
        float3 p=mul(n.response,n.p);
        local+=float4(dot(n.r,n.p),n.budget,n.mass,any(n.response[0]!=identityCloth[0])||
            any(n.response[1]!=identityCloth[1])||any(n.response[2]!=identityCloth[2])?1:0);
        if(i-first<2048)cgDirection[i-first]=p;
    }
    float4 totals=pieceSum(local,lane);
    float rz=totals.x;
    float tolerance=max(totals.y,rz*1.192092896e-7);
    float3 drift=0;
    // The caliper is a refinement budget, not a dead zone for static
    // loads. Even a sub-caliper residual gets its first descent direction.
    [loop]for(uint it=0;it<3*(end-first)&&rz>0;it++){
        float4 product=0;
        for(uint k=first+lane;k<end;k+=256){
            ElasticNode n=elasticNode[k];
            float3 p=directionAt(k,first),neighbours=0;
            for(uint e=n.begin;e<n.end;e++){
                ElasticEdge edge=elasticEdge[e];
                neighbours+=edge.block*directionAt(edge.neighbour,first);
            }
            elasticNode[k].ap=neighbours;
            product+=float4(n.diagonal*dot(n.p,n.p)+dot(p,neighbours),n.mass*p);
        }
        float4 denom=pieceSum(product,lane);
        if(!(denom.x>0))break;
        float alpha=rz/denom.x;
        // Internal loads conserve momentum on an isolated piece. An external
        // support may legitimately change the centre-of-mass velocity.
        if(totals.w==0)drift+=denom.yzw*(alpha/totals.z);
        float next=0;
        for(uint j=first+lane;j<end;j+=256){
            ElasticNode n=elasticNode[j];
            float3 r=n.r-alpha*(n.diagonal*n.p+mul(n.ap,n.response));
            elasticNode[j].x=n.x-alpha*n.ap;
            elasticNode[j].r=r;
            next+=dot(r,r)/n.diagonal;
        }
        next=pieceSum(float4(next,0,0,0),lane).x;
        if(!(next>tolerance))break;
        float beta=next/rz;
        rz=next;
        for(uint v=first+lane;v<end;v+=256){
            ElasticNode n=elasticNode[v];
            float3 p=n.r/n.diagonal+beta*n.p;
            elasticNode[v].p=p;
            if(v-first<2048)cgDirection[v-first]=mul(n.response,p);
        }
        AllMemoryBarrierWithGroupSync();
    }
    for(uint v=first+lane;v<end;v+=256){
        ElasticNode n=elasticNode[v];
        // The residual in filtered directions is reaction, even when the
        // whole piece sticks and no Krylov direction is needed.
        elasticNode[v].x=(n.x-mul(n.response,n.r))/n.diagonal-drift;
    }
}
// The elastic diagonal gives the normal reaction of the coupled mesh.
// Enforce the Coulomb disk on the actual relative motion. The particle's
// inertia governs the tangential impulse exchanged with the other surface.
void coupledSupport(inout float3 p,float3 before,float3 predicted,float inv,float massInv,Hit h,inout Lambda L){
    if(!any(h.n))return;
    float depth=h.depth+dot(predicted-p,h.n)-h.w*L.normal;
    float old=L.normal;
    float3 tangent=L.tangent;
    L.normal=max(0.,old+depth/(inv+h.w));
    float3 slip=p-before-h.move;
    slip-=h.n*dot(h.n,slip);
    frictionDisk(L,slip+h.bias-massInv*tangent,0,massInv+h.w);
    p+=inv*(L.normal-old)*h.n+massInv*(L.tangent-tangent);
}
[numthreads(64,1,1)]
void TextileCandidate(uint i:SV_DispatchThreadID){
    if(i>=fabricH.y)return;
    if(detached(i)){
#ifdef LARA_TRACE
        for(uint stage=baseStep;stage<=acceptedStep;stage++)
            saveY(stage,i,stateY(cloth[i].p,cloth[i].v));
#endif
        return;
    }
    Particle a=cloth[i];
    ClothSupport s=textileHit[i];
    ElasticNode n=elasticNode[s.node];
    float h=extentH.z,inv=1/n.diagonal;
    float3 motion=h*a.w*forceAt(bases.w+i);
    Lambda skin,hand,ground;
    float3 base=contactPoint(a,s,s.predicted+s.delta+motion,skin,hand,ground);
    float3 p=base+n.x;
    // A condensed shell shares one displacement. Reconstruct each member's
    // own reaction from its compliance instead of copying the net force.
    if(n.mass>1/a.w){
        float3 dx=mul(n.response,mul(n.x,n.response));
        p=base+dx;
        if(s.active&3){
            float3 axis=(s.active&3)==2?dx:s.skin.n*dot(s.skin.n,dx);
            p+=s.skin.w>0?axis*(inv/s.skin.w):(n.x-dx)/(a.w*n.mass);
        }
    }
#ifdef LARA_TRACE
    // Report the actual recovered global drive separately from the next
    // unilateral correction. Both velocities here are trial displacements/h.
    saveY(baseStep,i,stateY(base,(base-a.old)/h));
    saveY(driveStep,i,stateY(p,(p-a.old)/h));
#endif
    coupledSupport(p,a.old,s.predicted,inv,a.w,s.skin,skin);
    Hit glove=s.glove;
    if((glove.part==3&&control.x>0)||(glove.part==4&&control.y>0)){
        // Trigger compliance belongs to the physical particle. Keep it when
        // switching from its bare inverse mass to the coupled diagonal.
        glove.w=gloveMobility(glove,a.w);
        glove.part=0;
        coupledSupport(p,a.old,s.predicted,inv,a.w,glove,hand);
    }
    Hit slab=floorHit(p,a.radius);
    recall(slab,s.memory.slab,a.old);
    slab.depth=floorH(p)+a.radius-p.y;
    float3 predicted=p;
    coupledSupport(p,a.old,predicted,inv,a.w,slab,ground);
    // Positions are final. Separate pre-existing overlap from momentum
    // before transmitting the reactions. TextileFinish reads the response
    // of the assembled support for particles sticking to the skin.
    float3 travel=contactTravel(a,s,p,skin,hand,ground);
    float3 accepted=travel;
    // A split diagonal is a solve metric, not the motion of a skin
    // triangle. Resolve the sticking carrier after BOTH load reductions.
    bool carried=skin.normal>0&&!skin.sliding&&hand.normal<=0&&ground.normal<=0;
    textileHit[i].active=uint(carried);
    if(hand.normal>0&&!hand.sliding)
        accepted=s.glove.move-gloveMobility(s.glove,a.w)*loadVector(s.glove,hand);
    if(ground.normal>0&&!ground.sliding)accepted=0;
    if(!clothTree.z){
        transmit(s.skin,skin,h,9);
        transmit(s.glove,hand,h,10);
        s.memory.skin=remember(s.skin,skin,a.old);
        s.memory.hand=remember(s.glove,hand,a.old);
        s.memory.slab=remember(slab,ground,a.old);
        textileHit[i].memory=s.memory;
        textileHit[i].skinForce=s.memory.skin.face?skin.normal/(h*h):0;
    }
    a.p=p;
    a.v=clothTree.z?0:accepted/h;
    a.contactInv=clothTree.z?0:(skin.sliding?-skin.normal:skin.normal);
#ifdef LARA_TRACE
    traceContact(coupledStep,i,p,clothTree.z?0:travel/h,0,s.skin,s.glove,skin,hand,ground);
    traceContact(acceptedStep,i,p,a.v,p-a.old-h*a.v,s.skin,s.glove,skin,hand,ground);
#endif
    cloth[i]=a;
}
// Resolve working draws on the shared trial BEFORE assembling equilibrium.
// The strip displacement is a trial increment, never a second integration.
// One group per strip. Each interval has at least two triangles, hence
// six free edge records in u8. Cache the first group of intervals in shared memory
// and spill longer strips into their own records without cutting the chain.
groupshared float4 strapCache[4][256];
groupshared uint strapFlags;
float4 readStrip(uint base,uint slot,uint i){
    if(i<256)return strapCache[slot][i];
    ElasticBlock e=elasticBlock[base+4*(i-256)+slot];
    return float4(e.block,e.load);
}
void writeStrip(uint base,uint slot,uint i,float4 v){
    if(i<256)strapCache[slot][i]=v;
    else{
        ElasticBlock e;e.block=v.x;e.load=v.yzw;
        elasticBlock[base+4*(i-256)+slot]=e;
    }
}
void stripSync(uint count){
    if(count>256)AllMemoryBarrierWithGroupSync();
    else GroupMemoryBarrierWithGroupSync();
}
// Parallel cyclic reduction of a tridiagonal principal submatrix. An
// inactive equation sets its own tension to zero. The other coefficients
// are the Jacobian products J M^-1 J', with no spring or penalty term.
[numthreads(256,1,1)]
void TextileStrap(uint group:SV_GroupID,uint lane:SV_GroupIndex){
    uint base=batches[layerH+group],count=batches[base],scratch=batches[base+1];
    if(lane==0)strapFlags=0;
    GroupMemoryBarrierWithGroupSync();
    for(uint i=lane;i<count;i+=256){
        uint h=base+2+5*i;
        float3 fibre=0;
        uint first=batches[h+2],end=batches[h+3];
        float3 origin=textileHit[batches[first]].physical;
        for(uint k=first;k<end;k+=2)
            fibre+=asfloat(batches[k+1])*(textileHit[batches[k]].physical-origin);
        if(failure.x>0){
            uint faces=batches[base+2+5*count],firstFace=scratch/3+i*faces;
            for(uint f=firstFace;f<firstFace+faces;f++)if(broken(f))fibre=0;
        }
        float excess=length(fibre)-1;
        writeStrip(scratch,0,i,float4(unitH(fibre,0),excess));
        if(excess>0)InterlockedOr(strapFlags,1);
    }
    stripSync(count);
    if(!strapFlags)return;
    for(uint i=lane;i<count;i+=256){
        uint h=base+2+5*i;
        float3 axis=readStrip(scratch,0,i).xyz;
        float lo=0,hi=0;
        if(i>0)lo=asfloat(batches[h+1])*dot(readStrip(scratch,0,i-1).xyz,axis);
        if(i+1<count)hi=asfloat(batches[h+6])*dot(readStrip(scratch,0,i+1).xyz,axis);
        writeStrip(scratch,1,i,float4(lo,hi,0,1));
    }
    stripSync(count);

    // Feasible active set. Start with the entire strap so initially slack
    // sections can take up load in the first direct solve. On compression
    // advance only to the first zero multiplier, release and solve again.
    // An inactive interval can rejoin only if its draw bound is violated.
    float previousWork=asfloat(0xff7fffffu);
    [loop]for(;;){
        for(uint i=lane;i<count;i+=256){
            float4 state=readStrip(scratch,1,i);
            float d=asfloat(batches[base+2+5*i]);
            float4 row=float4(state.x,d,state.y,readStrip(scratch,0,i).w);
            writeStrip(scratch,2,i,state.w>0?row:float4(0,1,0,0));
        }
        uint src=2;
        stripSync(count);
        [loop]for(uint step=1;step<count;step<<=1){
            for(uint i=lane;i<count;i+=256){
                float4 row=readStrip(scratch,src,i);
                float4 l=readStrip(scratch,src,i>=step?i-step:i);
                float4 r=readStrip(scratch,src,i+step<count?i+step:i);
                float a=l.y>0?row.x/l.y:0;
                float b=r.y>0?row.z/r.y:0;
                writeStrip(scratch,src^1u,i,float4(-a*l.x,row.y-a*l.z-b*r.x,-b*r.z,row.w-a*l.w-b*r.w));
            }
            src^=1u;
            stripSync(count);
        }
        if(lane==0)strapFlags=0xffffffffu;
        GroupMemoryBarrierWithGroupSync();
        for(uint i=lane;i<count;i+=256){
            float4 row=readStrip(scratch,src,i);
            float x=row.y>0?row.w/row.y:0;
            float prior=readStrip(scratch,1,i).z;
            float alpha=x<0?prior/(prior-x):asfloat(0x7f800000u);
            if(x<0)InterlockedMin(strapFlags,asuint(alpha));
            writeStrip(scratch,src^1u,i,float4(x,alpha,0,0));
        }
        stripSync(count);
        uint stepBits=strapFlags;
        float work=0;
        GroupMemoryBarrierWithGroupSync();
        if(lane==0)strapFlags=0;
        GroupMemoryBarrierWithGroupSync();
        for(uint i=lane;i<count;i+=256){
            float4 state=readStrip(scratch,1,i);
            float2 trial=readStrip(scratch,src^1u,i).xy;
            if(stepBits!=0xffffffffu){
                if(trial.y<=asfloat(stepBits))state.zw=0;
                else state.z=max(0.,lerp(state.z,trial.x,asfloat(stepBits)));
            }else{
                state.z=trial.x;
                work+=state.z*readStrip(scratch,0,i).w;
                if(state.w==0){
                    float draw=readStrip(scratch,0,i).w;
                    if(i>0)draw-=state.x*readStrip(scratch,src^1u,i-1).x;
                    if(i+1<count)draw-=state.y*readStrip(scratch,src^1u,i+1).x;
                    if(draw>0){state.w=1;InterlockedOr(strapFlags,1);}
                }
            }
            writeStrip(scratch,1,i,state);
        }
        stripSync(count);
        if(stepBits==0xffffffffu){
            if(!strapFlags)break;
            // At a feasible principal solution twice the dual objective
            // equals lambda' * excess. A binding set cannot be revisited
            // with the same objective, even at floating-point ties.
            float value=pieceSum(float4(work,0,0,0),lane).x;
            if(!(value>previousWork))break;
            previousWork=value;
        }
        GroupMemoryBarrierWithGroupSync();
    }
    for(uint i=lane;i<count;i+=256){
        uint h=base+2+5*i;
        float3 pull=readStrip(scratch,0,i).xyz*readStrip(scratch,1,i).z,other=0;
        if(i+1<count)other=readStrip(scratch,0,i+1).xyz*readStrip(scratch,1,i+1).z;
        for(uint k=batches[h+3];k<batches[h+4];k+=3){
            uint node=batches[k];
            elasticNode[node].p=-asfloat(batches[k+1])*pull-asfloat(batches[k+2])*other;
        }
    }
}

float3 limitLoad(float3 d,float reach,float mobility){
    float sq=dot(d,d);
    return sq>reach*reach?d*(mobility*(reach*rsqrt(sq)-1)):0;
}
// Global projected dual step on both material axes, evaluated on the
// direct strip solution. Every row sees one coherent iterate, including
// across tile seams. The existing sparse incidence sums the reactions.
[numthreads(64,1,1)]
void TextileLimits(uint f:SV_DispatchThreadID){
    if(f>=clothTree.y)return;
    uint at=layerH+4*f;
    Row row=rows[batches[at+3]];
    float3 pull[3];
    pull[0]=pull[1]=pull[2]=0;
    if(row.u.w!=0&&!broken(f)){
        float3 p[3];
        [unroll]for(uint k=0;k<3;k++){
            uint i=batches[at+k];
            p[k]=textileHit[i].physical+elasticNode[textileHit[i].node].p;
        }
        float3 b=p[1]-p[0],c=p[2]-p[0];
        float3 u=limitLoad(b*row.u.y+c*row.u.z,maxAcross(row.ids.w),asfloat(batches[passH+2*f]));
        float3 v=limitLoad(b*row.v.y+c*row.v.z,maxAlong(row.ids.w),asfloat(batches[passH+2*f+1]));
        pull[1]=row.u.y*u+row.v.y*v;
        pull[2]=row.u.z*u+row.v.z*v;
        pull[0]=-pull[1]-pull[2];
    }
    [unroll]for(uint j=0;j<3;j++)elasticBlock[3*f+j].load=(pull[j]-pull[(j+1)%3])/3;
}
[numthreads(64,1,1)]
void TextileGather(uint i:SV_DispatchThreadID){
    if(i>=passH)return;
    uint at=layerH+4*i;
    float3 load=0;
    for(uint j=batches[at+1];j<batches[at+2];){
        uint end=j+2+batches[j+1];
        for(j+=2;j<end;j++){
            uint tag=batches[j];
            float3 l=elasticBlock[tag&0x7fffffffu].load;
            load+=(tag&0x80000000u)?-l:l;
        }
    }
    // A condensed node has the total mass of its members. Reclassify all
    // contacts changed by the global draw against the original free point.
    // The next residual includes these loads without moving anything after
    // the equilibrium solve.
    float mass=0;
    uint first=batches[at],end=batches[at+1];
    for(uint j=first;j<end;j++)mass+=rcp(cloth[batches[j]].w);
    float3 pull=elasticNode[i].p+load/mass;
    for(uint k=first;k<end;k++){
        uint v=batches[k];
        clearForce(repairSlot(v));
        if(!any(pull)||detached(v))continue;
        ClothSupport s=textileHit[v];
        Particle a=cloth[v];
        float3 motion=extentH.z*a.w*forceAt(bases.w+v);
        Lambda skin,hand,ground;
        s.delta+=pull;
        float3 p=contactPoint(a,s,s.predicted+s.delta+motion,skin,hand,ground);
        textileHit[v].delta=s.delta;
        textileHit[v].physical=p;
        textileHit[v].active=supportMode(skin)|(supportMode(hand)<<2)|(supportMode(ground)<<4);
    }
}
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
[numthreads(64,1,1)]
void TextileFinish(uint i:SV_DispatchThreadID){
    if(i>=fabricH.y)return;
    // The same material point at the two ends of the physical step.
    // This reads all simultaneous reactions, never a provisional per-point
    // compliance. Positions remain the output of TextileCandidate.
    if(extentH.z>0&&!clothTree.z&&cloth[i].contactInv>0&&textileHit[i].active!=0){
        Hit hit=textileHit[i].skin;
        TriH t=triH[hit.face-1];
        float3 travel=hit.bary.x*(body[hit.ids.x].old-t.oldA.xyz)
                     +hit.bary.y*(body[hit.ids.y].old-t.oldB.xyz)
                     +hit.bary.z*(body[hit.ids.z].old-t.oldC.xyz);
        cloth[i].v=travel/extentH.z;
    }
    float3 normal=0,p=cloth[i].p;
    [loop]for(uint k=adjacency[i];k<adjacency[i+1];k+=3)
        if(!broken(adjacency[k+2]))
            normal+=cross(cloth[adjacency[k]].p-p,cloth[adjacency[k+1]].p-p);
    // Dress replaces old at the start of each frame. After all contacts
    // its three components are available for the rendering normal.
    cloth[i].old=unitH(normal,float3(0,1,0));
}
[numthreads(64,1,1)]
void TextileSurface(uint i:SV_DispatchThreadID){
    if(i>=clothTree.y)return;
    ClothFace f=clothFaces[i];
    uint start=fabricH.x+(f.surface>>4);
    uint rim=f.surface&7u;
    bool rounded=(f.surface&8u)!=0;
    bool hole=broken(f.draw);
    [unroll]for(uint k=0;k<3;k++){
        uint a=hole?f.ids.x:f.ids[k];
        float3 p=cloth[a].p-positionH.xyz,n=cloth[a].old;
        // The solver's caliper is in metres. Neither screen coverage nor
        // in-plane strain can change the distance between these two skins.
        float3 halfWall=hole?0:n*cloth[a].radius;
        skinH[start+k].p=p+halfWall;
        skinH[start+k].n=n;
        skinH[start+k+3].p=p-halfWall;
        skinH[start+k+3].n=-n;
    }
    if(rounded&&rim){
        uint rail=start+6;
        [loop]for(uint k=0;k<3;k++)if(rim&(1u<<k)){
            [unroll]for(uint end=0;end<2;end++){
                uint a=f.ids[(k+end)%3];
                uint strip=2*(fabricH.y+1+a);
                float3 p=cloth[a].p,n=cloth[a].old;
                float3 before=p-cloth[adjacency[strip]].p;
                float3 after=cloth[adjacency[strip+1]].p-p;
                float3 tangent=unitH(before,0)+unitH(after,0);
                float3 axis=abs(n.x)<abs(n.y)?float3(1,0,0):float3(0,1,0);
                float3 side=unitH(cross(tangent,n),unitH(cross(axis,n),0));
                // The two half-angle directions and equator lie on the
                // same circular section as the collision envelope.
                float3 dirs[3]={unitH(side+n,side),side,unitH(side-n,side)};
                [unroll]for(uint j=0;j<3;j++){
                    uint dst=rail+2*j+end;
                    float3 center=hole?cloth[f.ids.x].p:p;
                    skinH[dst].p=center-positionH.xyz+(hole?0:dirs[j]*cloth[a].radius);
                    skinH[dst].n=dirs[j];
                }
            }
            rail+=6;
        }
    }
    if(hole)InterlockedAdd(eventsH[13],1);
    else InterlockedAdd(eventsH[12],2+(rounded?8:2)*countbits(rim));
}
