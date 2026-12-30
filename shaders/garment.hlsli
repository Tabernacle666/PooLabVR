// One frame prediction. A reverse membrane sweep uses the same XPBD
// multipliers and the contact response at the current trial position.
struct ClothSupport {
    Hit skin,glove;
    float3 predicted,lift,delta;
};
RWStructuredBuffer<ClothSupport> textileHit:register(u12);
RWStructuredBuffer<float4> tensionH:register(u13);
float3 trialPoint(uint i,float3 delta,bool commit);
float3 keepClear(float3 p,float3 target,float3 separation,ClothSupport s,float radius,float3 prior,float3 anchor);
groupshared float4 P[32768/16];
void membrane(Row row,float4 fabric,float limit,uint indices,bool balance){
    if(limit>0&&broken(uint(row.v.w)))return;
    uint3 id=row.ids.xyz;
    float3 w=float3(P[id.x].w,P[id.y].w,P[id.z].w);
    uint face=uint(row.v.w);
    float4 lambda=0;
    if(balance)lambda=tensionH[face];
    float3 x[3],start[3];
    [unroll]for(uint k=0;k<3;k++){
        float3 q=P[id[k]].xyz;
        if(balance)q=trialPoint(batches[indices+id[k]],q,false);
        x[k]=start[k]=q;
    }
    // A separate circumferential tape works only in extension. A folded
    // casing alone has the ordinary fabric tensor in both directions.
    if((row.ids.w&0x80000000u)!=0){
        float3 u=(x[1]-x[0])*row.u.y+(x[2]-x[0])*row.u.z;
        float l=length(u);
        if(l>0&&(l>1||lambda.w<0)){
            float alphaTape=row.u.w/(extentH.z*extentH.z*fabric.x*control.w);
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
    tensionH[face]=lambda;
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
    // Retain near planes out to one material thickness in this same
    // traversal. A negative depth applies no pressure until the gap closes.
    hits.skin.depth=hits.glove.depth=-a.radius;
    float3 lo=min(a.p,x)-2*a.radius,hi=max(a.p,x)+2*a.radius;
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
            if(src.w<3)candidate(hits.skin,triH[idx],src,a.p,a.p,x,a.radius,time,i);
            else candidate(hits.glove,triH[idx],src,a.p,a.p,x,a.radius,time,i);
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
// Eliminate contact from each trial position before evaluating strain.
// Repeated reads have no side effects. Only the accepted point transmits
// a load; the geometric gaps never appear in the velocity difference.
float3 trialPoint(uint i,float3 delta,bool commit){
    Particle a=cloth[i];
    float h=extentH.z;
    float3 motion=h*a.w*forceAt(bases.w+i);
    float3 separation=a.w*forceAt(repairSlot(i));
    if(!commit&&!any(delta)&&!any(motion)&&!any(separation))return a.p;
    ClothSupport s=textileHit[i];
    Lambda skin,hand,ground;
    float3 p=contactPoint(a,s,s.predicted+delta+motion,skin,hand,ground);
    float3 result=keepClear(p,a.p,s.lift,s,a.radius,0,a.p);
    result=keepClear(result,a.p+separation,separation,s,a.radius,s.lift,a.p);
    if(commit){
        float3 travel=contactTravel(a,s,p,skin,hand,ground);
        if(!clothTree.z){
            transmit(s.skin,skin,h,9);
            transmit(s.glove,hand,h,10);
        }
        a.p=result;a.v=clothTree.z?0:travel/h;
        // The last particle word is used for inverse mass only on skin.
        // On cloth it carries the signed skin load for the existing readback.
        a.contactInv=clothTree.z?0:(skin.sliding?-skin.normal:skin.normal);
        cloth[i]=a;
    }
    return result;
}
// These UAV slots are rebound only between hair projection and the cloth
// commit. Positions in node.x become solution increments after assembly.
struct ElasticNode {
    float3 x,r,p,ap;
    float3x3 inv;
    float mass,budget;
    uint begin,end;
};
struct ElasticBlock {float3x3 block;float3 load;};
struct ElasticEdge {float3x3 block;uint neighbour;};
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
        uint k=batches[indices+i];
        float3 delta=P[i].xyz;
        elasticNode[k].x=trialPoint(k,delta,false);
        textileHit[k].delta=delta;
    }
}
// One Gauss-Newton correction of the *remaining* XPBD membrane equations.
// Eliminating the multiplier increments gives
//   (M + J' K J) dx = -J' (K C + lambda),   K = h^2 area D.
// The material frame and contact-supported positions are frozen for this
// linear solve. No prediction, collision query or surface impulse inside CG.
[numthreads(64,1,1)]
void TextileTangent(uint f:SV_DispatchThreadID){
    if(f>=clothTree.y)return;
    uint at=layerH+4*f;
    uint3 id=uint3(batches[at],batches[at+1],batches[at+2]);
    Row row=rows[batches[at+3]];
    // Rigid triangles are already condensed into a shared displacement.
    if(row.u.w==0||broken(f)){
        [unroll]for(uint j=0;j<3;j++)elasticBlock[3*f+j]=(ElasticBlock)0;
        return;
    }
    float3 a=elasticNode[id.x].x,b=elasticNode[id.y].x-a,c=elasticNode[id.z].x-a;
    float3 u=b*row.u.y+c*row.u.z,v=b*row.v.y+c*row.v.z;
    float lu=length(u),lv=length(v);
    float3 du=unitH(u,0),dv=unitH(v,0);
    float4 D=id.x>=fabricH.z?bottomTensor:tensor;
    float4 lambda=tensionH[f];
    float h2A=extentH.z*extentH.z/row.u.w;
    // The tape adds tensile stiffness only on the active extension branch.
    // Convert the predictor's multipliers from its original material basis.
    float k=D.x;
    if((row.ids.w&0x80000000u)&&lu>1)k+=D.x*control.w;
    float3 stress=h2A*float3(k*(lu-1)+D.y*(lv-1),
                               D.y*(lu-1)+D.z*(lv-1),D.w*dot(u,v));
    stress+=float3(lambda.x+lambda.w,lambda.y+(D.y/D.x)*lambda.x,lambda.z);
    float mix=D.y/k;
    float3 scale=sqrt(h2A*float3(k,D.z-mix*D.y,D.w));
    float3 load=float3(stress.x,stress.y-mix*stress.x,stress.z)/scale;
    float3x3 g[3];
    [unroll]for(uint j=1;j<3;j++){
        float3 U=row.u[j]*du,V=row.v[j]*dv;
        g[j]=float3x3(scale.x*(U+mix*V),scale.y*V,scale.z*(row.u[j]*v+row.v[j]*u));
    }
    g[0]=-g[1]-g[2];
    // Store each off-diagonal block once. Split the load antisymmetrically
    // so that even a condensed triangle exerts no net translation.
    [unroll]for(uint i=0;i<3;i++){
        uint j=(i+1)%3;
        ElasticBlock edge;
        edge.block=mul(transpose(g[i]),g[j]);
        edge.load=mul(load,g[j]-g[i])/3;
        elasticBlock[3*f+i]=edge;
    }
}
float3x3 inverseBlock(float3x3 d,float mass){
    // Block Jacobi via Cholesky. Every Schur pivot retains the mass term.
    float x=rsqrt(max(mass,d[0][0]));
    float a=d[1][0]*x,b=d[2][0]*x;
    float y=rsqrt(max(mass,d[1][1]-a*a));
    float c=(d[2][1]-a*b)*y;
    float z=rsqrt(max(mass,d[2][2]-b*b-c*c));
    float3x3 invL=float3x3(x,0,0, -a*x*y,y,0, (c*a*y-b)*x*z,-c*y*z,z);
    return mul(transpose(invL),invL);
}
[numthreads(64,1,1)]
void TextileAssemble(uint i:SV_DispatchThreadID){
    if(i>=passH)return;
    uint at=layerH+4*i;
    uint edges=batches[at+1],end=batches[at+2];
    ElasticNode node=(ElasticNode)0;
    for(uint m=batches[at];m<edges;m++){
        Particle a=cloth[batches[m]];
        node.mass+=1/a.w;
        node.budget+=a.radius*a.radius/a.w;
    }
    node.begin=node.end=batches[at+3];
    float3x3 diagonal=0;
    for(uint j=edges;j<end;){
        ElasticEdge edge;
        edge.neighbour=batches[j++];
        edge.block=0;
        uint count=batches[j++];
        for(uint k=0;k<count;k++){
            uint tag=batches[j++];
            ElasticBlock pair=elasticBlock[tag&0x7fffffffu];
            if(tag&0x80000000u){
                edge.block+=transpose(pair.block);
                node.r-=pair.load;
            }else{
                edge.block+=pair.block;
                node.r+=pair.load;
            }
        }
        diagonal-=edge.block;
        elasticEdge[node.end++]=edge;
    }
    diagonal+=float3x3(node.mass,0,0,0,node.mass,0,0,0,node.mass);
    node.inv=inverseBlock(diagonal,node.mass);
    node.p=mul(node.inv,node.r);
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
    return elasticNode[i].p;
}
[numthreads(256,1,1)]
void TextileEquilibrium(uint group:SV_GroupID,uint lane:SV_GroupIndex){
    uint first=batches[passH+group],end=batches[passH+group+1];
    float4 local=0;
    for(uint i=first+lane;i<end;i+=256){
        ElasticNode n=elasticNode[i];
        local+=float4(dot(n.r,n.p),n.budget,n.mass,0);
        if(i-first<2048)cgDirection[i-first]=n.p;
    }
    float4 totals=pieceSum(local,lane);
    float rz=totals.x;
    // Residual work in mass * metres^2, compared with the existing shell
    // resolution and FP32 precision. The algebraic dimension bounds CG.
    float tolerance=max(totals.y,rz*1.192092896e-7);
    float3 drift=0;
    [loop]for(uint it=0;it<3*(end-first)&&rz>tolerance;it++){
        float4 product=0;
        for(uint k=first+lane;k<end;k+=256){
            ElasticNode n=elasticNode[k];
            float3 d=n.p,ap=n.mass*d;
            for(uint e=n.begin;e<n.end;e++){
                ElasticEdge edge=elasticEdge[e];
                ap+=mul(edge.block,directionAt(edge.neighbour,first)-d);
            }
            elasticNode[k].ap=ap;
            product+=float4(dot(d,ap),n.mass*d);
        }
        float4 denom=pieceSum(product,lane);
        if(!(denom.x>0))break;
        float alpha=rz/denom.x;
        drift+=denom.yzw*(alpha/totals.z);
        float next=0;
        for(uint j=first+lane;j<end;j+=256){
            ElasticNode n=elasticNode[j];
            float3 r=n.r-alpha*n.ap;
            elasticNode[j].x=n.x+alpha*n.p;
            elasticNode[j].r=r;
            next+=dot(r,mul(n.inv,r));
        }
        next=pieceSum(float4(next,0,0,0),lane).x;
        if(!(next>tolerance))break;
        float beta=next/rz;
        rz=next;
        for(uint v=first+lane;v<end;v+=256){
            ElasticNode n=elasticNode[v];
            float3 p=mul(n.inv,n.r)+beta*n.p;
            elasticNode[v].p=p;
            if(v-first<2048)cgDirection[v-first]=p;
        }
        AllMemoryBarrierWithGroupSync();
    }
    // Finite PCG convergence must not let internal forces propel the piece.
    if(totals.x>tolerance)for(uint v=first+lane;v<end;v+=256){
        uint at=layerH+4*v;
        float3 dx=elasticNode[v].x-drift;
        for(uint j=batches[at];j<batches[at+1];j++)textileHit[batches[j]].delta+=dx;
    }
}
[numthreads(64,1,1)]
void TextileCommit(uint i:SV_DispatchThreadID){
    if(i>=fabricH.y||detached(i))return;
    trialPoint(i,textileHit[i].delta,true);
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
