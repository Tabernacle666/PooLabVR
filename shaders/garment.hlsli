// One frame prediction. A reverse membrane sweep uses the same XPBD
// multipliers and the contact response at the current trial position.
struct ClothSupport {
    Hit skin,glove;
    float3 predicted,lift,delta;
    float3 incoming;
    float pressure;
    uint active,node;
};
RWStructuredBuffer<ClothSupport> textileHit:register(u12);
struct MembraneState {float4 lambda;float3 b,c;};
RWStructuredBuffer<MembraneState> tensionH:register(u13);
float3 trialPoint(uint i,float3 delta,bool classify,out uint active);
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
        uint ignored;
        if(balance)q=trialPoint(batches[indices+id[k]],q,false,ignored);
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
[numthreads(256,1,1)]
void Textile(uint group:SV_GroupID,uint j:SV_GroupIndex){
    uint header=6*(layerH+group);
    uint begin=batches[header],middle=batches[header+1],end=batches[header+2];
    uint indices=batches[header+3],n=batches[header+4],part=batches[header+5];
    if(restingCloth(part)){
        if(!layerH)for(uint k=j;k<n;k+=256){
            uint id=batches[indices+k];
            Particle a=cloth[id];
            workH[id]=a.p+extentH.z*a.v;
        }
        return;
    }
    float4 fabric=part?bottomTensor:tensor;
    float limit=failure[part];
    float h=extentH.z;
    for(uint i=j;i<n;i+=256){
        Particle a=cloth[batches[indices+i]];
        // Gravity acts once, in the interior dispatch. The seam dispatch
        // resumes the same frame from the corrected velocity.
        P[i]=float4(a.p+h*(a.v-float3(0,layerH?0:physicsH.y*h,0)),a.w);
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
        if(!layerH)textileHit[k].incoming=cloth[k].v;
        cloth[k].v=(P[i].xyz-cloth[k].p)/h;
        workH[k]=P[i].xyz; // Snapshot before any corner receives a contact impulse.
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
    // Keep the inertial trajectory inside the same BVH query as the
    // elastic prediction. Tension can reverse a lift before the final
    // draw. Separated planes exert no pressure until their gap closes.
    float dt=extentH.z;
    float3 free=x;
    if(!restingCloth(uint(i>=fabricH.z)))
        free=a.p+dt*(textileHit[i].incoming-float3(0,physicsH.y*dt,0));
    float3 lo=min(a.p,min(free,x))-2*a.radius,hi=max(a.p,max(free,x))+2*a.radius;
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
    // A panel candidate can support an unloaded corner when its finite
    // face also covers the corner. Reuse it, without another traversal.
    hits.skin.depth=hits.glove.depth=-length(max(hi,patchHi)-min(lo,patchLo));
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
        if(pointHit||(panelHit&&src.w<3&&hits.skin.depth<0)){
            float2 time=clothTree.z?float2(1,1):float2(0,1);
            if(src.w<3)candidate(hits.skin,triH[idx],src,a.p,a.p,x,a.radius,time,i,!pointHit);
            else candidate(hits.glove,triH[idx],src,a.p,a.p,x,a.radius,time,i,false);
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
    support(p,a.old,p,0,a.w,slab,ground);
    return p;
}
float3 contactTravel(Particle a,ClothSupport s,float3 p,inout Lambda skin,inout Lambda hand,inout Lambda ground){
    float3 travel=p-a.old;
    inelastic(travel,s.skin,a.w,skin);inelastic(travel,s.glove,a.w,hand);
    inelastic(travel,floorHit(p,a.radius),a.w,ground);
    return travel;
}
// Compare with the accepted contact, not a multiplier from a rejected
// draw. A persistent gap remains a gap. Loss of support always wakes.
bool changedContact(float prior,float depth,float radius){
    if(prior<0)return depth>0&&depth-prior>radius;
    return depth< -radius||abs(depth-prior)>radius;
}
bool trackSupport(Hit prior,Hit now,float3 step,float radius,inout float3 drift){
    if(!any(prior.n))return now.depth>radius;
    if(!any(now.n))return prior.depth>=0;
    if(max(prior.depth,now.depth)<0)return false;
    drift+=now.move-step;
    return changedContact(prior.depth,now.depth,radius)||dot(drift,drift)>radius*radius;
}
[numthreads(64,1,1)]
void TextileContact(uint i:SV_DispatchThreadID){
    if(i>=fabricH.y)return;
    Particle a=cloth[i];
    ClothSupport s=(ClothSupport)0;
    s.predicted=a.p;
    if(detached(i)){textileHit[i]=s;cloth[i].v=0;return;}
    float h=extentH.z;
    float3 x=a.p+h*a.v;
    Contacts hits=(Contacts)0;
    clothContacts(i,a,x,hits);
    // Relative rest transports the whole piece. Observe the same contact
    // search, including a removed support or a new touch. Accumulate slow
    // relative motion instead of discarding sub-radius movement each frame.
    if(restingCloth(uint(i>=fabricH.z))){
        ClothSupport held=textileHit[i];
        float3 step=h*a.v;
        float depth=floorH(x)+a.radius-x.y;
        bool moved=changedContact(held.pressure,depth,a.radius);
        moved=trackSupport(held.skin,hits.skin,step,a.radius,held.delta)||moved;
        moved=trackSupport(held.glove,hits.glove,step,a.radius,held.predicted)||moved;
        if(moved)held.active|=256u;
        textileHit[i]=held;
        cloth[i].p=x;
        return;
    }
    s.incoming=textileHit[i].incoming;
    s.predicted=x;s.skin=hits.skin;s.glove=hits.glove;
    textileHit[i]=s;
    Lambda skin,hand,ground;
    float3 p=contactPoint(a,s,x,skin,hand,ground);
    float3 travel=contactTravel(a,s,p,skin,hand,ground);
    // Provisional geometry and physical motion for the swept mesh. The
    // final solve below is the only one allowed to transmit to the body.
    a.v=clothTree.z?0:travel/h;
    a.p=p;cloth[i]=a;
}
// Project a skin edge onto the cloth face. Intersect its parameter
// interval with the three barycentric half-spaces. The gap, including
// the interpolated material thickness, is linear on the clipped interval.
float edgeGap(float4 a,float4 b,float3 p,float3 q,float3 lower,float3 upper){
    // A long edge may project onto a steep fold from metres away. Only
    // the finite portion inside this panel's contact box can support it.
    if(any(min(p,q)>upper)||any(max(p,q)<lower))return 0;
    float lo=0,hi=1;
    [unroll]for(uint j=0;j<3;j++){
        float d=q[j]-p[j];
        if(d!=0){
            float x=(lower[j]-p[j])/d,y=(upper[j]-p[j])/d;
            lo=max(lo,min(x,y));
            hi=min(hi,max(x,y));
        }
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
        float gap=max(edgeGap(A,B,u,v,lo,hi),max(edgeGap(B,C,v,w,lo,hi),edgeGap(C,A,w,u,lo,hi)));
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
    if(restingCloth(uint(i>=fabricH.z))){
        float3 shift=dp-textileHit[i].lift;
        if(dot(shift,shift)>a.radius*a.radius)textileHit[i].active|=256u;
        return;
    }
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
    // Stationary folds have no relative sweep. The two separate garments
    // can still meet when they are carried at different velocities.
    if(restingCloth(0)&&restingCloth(1)&&fabricH.z<fabricH.y&&all(cloth[0].v==cloth[fabricH.z].v)){
        guideHit[pairIndex(i)].depth=0;
        return;
    }
    if(!detached(i)){
        Particle a=cloth[i];
        queryH(hits,true,a.old,a.old,a.p,a.radius,float2(0,1),i,0);
    }
    if(hits.fabric.depth>0&&restingCloth(uint(i>=fabricH.z))&&
        uint(i>=fabricH.z)==uint(hits.fabric.ids.x-bases.w>=fabricH.z))hits.fabric.depth=0;
    if(hits.fabric.depth>0){
        InterlockedAdd(reaction[degreeIndex(i)],1);
        countFabric(hits.fabric);
        guideHit[pairIndex(i)]=hits.fabric;
    }else guideHit[pairIndex(i)].depth=0;
}
[numthreads(64,1,1)]
void TextileResolve(uint i:SV_DispatchThreadID){
    if(i>=fabricH.y)return;
    Hit hit=guideHit[pairIndex(i)];
    if(hit.depth<=0)return;
    fabricMotion(hit);
    float inv=splitInverse(i);
    if(inv+hit.w<=0)return;
    float pressure=hit.depth/(inv+hit.w);
    float dt=extentH.z;
    Lambda impact=fabricImpact(dt*cloth[i].v,0,inv,hit,pressure);
    if(impact.normal>0){
        uint part=uint(i>=fabricH.z),other=uint(hit.ids.x-bases.w>=fabricH.z);
        if(part!=other){
            InterlockedOr(reaction[drivenIndex(part)],1u);
            InterlockedOr(reaction[drivenIndex(other)],1u);
        }
        transmit(hit,impact,dt,11);
        addForce(bases.w+i,loadVector(hit,impact)/dt);
    }
    // Record the normal clearance as a target relative to the frozen
    // position. The impulse may already have supplied all of this travel.
    float3 separation=pressure*hit.n;
    addForce(repairSlot(i),separation);
    [unroll]for(uint j=0;j<3;j++)
        if(hit.bary[j]>0)addForce(repairSlot(hit.ids[j]-bases.w),-hit.bary[j]*separation);
}
// Limit a geometric separation to the room still available on each
// support plane. A compliant support keeps its already accepted depth.
float roomFor(float3 p,float3 dx,float3 predicted,Hit hit){
    float inward=-dot(dx,hit.n);
    if(inward<=0)return 1;
    return saturate((dot(p-predicted,hit.n)-hit.depth)/inward);
}
float3 keepClear(float3 p,float3 target,float3 separation,ClothSupport s,float radius,float3 prior,float3 anchor){
    float d=dot(separation,separation);
    if(d<=0)return p;
    float gap=dot(target-p,separation);
    if(gap<=0)return p;
    float3 step=separation*(gap/d);
    float fraction=min(roomFor(p,step,s.predicted,s.skin),roomFor(p,step,s.predicted,s.glove));
    float inward=-dot(step,prior);
    if(inward>0)fraction=min(fraction,saturate(dot(p-anchor,prior)/inward));
    if(step.y<0)fraction=min(fraction,saturate((p.y-floorH(p)-radius)/(-step.y)));
    return p+fraction*step;
}
// Evaluate the same prediction with the already detected contacts. A geometric
// repair limits the available motion but never supplies a launch velocity.
float3 supportedPoint(Particle a,ClothSupport s,float3 separation,float3 p,out uint active){
    float3 q=keepClear(p,a.p,s.lift,s,a.radius,0,a.p);
    active=any(q!=p)?64u:0u;
    float3 result=keepClear(q,a.p+separation,separation,s,a.radius,s.lift,a.p);
    if(any(result!=q))active|=128u;
    return result;
}
uint supportMode(Lambda l){return l.normal>0?(l.sliding?1u:2u):0u;}
float3 trialPoint(uint i,float3 delta,bool classify,out uint active){
    Particle a=cloth[i];
    float3 motion=extentH.z*a.w*forceAt(bases.w+i);
    float3 separation=a.w*forceAt(repairSlot(i));
    active=0;
    if(!classify&&!any(delta)&&!any(motion)&&!any(separation))return a.p;
    ClothSupport s=textileHit[i];
    Lambda skin,hand,ground;
    float3 p=contactPoint(a,s,s.predicted+delta+motion,skin,hand,ground);
    float3 q=supportedPoint(a,s,separation,p,active);
    active|=supportMode(skin)|(supportMode(hand)<<2)|(supportMode(ground)<<4);
    return q;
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
    if(restingCloth(part))return;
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
        uint k=batches[indices+i];
        float3 delta=P[i].xyz;
        uint active;
        elasticNode[k].x=trialPoint(k,delta,true,active);
        textileHit[k].active=active;
        textileHit[k].delta=delta;
    }
}
// Incremental potential of this frame. Use the actual membrane impulse
// already applied, including the directions at which the XPBD modes acted.
// Reconstructing it from multipliers in a rotated frame invents a force.
[numthreads(64,1,1)]
void TextileTangent(uint f:SV_DispatchThreadID){
    if(f>=clothTree.y)return;
    uint at=layerH+4*f;
    if(restingCloth(uint(batches[at]>=fabricH.z)))return;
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
    if(restingCloth(uint(batches[batches[at]]>=fabricH.z)))return;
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
    if(restingCloth(uint(batches[batches[layerH+4*first]]>=fabricH.z)))return;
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
    frictionDisk(L,slip-massInv*tangent,0,massInv+h.w);
    p+=inv*(L.normal-old)*h.n+massInv*(L.tangent-tangent);
}
// Recover the unilateral pressure with the diagonal metric of the
// global solve. A support can unload or reach its friction cone. Only this
// accepted state can exchange momentum with skin and update velocity.
void contactCandidate(uint i){
    if(detached(i))return;
    Particle a=cloth[i];
    ClothSupport s=textileHit[i];
    ElasticNode n=elasticNode[s.node];
    float h=extentH.z,inv=1/n.diagonal;
    float3 motion=h*a.w*forceAt(bases.w+i);
    float3 separation=a.w*forceAt(repairSlot(i));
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
    float3 move=p-base;
    // Geometric reaction blocks inward increments without becoming velocity.
    if(s.active&64){
        float3 axis=unitH(s.lift,0);
        move-=min(0.,dot(move,axis))*axis;
    }
    if(s.active&128){
        float3 axis=unitH(separation,0);
        move-=min(0.,dot(move,axis))*axis;
    }
    p=base+move;
    coupledSupport(p,a.old,s.predicted,inv,a.w,s.skin,skin);
    Hit glove=s.glove;
    if((glove.part==3&&control.x>0)||(glove.part==4&&control.y>0)){
        // Trigger compliance belongs to the physical particle. Keep it when
        // switching from its bare inverse mass to the coupled diagonal.
        glove.w=gloveMobility(glove,a.w);
        glove.part=0;
        coupledSupport(p,a.old,s.predicted,inv,a.w,glove,hand);
    }
    Hit slab=(Hit)0;
    slab.n=float3(0,1,0);
    slab.depth=floorH(p)+a.radius-p.y;
    coupledSupport(p,a.old,p,inv,a.w,slab,ground);
    uint ignored;
    float3 result=supportedPoint(a,s,separation,p,ignored);
    // Keep the final support planes for the simultaneous draw bounds.
    // All neighbours read these after the group barrier.
    textileHit[i].active=(s.active&192u)|ignored|supportMode(skin)|(supportMode(hand)<<2)|(supportMode(ground)<<4);
    // The trial and PCG offset have now been consumed. Keep only the
    // resulting support motion and reaction for the piece-wide work test.
    textileHit[i].skin.depth+=dot(s.predicted-a.old,s.skin.n);
    textileHit[i].glove.depth+=dot(s.predicted-a.old,s.glove.n);
    textileHit[i].predicted=skin.normal*s.skin.move+hand.normal*s.glove.move;
    textileHit[i].pressure=skin.normal+hand.normal+ground.normal;
    textileHit[i].delta=skin.normal*s.skin.n+hand.normal*s.glove.n+ground.normal*slab.n;
    float3 travel=contactTravel(a,s,p,skin,hand,ground);
    if(!clothTree.z){
        transmit(s.skin,skin,h,9);
        transmit(s.glove,hand,h,10);
    }
    a.p=result;a.v=clothTree.z?0:travel/h;
    a.contactInv=clothTree.z?0:(skin.sliding?-skin.normal:skin.normal);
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
// A loaded contact can release or slide along its plane. Keep the force
// normal to a support out of the available sliding displacement.
float3 limitStep(float3 step,float gap,float3 n){
    return step-min(0.,dot(step,n)+max(0.,gap))*n;
}
float3 freePull(uint i,float3 p,float3 pull){
    uint flags=textileHit[i].active;
    if(flags&64){
        float3 n=unitH(textileHit[i].lift,0);
        pull-=min(0.,dot(pull,n))*n;
    }
    if(flags&128){
        float3 n=unitH(forceAt(repairSlot(i)),0);
        pull-=min(0.,dot(pull,n))*n;
    }
    // An unloaded contact still has a finite clearance. The draw bounds
    // may use that clearance but may not cross the support on a late sweep.
    float3 from=p-cloth[i].old;
    Hit skin=textileHit[i].skin,glove=textileHit[i].glove;
    if(any(skin.n))pull=limitStep(pull,dot(from,skin.n)-skin.depth,skin.n);
    if(any(glove.n))pull=limitStep(pull,dot(from,glove.n)-glove.depth,glove.n);
    return limitStep(pull,p.y-floorH(p)-cloth[i].radius,float3(0,1,0));
}
// Unilateral strain projection in the paper axes. Momentum comes only
// from removing outward relative velocity, never from overlap repair.
void boundYarn(uint3 id,inout float4 x[3],float3 g,float reach,inout float peak){
    float3 d=(x[1].xyz-x[0].xyz)*g.y+(x[2].xyz-x[0].xyz)*g.z;
    float sq=dot(d,d);
    if(sq<=reach*reach)return;
    float len=sqrt(sq);
    float3 axis=d/len;
    float3 w=float3(x[0].w,x[1].w,x[2].w);
    float inv=dot(w,g*g);
    if(inv<=0)return;
    float excess=len-reach;
    float3 rate=(cloth[id.y].v-cloth[id.x].v)*g.y+(cloth[id.z].v-cloth[id.x].v)*g.z;
    float speed=clamp(dot(rate,axis),0.,excess/extentH.z);
    [unroll]for(uint k=0;k<3;k++){
        if(g[k]==0)continue;
        uint i=id[k];
        float3 step=freePull(i,x[k].xyz,-g[k]*axis*(w[k]*excess/inv));
        x[k].xyz+=step;
        // A clipped positional pull is not an impulse. Use the original
        // mass-weighted gradient so the three impulses sum to zero and
        // remove only outward relative speed.
        if(speed>0)cloth[i].v-=axis*(g[k]*w[k]*speed/inv);
        float r=cloth[i].radius;
        peak=max(peak,dot(step,step)/(r*r));
    }
}
// The draw cache is free after the final positions have been published.
float4 layerSum(float4 value,uint lane){
    drawn[lane]=value;
    GroupMemoryBarrierWithGroupSync();
    [unroll]for(uint stride=128;stride;stride>>=1){
        if(lane<stride)drawn[lane]+=drawn[lane+stride];
        GroupMemoryBarrierWithGroupSync();
    }
    float4 total=drawn[0];
    GroupMemoryBarrierWithGroupSync();
    return total;
}
float membraneEnergy(Row row,float4 D,float3 b,float3 c){
    float3 u=b*row.u.y+c*row.u.z,v=b*row.v.y+c*row.v.z;
    float x=length(u)-1,y=length(v)-1,z=dot(u,v);
    float tape=max(x,0.);
    return .5*(D.x*x*x+2*D.y*x*y+D.z*y*y+D.w*z*z+tapeStiffness(row.ids.w)*tape*tape)/row.u.w;
}
float hingeEnergy(Row row,float3 e,float3 p,float3 q){
    float3 u=cross(e,p),v=cross(q,e);
    if(!any(u)||!any(v))return 0;
    float d=atan2(dot(normalize(e),cross(u,v)),dot(u,v))-row.u.x;
    d=atan2(sin(d),cos(d));
    return .5*d*d/row.u.y;
}
// Only called at a supported turning point. Measure stored energy on
// the *final* drawing, including the tape, the seams and both fold sides.
float strainChange(uint part,uint header,uint colors,uint lane){
    float4 D=part?bottomTensor:tensor;
    float change=0;
    uint end=passH+batches[header+1+colors];
    for(uint k=passH+batches[header+1]+lane;k<end;k+=256){
        uint at=layerH+batches[k];
        Row row=rows[batches[at+3]];
        if(row.u.w<=0||broken(uint(row.v.w)))continue;
        Particle a=cloth[batches[at]],b=cloth[batches[at+1]],c=cloth[batches[at+2]];
        change+=membraneEnergy(row,D,b.p-a.p,c.p-a.p)-membraneEnergy(row,D,b.old-a.old,c.old-a.old);
    }
    uint last=passH+batches[passH+3+part];
    for(uint j=passH+batches[passH+2+part]+2*lane;j<last;j+=512){
        Row hinge=rows[batches[j]];
        if(hinge.u.y<=0||broken(uint(hinge.v.x))||broken(uint(hinge.v.y)))continue;
        uint offset=batches[j+1];
        Particle a=cloth[batches[offset+hinge.ids.x]],b=cloth[batches[offset+hinge.ids.y]];
        Particle c=cloth[batches[offset+hinge.ids.z]],d=cloth[batches[offset+hinge.ids.w]];
        change+=hingeEnergy(hinge,b.p-a.p,c.p-a.p,d.p-a.p)-hingeEnergy(hinge,b.old-a.old,c.old-a.old,d.old-a.old);
    }
    return layerSum(float4(change,0,0,0),lane).x;
}
// The former commit wrote unconstrained contact positions straight to
// the next frame. Resolve the shared draw inequalities on those candidates
// before accepting them. No additional prediction, time or contact query.
[numthreads(256,1,1)]
void TextileCommit(uint part:SV_GroupID,uint lane:SV_GroupIndex){
    uint first=part?fabricH.z:0,end=part?fabricH.y:fabricH.z;
    if(end<=first)return;
    if(restingCloth(part)){
        if(!lane)drawAgain=reaction[drivenIndex(part)];
        GroupMemoryBarrierWithGroupSync();
        for(uint i=first+lane;i<end;i+=256){
            if(textileHit[i].active&256u)InterlockedOr(drawAgain,1u);
            cloth[i].v+=cloth[i].w*forceAt(bases.w+i);
        }
        GroupMemoryBarrierWithGroupSync();
        if(!lane){
            if(drawAgain)reaction[restIndex(part)]=0;
            else eventsH[16+part]=1;
        }
        return;
    }
    for(uint i=first+lane;i<end;i+=256){
        contactCandidate(i);
        Particle a=cloth[i];
        putDrawPoint(i,first,float4(a.p,a.w));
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
    for(uint i=first+lane;i<min(end,first+drawCache);i+=256)cloth[i].p=drawn[i-first].xyz;
    AllMemoryBarrierWithGroupSync();
    if(clothTree.z)return;
    // Work in the frame carried by the loaded contacts. Reactions between
    // folds never count as external supports or supply a transport speed.
    float4 transport=0,normalMass=0;
    for(uint i=first+lane;i<end;i+=256){
        ClothSupport s=textileHit[i];
        transport+=float4(s.predicted,s.pressure);
        normalMass+=float4(s.delta,1/cloth[i].w);
    }
    float4 frame=layerSum(transport,lane);
    float4 load=layerSum(normalMass,lane);
    if(frame.w<=0||load.y<=0||load.x*load.x+load.z*load.z>clothFriction*clothFriction*load.y*load.y)return;
    float dt=extentH.z;
    float3 carry=frame.xyz/frame.w;
    float3 speed=carry/dt;
    float4 energy=0,drift=0;
    for(uint i=first+lane;i<end;i+=256){
        Particle a=cloth[i];
        ClothSupport s=textileHit[i];
        float3 before=s.incoming-speed,after=a.v-speed,dx=a.p-a.old-carry;
        float mass=1/a.w;
        energy+=mass*float4(.5*dot(before,before),.5*dot(after,after),physicsH.y*dx.y,physicsH.y*a.radius);
        float3 ds=s.skin.move-carry,dg=s.glove.move-carry;
        bool driven=((s.active&3)&&dot(ds,ds)>a.radius*a.radius)||
                    ((s.active&12)&&dot(dg,dg)>a.radius*a.radius)||
                    ((s.active&48)&&dot(carry,carry)>a.radius*a.radius);
        drift+=float4(mass*dx,driven?1:0);
    }
    float4 bulk=layerSum(drift,lane);
    // A fall, a pull or an actual slide must finish before comparing with
    // sticking. A freely falling body travels g*h^2 from rest in this step.
    float impulse=load.w*physicsH.y*dt*dt;
    if(bulk.w>0||dot(bulk.xyz,bulk.xyz)>impulse*impulse||reaction[drivenIndex(part)])return;
    float4 E=layerSum(energy,lane);
    float release=-E.z-strainChange(part,header,colors,lane);
    float available=max(0.,E.x+release);
    // The resolution of a contact is its radius. Compare actual energies
    // to the work of lifting this material through that distance.
    bool settle=E.x<=E.w&&available<=E.w;
    float scale=E.y>available?sqrt(available/E.y):1;
    if(!settle&&scale==1)return;
    for(uint i=first+lane;i<end;i+=256){
        Particle a=cloth[i];
        if(settle){
            a.p=a.old+carry;
            a.v=speed;
            textileHit[i].skin.depth-=dot(carry,textileHit[i].skin.n);
            textileHit[i].glove.depth-=dot(carry,textileHit[i].glove.n);
            textileHit[i].pressure=floorH(a.p)+a.radius-a.p.y;
            textileHit[i].delta=0;
            textileHit[i].predicted=0;
        }else a.v=speed+scale*(a.v-speed);
        cloth[i]=a;
    }
    if(!lane&&settle){
        reaction[restIndex(part)]=1;
        eventsH[16+part]=1;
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
