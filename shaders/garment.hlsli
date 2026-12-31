// One frame prediction. A reverse membrane sweep uses the same XPBD
// multipliers and the contact response at the current trial position.
struct ClothSupport {
    Hit skin,glove;
    float3 predicted,lift,delta;
    uint active,node;
    ContactMemory memory;
    float3 warm; // projection used only to condition the membrane predictor
    float3 incident; // swept elastic motion before geometric repair
    float3 origin; // frozen envelope used by supportedPoint
    float3 physical;
    Lambda normalSkin,normalHand,normalFloor;
};
RWStructuredBuffer<ClothSupport> textileHit:register(u12);
void clearTextileMemory(uint i){textileHit[i]=(ClothSupport)0;}
struct MembraneState {float4 lambda;float3 b,c;};
RWStructuredBuffer<MembraneState> tensionH:register(u13);
float3 trialPoint(uint i,float3 delta);
float3 keepClear(float3 p,float3 target,float3 separation,ClothSupport s,float radius,float3 prior,float3 anchor);
groupshared float4 P[32768/16];
// XPD4. Bits 0..1 are plies, the next two fields are extension in
// hundredths of a percent in pattern coordinates. Bit 31 tags sewn tape.
float maxAcross(uint tag){return 1+float((tag>>2)&0x3fffu)/10000.;}
float maxAlong(uint tag){return 1+float((tag>>16)&0x3fffu)/10000.;}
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
    // A separate circumferential tape works only in extension. A folded
    // casing alone has the ordinary fabric tensor in both directions.
    if((row.ids.w&0x80000000u)!=0){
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
void fold(Row row,float limit){
    if(limit>0&&(broken(uint(row.v.x))||broken(uint(row.v.y))))return;
    uint4 id=row.ids;
    float3 a=P[id.x].xyz,e=P[id.y].xyz-a,p=P[id.z].xyz-a,q=P[id.w].xyz-a;
    float3 u=cross(e,p),v=cross(q,e);
    float uu=dot(u,u),vv=dot(v,v),l=length(e);
    if(uu==0||vv==0||l==0)return;
    float3 g[4];
    g[2]=u*(-l/uu);g[3]=v*(-l/vv);
    g[1]=-(g[2]*dot(p,e)+g[3]*dot(q,e))/(l*l);
    g[0]=-g[1]-g[2]-g[3];
    float angle=atan2(dot(e/l,cross(u,v)),dot(u,v))-row.u.x;
    float denom=row.u.y/(extentH.z*extentH.z);
    [unroll]for(uint k=0;k<4;k++)denom+=P[id[k]].w*dot(g[k],g[k]);
    float dl=-atan2(sin(angle),cos(angle))/denom;
    [unroll]for(uint j=0;j<4;j++)P[id[j]].xyz+=P[id[j]].w*dl*g[j];
}
// An adhered point starts the membrane sweep in the frame of the actual
// support. Remove this predictor contribution before measuring the new
// pressure: adhesion has to pay for itself again at the end of the step.
void predictSupported(inout float3 q,Particle a,Anchor anchor){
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
    if(hit.depth<=0)return;
    recall(hit,anchor,a.p);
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
                predictSupported(q,a,memory.skin);
                predictSupported(q,a,memory.hand);
                predictSupported(q,a,memory.slab);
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
[numthreads(64,1,1)]
void TextileContact(uint i:SV_DispatchThreadID){
    if(i>=fabricH.y)return;
    Particle a=cloth[i];
    ClothSupport s=(ClothSupport)0;
    if(!clothTree.z)s.memory=textileHit[i].memory;
    if(!(configH.y&firstH.w&24))s.memory.hand=(Anchor)0;
    s.predicted=a.p;
    if(detached(i)){
#ifdef LARA_TRACE
        saveY(contactStep,i,stateY(a.p,0));
#endif
        textileHit[i]=s;cloth[i].v=0;return;
    }
    float h=extentH.z;
    float3 x=workH[i];
    Contacts hits=(Contacts)0;
    clothContacts(i,a,x,hits);
    s.predicted=x;s.skin=hits.skin;s.glove=hits.glove;
    recall(s.skin,s.memory.skin,a.old);
    if(configH.y&firstH.w&24)recall(s.glove,s.memory.hand,a.old);
    textileHit[i]=s;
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
    // Non-penetration drift correction. Actual momentum transfer is
    // already handled by TextileContact. Do not inject a launch velocity.
    if(!any(dp))return;
    Particle a=cloth[i];
    float3 target=a.p+dp;
    if(extentH.z>0){
        target=keepClear(a.p,target,dp,textileHit[i],a.radius,0,a.p);
        textileHit[i].lift=target-a.p;
    }
    cloth[i].p=target;
}
// One frozen contact per vertex, beyond the three guide contact arrays.
// Finish counting all textile and fibre contacts before splitting masses.
uint pairIndex(uint i){return 3*countsH.z*HAIR_POINTS+i;}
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
        guideHit[pairIndex(i)]=hits.fabric;
    }else guideHit[pairIndex(i)].depth=0;
}
void shareClearance(uint i,Hit hit,float3 separation){
    addForce(repairSlot(i),separation);
    [unroll]for(uint j=0;j<3;j++)
        if(hit.bary[j]>0)addForce(repairSlot(hit.ids[j]-bases.w),-hit.bary[j]*separation);
}
[numthreads(64,1,1)]
void TextileResolve(uint i:SV_DispatchThreadID){
    if(i>=fabricH.y)return;
    Hit hit=guideHit[pairIndex(i)];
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
    // Cache the split inverse mass before the guide buffer changes roles.
    guideHit[pairIndex(i)].w=inv+hit.w;
    // The impulse probes report the initial overlap, before relative travel.
    if(passH)shareClearance(i,hit,pressure*hit.n);
}
// Limit a geometric separation to the room still available on each
// support plane. A compliant support keeps its already accepted depth.
float roomFor(float3 p,float3 dx,float3 predicted,Hit hit){
    float inward=-dot(dx,hit.n);
    if(inward<=0)return 1;
    return saturate((dot(p-predicted,hit.n)-hit.depth)/inward);
}
float3 limitedStep(float3 p,float3 step,ClothSupport s,float radius,float3 prior,float3 anchor){
    float fraction=min(roomFor(p,step,s.predicted,s.skin),roomFor(p,step,s.predicted,s.glove));
    float inward=-dot(step,prior);
    if(inward>0)fraction=min(fraction,saturate(dot(p-anchor,prior)/inward));
    if(step.y<0)fraction=min(fraction,saturate((p.y-floorH(p)-radius)/(-step.y)));
    return p+fraction*step;
}
float3 keepClear(float3 p,float3 target,float3 separation,ClothSupport s,float radius,float3 prior,float3 anchor){
    float d=dot(separation,separation);
    if(d<=0)return p;
    float gap=dot(target-p,separation);
    if(gap<=0)return p;
    return limitedStep(p,separation*(gap/d),s,radius,prior,anchor);
}
// Snapshot the unseparated trial on both sides of every retained fold.
// The skin lift is part of this motion. The fold correction itself is not.
float3 foldTravel(uint i){
    ClothSupport s=textileHit[i];
    return keepClear(s.physical,s.origin,s.lift,s,cloth[i].radius,0,s.origin)-s.origin;
}
[numthreads(64,1,1)]
void TextileSeparate(uint i:SV_DispatchThreadID){
    if(i>=fabricH.y)return;
    Hit hit=guideHit[pairIndex(i)];
    if(hit.depth<=0||hit.w<=0)return;
    float3 pointTravel=foldTravel(i),relative=0;
    [unroll]for(uint j=0;j<3;j++)
        if(hit.bary[j]>0)relative+=hit.bary[j]*(pointTravel-foldTravel(hit.ids[j]-bases.w));
    float remaining=hit.depth-dot(relative,hit.n);
    if(remaining>0)shareClearance(i,hit,(remaining/hit.w)*hit.n);
}
// Evaluate the same prediction with the already detected contacts. A geometric
// repair limits the available motion but never supplies a launch velocity.
float3 supportedPoint(Particle a,ClothSupport s,float3 separation,float3 p,out uint active){
    float3 q=keepClear(p,a.p,s.lift,s,a.radius,0,a.p);
    active=any(q!=p)?64u:0u;
    // Hold the relative Jacobi correction during a local sweep. Never
    // project a moving fold back onto an absolute target from detection.
    if(!any(separation))return q;
    float3 result=limitedStep(q,separation,s,a.radius,s.lift,a.p);
    if(any(result!=q))active|=128u;
    return result;
}
uint supportMode(Lambda l){return l.normal>0?(l.sliding?1u:2u):0u;}
// The lower panel starts at the outfit split. Its membrane and yarn must
// measure the same contact solution, before skin lift and fold clearance.
// Keep the upper panel on its existing path.
bool physicalStrain(uint i){return i>=fabricH.z;}
float3 trialPoint(uint i,float3 delta){
    Particle a=cloth[i];
    float3 motion=extentH.z*a.w*forceAt(bases.w+i);
    ClothSupport s=textileHit[i];
    float3 separation=0;
    if(!physicalStrain(i))separation=a.w*forceAt(repairSlot(i));
    // a.p already includes TextileLift, even for a zero elastic increment.
    if(!any(delta)&&!any(motion)&&!any(physicalStrain(i)?s.lift:separation))return a.p;
    Lambda skin,hand,ground;
    float3 p=contactPoint(a,s,s.predicted+delta+motion,skin,hand,ground);
    if(physicalStrain(i))return p;
    uint ignored;
    return supportedPoint(a,s,separation,p,ignored);
}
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
    if(passH)textileHit[i].active=supportMode(skin)|(supportMode(hand)<<2)|(supportMode(ground)<<4);
}
// These UAV slots are rebound only between hair projection and the cloth
// commit. Node.x holds the starting position, then load and final drive.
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
// Classify the refreshed separation before the elastic tangent uses it.
[numthreads(64,1,1)]
void TextileTrial(uint i:SV_DispatchThreadID){
    if(i>=fabricH.y)return;
    Particle a=cloth[i];
    ClothSupport s=textileHit[i];
    uint active;
    // Classify blocked directions even when clearance is excluded from strain.
    float3 cleared=supportedPoint(a,s,a.w*forceAt(repairSlot(i)),s.physical,active);
    elasticNode[i].x=physicalStrain(i)?s.physical:cleared;
    textileHit[i].active=s.active|active;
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
    float3 a=elasticNode[id.x].x,b=elasticNode[id.y].x-a,c=elasticNode[id.z].x-a;
    float3 u=b*row.u.y+c*row.u.z,v=b*row.v.y+c*row.v.z;
    float lu=length(u),lv=length(v),shear=dot(u,v);
    float4 D=id.x>=fabricH.z?bottomTensor:tensor;
    float h2A=extentH.z*extentH.z/row.u.w;
    float tape=tapeStiffness(row.ids.w);
    float su=D.x*(lu-1)+D.y*(lv-1)+tape*max(lu-1,0.);
    float sv=D.y*(lu-1)+D.z*(lv-1);
    // A projective metric for changes of direction as well as length.
    // Bound the stretch coupling by |C12| and the shear curvature by
    // ||[v,u]||^2 + |u.v|. Only the gradient above determines rest forces.
    float shearMetric=D.w*(dot(u,u)+dot(v,v)+abs(shear));
    float ku=h2A*(max(D.x+tape+abs(D.y),lu>0?su/lu:0)+shearMetric);
    float kv=h2A*(max(D.z+abs(D.y),lv>0?sv/lv:0)+shearMetric);
    MembraneState applied=tensionH[f];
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
        if(flags){
            float d=node.diagonal;
            restrictContact(node.response,flags&3,s.skin.n,d*s.skin.w);
            if(flags&12)restrictContact(node.response,(flags>>2)&3,s.glove.n,d*gloveMobility(s.glove,cloth[vertex].w));
            restrictContact(node.response,(flags>>4)&3,float3(0,1,0),0);
            if(flags&64)restrictAxis(node.response,unitH(s.lift,0),0);
            if(flags&128)restrictAxis(node.response,unitH(forceAt(repairSlot(vertex)),0),0);
        }
        textileHit[vertex].node=i;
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
    [loop]for(uint it=0;it<3*(end-first)&&rz>tolerance;it++){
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
// Recover the unilateral pressure with the diagonal metric of the
// global solve. A support can unload or reach its friction cone. Only this
// accepted state can exchange momentum with skin and update velocity.
float3 mechanicalPoint(Particle a,ClothSupport s,uint i){
    a.p=s.origin;
    float3 separation=a.w*forceAt(repairSlot(i));
    uint ignored;
    float3 q=supportedPoint(a,s,separation,s.physical,ignored);
    // The reaction on an adhesive support cancels tangential drift of a
    // repair as well. A normal release is still possible.
    float3 dp=q-s.physical;
    if(s.normalSkin.normal>0&&!s.normalSkin.sliding)dp=s.skin.n*dot(dp,s.skin.n);
    if(s.normalHand.normal>0&&!s.normalHand.sliding)dp=s.glove.n*dot(dp,s.glove.n);
    if(s.normalFloor.normal>0&&!s.normalFloor.sliding)dp.xz=0;
    float fraction=min(roomFor(s.physical,dp,s.predicted,s.skin),roomFor(s.physical,dp,s.predicted,s.glove));
    q=s.physical+fraction*dp;
    q.y=max(q.y,floorH(q)+a.radius);
    return q;
}
[numthreads(64,1,1)]
void TextileCandidate(uint i:SV_DispatchThreadID){
    if(i>=fabricH.y)return;
    clearForce(repairSlot(i));
    if(detached(i)){
        textileHit[i].origin=cloth[i].p;
        textileHit[i].physical=cloth[i].p;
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
    s.origin=a.p;
    s.physical=p;
    s.normalSkin=skin;s.normalHand=hand;s.normalFloor=ground;
    // Geometric lift and fold repairs never enter the incident velocity.
    s.incident=contactTravel(a,s,p,skin,hand,ground);
    textileHit[i]=s;
#ifdef LARA_TRACE
    float3 v=clothTree.z?0:s.incident/h;
    traceContact(coupledStep,i,p,v,0,s.skin,s.glove,skin,hand,ground);
#endif
}
// Use the already selected planes for every change of yarn load. Tangent
// pressure is total, so a nonzero pull can break static friction, remove a
// contact or create one. No impulse is sent during these local iterations.
float3 yarnContact(uint i,float3 pull){
    Particle a=cloth[i];
    ClothSupport s=textileHit[i];
    float3 p=s.physical+pull;
    support(p,a.old,s.predicted,0,a.w,s.skin,s.normalSkin);
    support(p,a.old,s.predicted,0,a.w,s.glove,s.normalHand);
    Hit slab=floorHit(p,a.radius);
    recall(slab,s.memory.slab,a.old);
    slab.depth=floorH(p)+a.radius-p.y;
    float3 predicted=p;
    support(p,a.old,predicted,0,a.w,slab,s.normalFloor);
    s.physical=p;
    textileHit[i].physical=p;
    textileHit[i].normalSkin=s.normalSkin;
    textileHit[i].normalHand=s.normalHand;
    textileHit[i].normalFloor=s.normalFloor;
    if(physicalStrain(i))return p;
    return mechanicalPoint(a,s,i);
}
// Accept the motion once, after the very last yarn change. Project against
// the incident displacement in the selected support frame. Corrections may
// dissipate separating motion but cannot become an outward launch impulse.
void acceptCloth(uint i,float3 cleared){
    if(detached(i))return;
    Particle a=cloth[i];
    ClothSupport s=textileHit[i];
    Lambda skin=s.normalSkin,hand=s.normalHand,ground=s.normalFloor;
    // Yarn and the support solve own the physical endpoint. The last
    // clearance is positional only. Feeding it to contactTravel would
    // change the pressure sent to the body as well as the next velocity.
    Hit slab=floorHit(s.physical,a.radius);
    recall(slab,s.memory.slab,a.old);
    float3 travel=contactTravel(a,s,s.physical,skin,hand,ground);
    float3 carrier=0;
    bool sticking=false;
    if(skin.normal>0){carrier=s.skin.move-s.skin.w*loadVector(s.skin,skin);sticking=!skin.sliding;}
    if(hand.normal>0){carrier=s.glove.move-gloveMobility(s.glove,a.w)*loadVector(s.glove,hand);sticking=!hand.sliding;}
    if(ground.normal>0){carrier=0;sticking=!ground.sliding;}
    float3 accepted=projectedTravel(s.incident,travel,carrier);
    if(sticking)accepted=carrier;
    if(cleared.y<=floorH(cleared)+a.radius)accepted.y=max(0.,accepted.y);
    if(!clothTree.z){
        transmit(s.skin,skin,extentH.z,9);
        transmit(s.glove,hand,extentH.z,10);
        s.memory.skin=remember(s.skin,skin,a.old);
        s.memory.hand=remember(s.glove,hand,a.old);
        s.memory.slab=remember(slab,ground,a.old);
        textileHit[i].memory=s.memory;
    }
    a.p=cleared;
    a.v=clothTree.z?0:accepted/extentH.z;
    a.contactInv=clothTree.z?0:(skin.sliding?-skin.normal:skin.normal);
#ifdef LARA_TRACE
    traceContact(yarnStep,i,cleared,clothTree.z?0:travel/extentH.z,cleared-s.physical,s.skin,s.glove,skin,hand,ground);
    traceContact(acceptedStep,i,cleared,a.v,cleared-a.old-a.v*extentH.z,s.skin,s.glove,skin,hand,ground);
#endif
    cloth[i]=a;
}
// One group owns a complete sewn layer, including seams crossing GPU tiles.
// Cache positions in group memory. Only the tail of a large layer spills.
// The two scratch words share the 32 KiB group budget with the cache.
static const uint drawCache=32768/16-1;
groupshared float4 drawn[drawCache];
groupshared uint drawPeak;
groupshared uint drawAgain;
float4 drawPoint(uint i,uint first){
    if(i-first<drawCache)return drawn[i-first];
    Particle p=cloth[i];
    return float4(p.p,p.w);
}
void putDrawPoint(uint i,uint first,float4 q){
    if(i-first<drawCache)drawn[i-first]=q;
    else cloth[i].p=q.xyz;
}
// Project the signed pull onto the current unilateral supports. Release
// stays free and yarnContact still owns the tangential friction law.
float3 yarnDirection(uint i,float3 p,float3 pull){
    ClothSupport s=textileHit[i];
    float3 planes[5];
    uint count=0;
    if(s.normalSkin.normal>0)planes[count++]=s.skin.n;
    if(s.normalHand.normal>0)planes[count++]=s.glove.n;
    if(s.normalFloor.normal>0||p.y<=floorH(p)+cloth[i].radius)planes[count++]=float3(0,1,0);
    if(any(s.lift)&&dot(s.physical-s.origin,s.lift)<=0)planes[count++]=unitH(s.lift,0);
    float3 fold=forceAt(repairSlot(i));
    if(any(fold))planes[count++]=unitH(fold,0);

    float3 q=pull;
    [loop]for(uint a=0;a<count;a++){
        float3 n=planes[a];
        if(dot(q,n)>=0)continue;
        // A violated plane binds. Reproject the original pull on it,
        // then on its intersection with any earlier plane it violates.
        q=cross(n,cross(pull,n))/dot(n,n);
        [loop]for(uint b=0;b<a;b++){
            if(dot(q,planes[b])>=0)continue;
            float3 edge=cross(n,planes[b]);
            float sq=dot(edge,edge);
            if(sq<=0)continue;
            q=edge*(dot(pull,edge)/sq);
            [loop]for(uint c=0;c<b;c++)if(dot(q,planes[c])<0)return 0;
        }
    }
    return q;
}
// The yarn constraint acts on the same contact state as the membrane.
void boundYarn(uint3 id,inout float4 x[3],float3 g,float reach,inout float peak){
    float3 d=(x[1].xyz-x[0].xyz)*g.y+(x[2].xyz-x[0].xyz)*g.z;
    float sq=dot(d,d);
    if(sq<=reach*reach)return;
    float len=sqrt(sq);
    float3 axis=d/len;
    float3 w=float3(x[0].w,x[1].w,x[2].w);
    // Keep the free yarn denominator. Dividing by the remaining mobility
    // can amplify a nearly blocked pull when tangential terms cancel.
    float inv=dot(w,g*g);
    if(inv<=0)return;
    float excess=len-reach;
    [unroll]for(uint k=0;k<3;k++){
        if(g[k]==0)continue;
        uint i=id[k];
        float3 pull=-axis*(excess*g[k]*w[k]/inv);
        float3 dx=yarnDirection(i,x[k].xyz,pull);
        if(!any(dx))continue;
        float3 q=yarnContact(i,dx);
        float3 step=q-x[k].xyz;
        x[k].xyz=q;
        float r=cloth[i].radius;
        peak=max(peak,dot(step,step)/(r*r));
    }
}
// The former commit wrote unconstrained contact positions straight to
// the next frame. Resolve the shared draw inequalities on those candidates
// before accepting them. No additional prediction, time or contact query.
[numthreads(256,1,1)]
void TextileYarn(uint part:SV_GroupID,uint lane:SV_GroupIndex){
    uint first=part?fabricH.z:0,end=part?fabricH.y:fabricH.z;
    for(uint i=first+lane;i<end;i+=256){
        Particle a=cloth[i];
        ClothSupport s=textileHit[i];
        float3 q=a.p;
        if(!detached(i)){
            // Seed the cache in the same space returned by yarnContact.
            // TextileCommit still resolves clearance after both panels finish.
            if(physicalStrain(i))q=s.physical;
            else q=mechanicalPoint(a,s,i);
#ifdef LARA_TRACE
            float3 cleared=physicalStrain(i)?mechanicalPoint(a,s,i):q;
            ClothSample sample=traceH.Load<ClothSample>(sampleOffset(coupledStep,i));
            sample.p=cleared;sample.repair=cleared-s.physical;
            saveY(clearanceStep,i,sample);
#endif
        }
        putDrawPoint(i,first,float4(q,a.w));
    }
    uint header=passH+batches[passH+part],colors=batches[header];
    if(lane==0)drawPeak=0;
    AllMemoryBarrierWithGroupSync();
    float previous=asfloat(0x7f7fffffu);
    // Quantize convergence by the local contact radius. Another traversal
    // must reduce the worst displacement by at least one such unit.
    [loop]for(uint sweep=0;;sweep++){
        float peak=0;
        [loop]for(uint c=0;c<colors;c++){
            uint h=header+1+((sweep&1)?colors-1-c:c);
            uint last=passH+batches[h+1];
            for(uint k=passH+batches[h]+lane;k<last;k+=256){
                uint at=layerH+batches[k];
                Row row=rows[batches[at+3]];
                if(failure[part]>0&&broken(uint(row.v.w)))continue;
                uint3 id=uint3(batches[at],batches[at+1],batches[at+2]);
                float4 x[3];
                [unroll]for(uint j=0;j<3;j++)x[j]=drawPoint(id[j],first);
                float u=row.u.w==0?1:maxAcross(row.ids.w);
                float v=row.u.w==0?1:maxAlong(row.ids.w);
                boundYarn(id,x,row.u.xyz,u,peak);
                boundYarn(id,x,row.v.xyz,v,peak);
                [unroll]for(uint j=0;j<3;j++)putDrawPoint(id[j],first,x[j]);
            }
            AllMemoryBarrierWithGroupSync();
        }
        if(peak>0)InterlockedMax(drawPeak,asuint(peak));
        GroupMemoryBarrierWithGroupSync();
        if(lane==0){
            float worst=ceil(sqrt(asfloat(drawPeak)));
            drawAgain=worst>1&&worst<previous?1u:0u;
            previous=worst;
            drawPeak=0;
        }
        GroupMemoryBarrierWithGroupSync();
        if(!drawAgain)break;
    }
    // Yarn pulls updated s.physical. Both layers must finish before the
    // last relative projection, including contacts across the two groups.
    for(uint i=first+lane;i<end;i+=256)clearForce(repairSlot(i));
}
[numthreads(64,1,1)]
void TextileCommit(uint i:SV_DispatchThreadID){
    if(i>=fabricH.y)return;
    acceptCloth(i,mechanicalPoint(cloth[i],textileHit[i],i));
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
void TextileNormals(uint i:SV_DispatchThreadID){
    if(i>=fabricH.y)return;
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
    uint start=fabricH.x+f.draw*6;
    bool hole=broken(f.draw);
    [unroll]for(uint k=0;k<3;k++){
        uint a=hole?f.ids.x:f.ids[k];
        float3 p=cloth[a].p-positionH.xyz,n=cloth[a].old;
        float3 halfWall=n*cloth[a].radius;
        skinH[start+k].p=p+halfWall;
        skinH[start+k].n=n;
        skinH[start+k+3].p=p-halfWall;
        skinH[start+k+3].n=-n;
    }
    if(hole)InterlockedAdd(eventsH[13],1);
    else InterlockedAdd(eventsH[12],2+2*countbits(f.rim));
}
