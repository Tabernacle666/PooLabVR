float tapeArea(Row r){return rcp(r.u.w*float(r.ids.w&3u));}
float tapeStiffness(uint tag){
    // The area in row.u.w includes the plies. A casing has just one tape.
    return (tag&0x80000000u)?control.w/float(tag&3u):0;
}
uint tapeHeader(uint group){return batches[loopTableH+2+group];}
uint tapeElement(uint face){return batches[loopTableH+1]+4*face;}
float3 alongTape(float3 a,float3 b,float3 c,Row r){
    return (b-a)*r.u.y+(c-a)*r.u.z;
}
#ifdef OASIS_TEXTILE_PREDICT
groupshared float4 P[32768/16];
void membrane(Row row,float4 fabric,float limit){
    if(limit>0&&broken(uint(row.v.w)))return;
    uint3 id=row.ids.xyz;
    float3 w=float3(P[id.x].w,P[id.y].w,P[id.z].w);
    float3 x[3];
    [unroll]for(uint k=0;k<3;k++)x[k]=P[id[k]].xyz;
    // Restore the XPD2 local extension constraint on every tape face.
    // XPD4 supplies K in N/m and the face area includes the casing plies.
    if((row.ids.w&0x80000000u)!=0){
        float3 u=alongTape(x[0],x[1],x[2],row);
        float l=length(u);
        if(l>1){
            float alphaTape=row.u.w/(clothStep()*clothStep()*tapeStiffness(row.ids.w));
            float dl=(1-l)/(dot(w,row.u.xyz*row.u.xyz)+alphaTape);
            [unroll]for(uint q=0;q<3;q++)x[q]+=w[q]*row.u[q]*dl*(u/l);
        }
    }
    float mix=fabric.y/fabric.x;
    float3 alpha=(row.u.w/(clothStep()*clothStep()))/float3(fabric.x,fabric.z-mix*fabric.y,fabric.w);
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
            float dl=-error/denom;
            [unroll]for(uint j=0;j<3;j++)x[j]+=w[j]*g[j]*dl;
        }
    }
    [unroll]for(uint j=0;j<3;j++)P[id[j]].xyz=x[j];
}
#include "garment_fold.hlsli"
[numthreads(256,1,1)]
void Textile(uint group:SV_GroupID,uint j:SV_GroupIndex){
    uint header=6*(layerH+group);
    uint begin=batches[header],middle=batches[header+1],end=batches[header+2];
    uint indices=batches[header+3],n=batches[header+4],part=batches[header+5];
    float4 fabric=part?bottomTensor:tensor;
    float limit=failure[part];
    for(uint i=j;i<n;i+=256){
        uint k=batches[indices+i];
        P[i]=float4(workH[k],cloth[k].w);
    }
    GroupMemoryBarrierWithGroupSync();
    [loop]for(uint c=begin;c<middle;c++){
        for(uint r=batches[c]+j;r<batches[c+1];r+=256)membrane(rows[r],fabric,limit);
        GroupMemoryBarrierWithGroupSync();
    }
    [loop]for(uint colour=middle;colour<end;colour++){
        for(uint t=batches[colour]+j;t<batches[colour+1];t+=256)fold(rows[t],limit);
        GroupMemoryBarrierWithGroupSync();
    }
    for(uint i=j;i<n;i+=256){
        uint k=batches[indices+i];
        workH[k]=P[i].xyz;
    }
}
#endif // OASIS_TEXTILE_PREDICT
bool detached(uint i){
    if(failure[uint(i>=fabricH.z)]<=0)return false;
    [loop]for(uint k=adjacency[i];k<adjacency[i+1];k+=3)
        if(!broken(adjacency[k+2]))return false;
    return true;
}
// The swept body BVH is built once for the frame. Each vertex keeps
// its own leaf list until its query leaves the recorded box. All entries
// are tested at the current time, including triangles of a moving glove.
RWStructuredBuffer<uint> patchH:register(u11);
static const uint patchHeader=7;
void pointCandidate(inout Contacts hits,uint leaf,uint i,Particle a,float3 x,float2 time){
    uint4 src=sourceH[leaf];
    if(src.w==1&&i>=fabricH.z){
        // A passing hand contacts the outside of trousers. Do not let
        // the far side of a finger steal support from the thigh.
        TriH t=triH[leaf];
        float3 u=lerp(t.oldA.xyz,t.a.xyz,time.x);
        float3 v=lerp(t.oldB.xyz,t.b.xyz,time.x);
        float3 w=lerp(t.oldC.xyz,t.c.xyz,time.x);
        if(dot(a.p-u,cross(v-u,w-u))<0)return;
        // Fabric is unused in this skin-only query.
        candidate(hits.fabric,t,src,a.p,a.p,x,a.radius,time,i,leaf);
    }
    else if(src.w<3)candidate(hits.skin,triH[leaf],src,a.p,a.p,x,a.radius,time,i,leaf);
    else candidate(hits.glove,triH[leaf],src,a.p,a.p,x,a.radius,time,i,leaf);
}
void clothContacts(uint i,Particle a,float3 x,inout Contacts hits){
    uint n=fabricH.y;
    float2 time=clothTree.z?float2(1,1):float2(float(passH)/clothSteps,float(passH+1)/clothSteps);
    float3 lo=min(a.p,x)-a.radius,hi=max(a.p,x)+a.radius;
    float3 lower=lo,upper=hi;
    if(passH+1==clothSteps&&!clothTree.z){
        // Share the final search with each incident panel's frame sweep.
        float3 prior=workH[n+i];
        float3 patchLo=min(x,prior),patchHi=max(x,prior);
        float pad=a.radius;
        [loop]for(uint j=adjacency[n+1+i];j<adjacency[n+2+i];j++){
            uint other=adjacency[j];
            float3 q=workH[other];
            float3 start=workH[n+other];
            patchLo=min(patchLo,min(q,start));
            patchHi=max(patchHi,max(q,start));
            pad=max(pad,pattern[other].radius);
        }
        lower=min(lo,patchLo-2*pad);
        upper=max(hi,patchHi+2*pad);
    }
    uint count=0,k=1;
    if(passH){
        float3 prevLo,prevHi;
        [unroll]for(uint d=0;d<3;d++){
            prevLo[d]=asfloat(patchH[(1+d)*n+i]);
            prevHi[d]=asfloat(patchH[(4+d)*n+i]);
        }
        if(all(lower>=prevLo)&&all(upper<=prevHi)){
            uint total=patchH[i];
            count=min(total,fabricH.w-patchHeader);
            [loop]for(uint j=0;j<count;j++){
                uint leaf=patchH[(patchHeader+j)*n+i];
                BoxH b=boxH[countsH.x+leaf];
                if(all(lo<=b.hi.xyz)&&all(hi>=b.lo.xyz))pointCandidate(hits,leaf,i,a,x,time);
            }
            if(total==count)return;
            // Scratch filled. Resume after the last stored leaf, in BVH order.
            k=nextH(countsH.x+patchH[(patchHeader+count-1)*n+i]);
            lower=prevLo;upper=prevHi;
        }
    }
    if(!count&&passH+1<clothSteps){
        // The forecast only selects candidates. A miss expands the search.
        float3 end=x+float(clothSteps-passH-1)*(x-a.p);
        lower=min(lower,end-a.radius)-a.radius;
        upper=max(upper,end+a.radius)+a.radius;
    }
    [loop]while(k){
        BoxH box=boxH[k];
        if(any(lower>box.hi.xyz)||any(upper<box.lo.xyz)){k=nextH(k);continue;}
        if(k<countsH.x){k*=2;continue;}
        uint leaf=k-countsH.x;k=nextH(k);
        if(patchHeader+count<fabricH.w)patchH[(patchHeader+count)*n+i]=leaf;
        count++;
        if(all(lo<=box.hi.xyz)&&all(hi>=box.lo.xyz))pointCandidate(hits,leaf,i,a,x,time);
    }
    patchH[i]=count;
    [unroll]for(uint d=0;d<3;d++){
        patchH[(1+d)*n+i]=asuint(lower[d]);
        patchH[(4+d)*n+i]=asuint(upper[d]);
    }
}
[numthreads(64,1,1)]
void TextileContact(uint i:SV_DispatchThreadID){
    if(i>=fabricH.y)return;
    Particle a=cloth[i];
    if(detached(i)){
        if(passH+1==clothSteps)workH[2*fabricH.y+i]=0;
        cloth[i].v=0;cloth[i].skinLoad=0;
        if(passH+1<clothSteps)workH[i]=a.p;
#ifdef LARA_TRACE
        saveY(stepIndex(contactStep,passH),i,stateY(a.p,0));
#endif
        return;
    }
    float h=clothStep();
    float3 x=workH[i],p=x,before=a.p;
    Contacts hits=(Contacts)0;
    clothContacts(i,a,x,hits);
    // Relative displacement over this step includes the carrier motion.
    // Static friction cancels it only within the current Coulomb disk.
    Lambda skin=(Lambda)0,hand=(Lambda)0,ground=(Lambda)0;
    // Only block approach to an external hand. Keep tangential slip
    // free and let the underlying body support win in a closed gap.
    Hit outside=hits.fabric;
    float push=clamp(dot(outside.move-(x-before),outside.n),0.,outside.depth);
    p+=outside.n*push;
    support(p,before,x,0,a.w,hits.skin,skin);
    support(p,before,x,0,a.w,hits.glove,hand);
    Hit slab=floorHit(p,a.radius);
    float3 beforeGround=p;
    support(p,before,beforeGround,0,a.w,slab,ground);
    float3 travel=p-before;
    inelastic(travel,hits.skin,a.w,skin);
    inelastic(travel,hits.glove,a.w,hand);
    inelastic(travel,slab,a.w,ground);
    if(!clothTree.z){
        transmit(hits.skin,skin,h,9);
        transmit(hits.glove,hand,h,10);
    }
    a.p=p;
    a.v=clothTree.z?0:travel/h;
    // Sum impulse / frame time, in the kg m convention read by Y.
    float load=clothTree.z?0:skin.normal*float(clothSteps);
    bool sliding=skin.sliding||(passH&&a.skinLoad<0);
    a.skinLoad=(passH?abs(a.skinLoad):0)+load;
    if(sliding)a.skinLoad=-a.skinLoad;
    // Intermediate passes only read their own prediction. The final one
    // leaves all predictions immutable for panel neighbour reads.
    if(passH+1<clothSteps)workH[i]=p+h*(a.v-float3(0,physicsH.y*h,0));
    else workH[2*fabricH.y+i]=hits.skin.n;
    cloth[i]=a;
#ifdef LARA_TRACE
    traceContact(stepIndex(contactStep,passH),i,p,a.v,p-before-h*a.v,hits.skin,hits.glove,skin,hand,ground);
#endif
}
// Project a skin edge onto the cloth face. Intersect its parameter
// interval with the three barycentric half-spaces. The gap, including
// the interpolated material thickness, is linear on the clipped interval.
void edgeGap(float4 a,float4 b,float3 va,float3 vb,float2 prior,inout float best,
             inout float3 carrier,inout float3 bary){
    // A swept-only edge must have started on the skin side. Clip
    // the edge itself, since only one endpoint may have crossed.
    if(max(prior.x,prior.y)<0)return;
    float lo=0,hi=1;
    if(prior.x<0)lo=prior.x/(prior.x-prior.y);
    if(prior.y<0)hi=prior.x/(prior.x-prior.y);
    [unroll]for(uint j=0;j<3;j++){
        if(a[j]<0&&b[j]<0)return;
        if(a[j]<0)lo=max(lo,a[j]/(a[j]-b[j]));
        if(b[j]<0)hi=min(hi,a[j]/(a[j]-b[j]));
    }
    float t=a.w>b.w?lo:hi;
    float depth=lerp(a.w,b.w,t);
    if(lo<=hi&&depth>best){
        best=depth;
        carrier=lerp(va,vb,t);
        bary=lerp(a.xyz,b.xyz,t);
    }
}
// Complement cloth-vertex contacts with skin vertices and crossing
// edges in the face interior. Never change the render topology or hide
// the skin. The second pass gathers the constraints on shared particles.
[numthreads(64,1,1)]
void TextileEnvelope(uint i:SV_DispatchThreadID){
    if(i>=clothTree.y)return;
    ClothFace f=clothFaces[i];
    // The textile range of triH is free until the subsequent cloth refit.
    // Index it by draw ID to match the vertex fans, independently of BVH order.
    uint contact=countsH.y+f.draw;
    triH[contact].a=0;
    if(broken(f.draw)||extentH.z<=0)return;
    float3 a=cloth[f.ids.x].p,b=cloth[f.ids.y].p,c=cloth[f.ids.z].p;
    float3 N=cross(b-a,c-a);
    if(!any(N))return;
    float3 n=normalize(N);
    float3 r=float3(cloth[f.ids.x].radius,cloth[f.ids.y].radius,cloth[f.ids.z].radius);
    float pad=max(r.x,max(r.y,r.z));
    uint base=fabricH.y;
    float3 a0=workH[base+f.ids.x],b0=workH[base+f.ids.y],c0=workH[base+f.ids.z];
    float3 oldCross=cross(b0-a0,c0-a0);
    float3 oldN=unitH(oldCross,0);
    float3 endLo=min(a,min(b,c))-pad,endHi=max(a,max(b,c))+pad;
    float3 lo=min(endLo,min(a0,min(b0,c0))-pad);
    float3 hi=max(endHi,max(a0,max(b0,c0))+pad);
    float depth=0;
    bool outerHit=false;
    float3 carrier=0,normal=0,bary=0;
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
            if(sourceH[j].w>=3)continue;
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
        // Cached leaves cover the union of the owner's panels.
        BoxH bounds=boxH[countsH.x+j];
        if(any(hi<bounds.lo.xyz)||any(lo>bounds.hi.xyz))continue;
        TriH t=triH[j];
        float3 u=t.a.xyz,v=t.b.xyz,w=t.c.xyz;
        // Orient the two-sided fabric plane with the skin winding.
        float facing=dot(cross(v-u,w-u),N);
        if(facing==0)continue;
        bool external=f.part==1&&sourceH[j].w==1;
        // Bottoms are sewn with outward winding. The palm can press
        // inward but the back of the hand must never pull the hem out.
        if(external&&(facing>=0||(!outerHit&&depth>0)))continue;
        // An interior support has priority when there is no space
        // between thigh and hand, regardless of BVH traversal order.
        float threshold=outerHit&&!external?0:depth;
        float3 axis=facing>0?n:-n;
        float3 d=float3(dot(u-a,axis),dot(v-a,axis),dot(w-a,axis));
        if(max(d.x,max(d.y,d.z))+pad<=threshold)continue;
        float3 x=barycentric(u,a,b,c,N),y=barycentric(v,a,b,c,N),z=barycentric(w,a,b,c,N);
        if(any(max(x,max(y,z))<0))continue;
        float4 A=float4(x,d.x+dot(x,r)),B=float4(y,d.y+dot(y,r)),C=float4(z,d.z+dot(z,r));
        float3 du=u-t.oldA.xyz,dv=v-t.oldB.xyz,dw=w-t.oldC.xyz;
        float3 prior=0;
        bool sweptOnly=any(endHi<min(u,min(v,w)))||any(endLo>max(u,max(v,w)));
        if(sweptOnly||external){
            // Skin may have moved completely through the panel.
            // Compare signed sides in their own frames, including rotation.
            float3 axis0=facing>0?oldN:-oldN;
            float3 u0=t.oldA.xyz,v0=t.oldB.xyz,w0=t.oldC.xyz;
            if(dot(cross(v0-u0,w0-u0),axis0)<=0)continue;
            prior=float3(dot(a0-u0,axis0),dot(a0-v0,axis0),dot(a0-w0,axis0));
        }
        float best=threshold;
        float3 move=0,weights=0;
        edgeGap(A,B,du,dv,prior.xy,best,move,weights);
        edgeGap(B,C,dv,dw,prior.yz,best,move,weights);
        edgeGap(C,A,dw,du,prior.zx,best,move,weights);
        if(best<=threshold)continue;
        if(sweptOnly||(external&&best>dot(weights,r))){
            // As in panelCrossing, interpolate material coordinates at
            // the change of side. Going around a free hem must stay free.
            float height=best-dot(weights,r);
            float3 start=a+(b-a)*weights.y+(c-a)*weights.z+height*axis-move;
            float side=dot(a0-start,facing>0?oldN:-oldN);
            if(height<=0||side<0)continue;
            float3 from=barycentric(start,a0,b0,c0,oldCross);
            if(any(lerp(from,weights,side/(side+height))<0))continue;
        }
        depth=best;normal=axis;carrier=move;bary=weights;outerHit=external;
    }
    if(depth<=0)return;
    // Virtual cloth point on the clipped skin edge. Read all velocities
    // before the gather, in the same frame as the moving skin.
    bary=max(bary,0);
    float sum=bary.x+bary.y+bary.z;
    if(sum<=0)return;
    bary/=sum;
    float3 velocity=0,travel=0;
    [unroll]for(uint k0=0;k0<3;k0++){
        uint id=f.ids[k0];
        velocity+=bary[k0]*cloth[id].v;
        travel+=bary[k0]*(cloth[id].p-cloth[id].old);
        // Dress cleared the impulse bank. Its first word is available
        // until TextilePairs, which precedes every fold impulse write.
        if(bary[k0]>0)InterlockedAdd(reaction[3*id],1u);
    }
    // End velocity can already be zero after a point contact. It cannot
    // tell how far the panel actually travelled during the whole frame.
    float motion=clamp(dot(carrier-travel,normal),0.,depth);
    float impact=clamp(dot(carrier-extentH.z*velocity,normal),0.,depth);
    triH[contact].a=float4(normal,depth);
    triH[contact].b=float4(bary,impact);
    triH[contact].c=float4(float3(f.ids),motion);
}
// Split each vertex mass among its active contacts. All three corners
// use the SAME effective inverse mass. Summing their impulses on the
// original masses averages the split velocities without adding energy.
[numthreads(64,1,1)]
void TextileLift(uint i:SV_DispatchThreadID){
    if(i>=fabricH.y||clothTree.z||extentH.z<=0)return;
    workH[i]=0;
    workH[fabricH.y+i]=0;
    if(reaction[3*i]==0)return;
    float3 impulse=0,motion=0,visibleShift=0;
    [loop]for(uint j=adjacency[i];j<adjacency[i+1];j+=3){
        uint contact=countsH.y+adjacency[j+2];
        float4 plane=triH[contact].a;
        if(plane.w<=0)continue;
        float4 sampleH=triH[contact].b;
        float4 corners=triH[contact].c;
        uint3 ids=uint3(corners.xyz);
        float3 b=sampleH.xyz;
        float weight=i==ids.x?b.x:(i==ids.y?b.y:b.z);
        if(weight<=0)continue;
        // Pattern inverse masses are immutable while neighbouring lanes
        // write cloth positions and velocities.
        float3 w=float3(pattern[ids.x].w,pattern[ids.y].w,pattern[ids.z].w);
        float3 degree=float3(reaction[3*ids.x],reaction[3*ids.y],reaction[3*ids.z]);
        float inv=dot(b*b,w*degree);
        if(inv<=0)continue;
        float share=pattern[i].w*weight;
        impulse+=plane.xyz*(share*sampleH.w/inv);
        // Split mass for impulses only. A shared vertex must satisfy the
        // gap, not an average of gaps. Project only the missing normal
        // component so adjacent faces cannot add the same push twice.
        float portion=share/dot(b*b,w);
        motion+=plane.xyz*max(0.,portion*corners.w-dot(motion,plane.xyz));
        visibleShift+=plane.xyz*max(0.,portion*plane.w-dot(visibleShift,plane.xyz));
    }
    // Preserve the point support already resolved in TextileContact.
    float3 skin=workH[2*fabricH.y+i];
    motion-=skin*min(0.,dot(motion,skin));
    visibleShift-=skin*min(0.,dot(visibleShift,skin));
    // Leave old clearance out of the next frame's membrane and velocity.
    cloth[i].p+=motion;
    cloth[i].v+=impulse/extentH.z;
    workH[i]=visibleShift-motion;
    workH[fabricH.y+i]=unitH(visibleShift,0);
}
// A contact between two thick sheets has a positional constraint
// even at rest. Distribute the minimum mass-weighted displacement to
// the four participants. Velocity has its own, dissipative solve.
void scatterGap(uint i,float3 dx){
    [unroll]for(uint j=0;j<3;j++)addScalar(gapIndex(i)+j,dx[j]);
}
void separateFold(uint i,Hit hit){
    float3 b=hit.bary;
    float3 w=float3(cloth[hit.ids.x].w,cloth[hit.ids.y].w,cloth[hit.ids.z].w);
    float inv=cloth[i].w,denom=inv+dot(w,b*b);
    if(denom<=0)return;
    float3 dp=hit.n*(hit.depth/denom);
    scatterGap(i,inv*dp);
    [unroll]for(uint j=0;j<3;j++)if(b[j]>0)scatterGap(hit.ids[j],-w[j]*b[j]*dp);
}
[numthreads(64,1,1)]
void TextilePairs(uint i:SV_DispatchThreadID){
    if(i>=fabricH.y)return;
    // All skin gathers have completed. Restore the impulse slot for Resolve.
    reaction[3*i]=0;
    Contacts hits=(Contacts)0;
    if(!detached(i)){
        Particle a=cloth[i];
        queryH(hits,true,a.old,a.old,a.p,a.radius,float2(0,1),i,0);
    }
    if(hits.fabric.depth>0){
        InterlockedAdd(reaction[degreeIndex(i)],1);
        countFabric(hits.fabric);
        separateFold(i,hits.fabric);
        guideHit[i]=hits.fabric;
    }else guideHit[i].depth=0;
}
// The fold solve follows skin contact. Keep its displacement in the
// admissible half-spaces of the point and the panel. A single active
// plane permits sliding; with two active planes keep their common tangent.
float3 foldTravel(float3 delta,float3 skin,float3 panel){
    float a=dot(delta,skin),b=dot(delta,panel);
    if(a>=0&&b>=0)return delta;
    if(a<0){
        float3 slide=delta-a*skin;
        if(dot(slide,panel)>=0)return slide;
    }
    if(b<0){
        float3 slide=delta-b*panel;
        if(dot(slide,skin)>=0)return slide;
    }
    float3 edge=cross(skin,panel);
    float length2=dot(edge,edge);
    return length2>0?edge*(dot(delta,edge)/length2):tangentH(delta,skin);
}
[numthreads(64,1,1)]
void TextileResolve(uint i:SV_DispatchThreadID){
    if(i>=fabricH.y)return;
    // Average simultaneous contacts before computing render normals.
    uint degree=reaction[degreeIndex(i)];
    if(degree){
        uint a=gapIndex(i);
        float3 delta=asfloat(uint3(reaction[a],reaction[a+1],reaction[a+2]))/float(degree);
        cloth[i].p+=foldTravel(delta,workH[2*fabricH.y+i],workH[fabricH.y+i]);
    }
    Hit hit=guideHit[i];
    // The fold query has been consumed. Reuse its slot for the render
    // displacement before Finish repurposes workH for the detailed mesh.
    guideHit[i].move=workH[i];
    if(hit.depth<=0)return;
    fabricMotion(hit);
    float inv=splitInverse(i);
    if(inv+hit.w<=0)return;
    float pressure=hit.depth/(inv+hit.w);
    float dt=extentH.z;
    Lambda impact=fabricImpact(dt*cloth[i].v,0,inv,hit,pressure);
    if(impact.normal>0){
        transmit(hit,impact,dt,11);
        addForce(i,loadVector(hit,impact)/dt);
    }
}
// Gather equal-and-opposite fold impulses once, after all pair reads.
// A separating fold receives no velocity impulse.
// The last three dispatches read the render binding at t6 and its
// topology at t10. layerH and passH count render vertices and faces.
bool holeAt(uint face){
    if(!any(failure>0))return false;
    return broken(face); // tear-enabled materials always use their native grid
}
float3 dressedCorner(uint id){
    float3 p=cloth[id].p;
    if(!clothTree.z)p+=guideHit[id].move;
    return p;
}
[numthreads(64,1,1)]
void TextileFinish(uint i:SV_DispatchThreadID){
    if(i<fabricH.y){
        // Reset frames skip Lift/Resolve. Preserve the last displacement
        // on paused frames, where the contact passes do not run either.
        if(clothTree.z)guideHit[i].move=0;
        else if(extentH.z>0)cloth[i].v+=cloth[i].w*forceAt(i);
    }
    if(i>=layerH)return;
    Pattern link=pattern[i];
    float3 a=dressedCorner(link.bind.x);
    if(!link.bind.w){workH[i]=a;return;}
    float3 ab=dressedCorner(link.bind.y)-a,ac=dressedCorner(link.bind.z)-a;
    float3 u=unitH(ab,0),n=unitH(cross(ab,ac),0);
    workH[i]=a+ab*link.initial.x+ac*link.initial.y+
             u*link.offset.x+cross(n,u)*link.offset.y+n*link.offset.z;
}
[numthreads(64,1,1)]
void TextileNormals(uint i:SV_DispatchThreadID){
    if(i>=layerH)return;
    float3 normal=0,p=workH[i];
    uint at=4*passH+i;
    [loop]for(uint k=adjacency[at];k<adjacency[at+1];k+=3)
        if(!holeAt(adjacency[k+2]))
            normal+=cross(workH[adjacency[k]]-p,workH[adjacency[k+1]]-p);
    workH[layerH+i]=unitH(normal,float3(0,1,0));
}
[numthreads(64,1,1)]
void TextileSurface(uint i:SV_DispatchThreadID){
    if(i>=passH)return;
    uint3 ids=uint3(adjacency[4*i],adjacency[4*i+1],adjacency[4*i+2]);
    uint surface=adjacency[4*i+3],start=fabricH.x+(surface>>3),rim=surface&7u;
    bool hole=holeAt(i);
    [unroll]for(uint k=0;k<3;k++){
        uint a=hole?ids.x:ids[k];
        float3 p=workH[a]-positionH.xyz,n=workH[layerH+a];
        // The solver's caliper is in metres. Neither screen coverage nor
        // in-plane strain can change the distance between these two skins.
        float3 halfWall=hole?0:n*pattern[a].radius;
        skinH[start+k].p=p+halfWall;
        skinH[start+k].n=n;
        skinH[start+k+3].p=p-halfWall;
        skinH[start+k+3].n=-n;
    }
    if(rim){
        uint rail=start+6;
        [loop]for(uint k=0;k<3;k++)if(rim&(1u<<k)){
            [unroll]for(uint end=0;end<2;end++){
                uint a=ids[(k+end)%3];
                uint strip=4*passH+layerH+1+2*a;
                float3 p=workH[a],n=workH[layerH+a];
                float3 before=p-workH[adjacency[strip]];
                float3 after=workH[adjacency[strip+1]]-p;
                float3 tangent=unitH(before,0)+unitH(after,0);
                float3 axis=abs(n.x)<abs(n.y)?float3(1,0,0):float3(0,1,0);
                float3 side=unitH(cross(tangent,n),unitH(cross(axis,n),0));
                // The two half-angle directions and equator lie on the
                // same circular section as the collision envelope.
                float3 dirs[3]={unitH(side+n,side),side,unitH(side-n,side)};
                [unroll]for(uint j=0;j<3;j++){
                    uint dst=rail+2*j+end;
                    float3 center=hole?workH[ids.x]:p;
                    skinH[dst].p=center-positionH.xyz+(hole?0:dirs[j]*pattern[a].radius);
                    skinH[dst].n=dirs[j];
                }
            }
            rail+=6;
        }
    }
    if(hole)InterlockedAdd(eventsH[13],1);
    else InterlockedAdd(eventsH[12],2+8*countbits(rim));
}
