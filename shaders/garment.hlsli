// XPD4 bit 31 marks tape. Bit 30 is added only on a closed component.
bool closedTape(uint tag){return (tag&0xc0000000u)==0xc0000000u;}
float tapeArea(Row r){return rcp(r.u.w*float(r.ids.w&3u));}
float tapeStiffness(uint tag){
    // The area in row.u.w includes the plies. A casing has just one tape.
    return (tag&0x80000000u)?control.w/float(tag&3u):0;
}
uint loopReport(uint group){return max(3*fabricH.y,2*clothTree.y)+group;}
uint tapeHeader(uint group){return batches[loopTableH+2+group];}
uint tapeElement(uint face){return batches[loopTableH+1]+4*face;}
float3 alongTape(float3 a,float3 b,float3 c,Row r){
    return (b-a)*r.u.y+(c-a)*r.u.z;
}
// A grasp stores a point in the tracked glove, not a skin anchor.
// The glove transform is rigid up to the uniform scene scale.
uint gripPoint(uint i){return loopReport(batches[loopTableH])+i;}
float3 localGrip(float3 p,uint hand){
    float4x4 m=gloveH[hand-3];
    float3 d=p-m[3].xyz;
    return float3(dot(d,m[0].xyz),dot(d,m[1].xyz),dot(d,m[2].xyz))/dot(m[0].xyz,m[0].xyz);
}
float3 worldGrip(uint i,uint hand){
    return mul(float4(workH[gripPoint(i)],1),gloveH[hand-3]).xyz;
}
// One material edge per active frame, for each hand that has a patch.
// Shortest-path relaxation starts at the pinched vertices. The distance is
// measured along sewn edges, so nearby folds cannot become neighbours.
float3 pullPath(uint i,uint hand,float3 x,float reach){
    uint offset=(hand-2)*fabricH.y+i;
    uint source=0;
    float span=0;
    float3 rest=pattern[i].initial;
    for(uint j=adjacency[i];j<adjacency[i+1];j+=3){
        if(broken(adjacency[j+2]))continue;
        [unroll]for(uint e=0;e<2;e++){
            uint k=adjacency[j+e],next=pathIndex(k,hand);
            uint other=reaction[next];
            if(!other)continue;
            float edge=length(rest-pattern[k].initial);
            float path=asfloat(reaction[next+1])+edge;
            if(!source||path<span){source=other;span=path;}
        }
    }
    workH[offset]=float3(float(source),span,0);
    if(!source||reaction[heldIndex(source-1)]!=hand)return x;
    // A newly discovered path may already be stretched. Relax its
    // existing extension by the implicit critically damped response
    // h^2*w^2/(1+h*w)^2, w = longitudinal wave speed / path length.
    float prior=length(cloth[i].p-cloth[source-1].p);
    float coupling=span>0?reach/(span+reach):1;
    span+=max(0.,prior-span)*(1-coupling*coupling);
    float3 target=worldGrip(source-1,hand);
    float3 d=x-target;
    float l=length(d);
    return l>span?target+d*(span/l):x;
}
// Each group owns exactly one connected component of the sewn mesh.
groupshared float4 bandSum[128],pieceSum[128];
void reducePiece(uint lane,inout float4 a,inout float4 b){
    bandSum[lane]=a;
    pieceSum[lane]=b;
    GroupMemoryBarrierWithGroupSync();
    for(uint stride=64;stride;stride>>=1){
        if(lane<stride){
            bandSum[lane]+=bandSum[lane+stride];
            pieceSum[lane]+=pieceSum[lane+stride];
        }
        GroupMemoryBarrierWithGroupSync();
    }
    a=bandSum[0];
    b=pieceSum[0];
    GroupMemoryBarrierWithGroupSync();
}
// Least-squares rigid part of a displacement field. Midpoint coordinates
// make a finite rotation an exact skew displacement (Cayley transform).
struct Motion {float4 position,move,square,product,spin;};
void observeMotion(inout Motion a,float3 r,float3 d,float w){
    r+=.5*d;
    a.position+=float4(w*r,w);
    a.move+=float4(w*d,0);
    a.square+=float4(w*r*r,0);
    a.product+=float4(w*float3(r.y*r.z,r.z*r.x,r.x*r.y),0);
    a.spin+=float4(w*cross(r,d),0);
}
float3 rotation(Motion a){
    float3 r=a.position.xyz/a.position.w;
    float3 s=a.square.xyz-r*a.position.xyz;
    float3 p=a.position.w*float3(r.y*r.z,r.z*r.x,r.x*r.y)-a.product.xyz;
    float3 x=float3(s.y+s.z,p.z,p.y),y=float3(p.z,s.x+s.z,p.x),z=float3(p.y,p.x,s.x+s.y);
    float3 b=a.spin.xyz-cross(r,a.move.xyz);
    float det=dot(x,cross(y,z));
    if(det<=0)return 0;
    return float3(dot(b,cross(y,z)),dot(b,cross(z,x)),dot(b,cross(x,y)))/det;
}
float3 rotateStep(float3 r,float3 spin){
    float3 d=cross(spin,r);
    return (d+.5*cross(spin,d))/(1+.25*dot(spin,spin));
}
void tapeSupport(uint id,uint lane,float3 origin,inout Motion bearing){
    uint header=tapeHeader(id),count=batches[header];
    uint list=header+1+count,n=batches[list];
    // Integrate the band on the last accepted configuration. Work
    // relative to one vertex to avoid summing world coordinates.
    float4 moment=0,extension=0;
    for(uint j=lane;j<count;j+=128){
        uint f=batches[header+1+j],at=tapeElement(f);
        Row r=rows[batches[at+3]];
        float3 a=cloth[batches[at]].p-origin;
        float3 b=cloth[batches[at+1]].p-origin;
        float3 c=cloth[batches[at+2]].p-origin;
        float area=tapeArea(r),len=length(alongTape(a,b,c,r));
        moment+=float4((a+b+c)*(area/3),area);
        extension.x+=area*(len-1);
        if(broken(f)||len==0)extension.y+=1;
    }
    reducePiece(lane,moment,extension);
    float e=max(0.,extension.x/moment.w);
    float3 center=origin+moment.xyz/moment.w;
    // The unloaded stroke is radial in the equivalent hoop. Only the
    // part blocked by the previous skin can sustain pressure K*e/r.
    // Probe this segment without actually displacing any vertex.
    if(e>0&&extension.y==0){
        for(uint j=lane;j<n;j+=128){
            uint i=batches[list+1+j];
            float3 p=cloth[i].p,d=center-p;
            float radius=length(d);
            if(radius==0)continue;
            float stroke=radius*(e/(1+e));
            Contacts hits=(Contacts)0;
            queryH(hits,false,p,p,p+d*(e/(1+e)),cloth[i].radius,float2(0,0),i,0);
            if(hits.skin.depth<=0)continue;
            float area=asfloat(batches[list+1+n+j]);
            float load=control.w*e*area*saturate(hits.skin.depth/stroke)/radius;
            TriH t=triH[hits.skin.face-1];
            float3 bc=hits.skin.bary;
            float3 move=(t.a.xyz-t.oldA.xyz)*bc.x+(t.b.xyz-t.oldB.xyz)*bc.y+(t.c.xyz-t.oldC.xyz)*bc.z;
            observeMotion(bearing,p-origin,move,load);
        }
    }
}
[numthreads(128,1,1)]
void TextileLoops(uint group:SV_GroupID,uint lane:SV_GroupIndex){
    uint block=batches[loopTableH+2+batches[loopTableH]+group];
    uint count=batches[block],loops=batches[block+1],nodes=block+3+loops;
    uint first=batches[nodes];
    float3 origin=cloth[first].p;
    Motion bearing=(Motion)0,free=(Motion)0;
    for(uint b=0;b<loops;b++)
        tapeSupport(batches[block+3+b],lane,origin,bearing);
    for(uint j=lane;j<count;j+=128){
        uint i=batches[nodes+j];
        observeMotion(free,cloth[i].p-origin,workH[i]-cloth[i].p,rcp(cloth[i].w));
    }
    reducePiece(lane,free.position,bearing.position);
    reducePiece(lane,free.move,bearing.move);
    reducePiece(lane,free.square,bearing.square);
    reducePiece(lane,free.product,bearing.product);
    reducePiece(lane,free.spin,bearing.spin);
    float M=free.position.w,h=extentH.z,load=bearing.position.w;
    float3 freeStep=free.move.xyz/M,freeSpin=rotation(free);
    float3 center=(free.position.xyz-.5*free.move.xyz)/M;
    float3 step=freeStep,spin=freeSpin;
    float distanceMoved=0,slip=0;
    if(load>0){
        float3 turn=rotation(bearing);
        float3 pivot=(bearing.position.xyz-.5*bearing.move.xyz)/load;
        float3 carrier=bearing.move.xyz/load+rotateStep(center-pivot,turn);
        float3 travel=freeStep-carrier,dw=freeSpin-turn;
        // RMS travel of the rigid mode, including its angular part.
        float3 mid=free.position.xyz/M,s=free.square.xyz/M-mid*mid;
        float3 p=free.product.xyz/M-float3(mid.y*mid.z,mid.z*mid.x,mid.x*mid.y);
        float angular=dot(dw,dw)*(s.x+s.y+s.z)-dot(dw*dw,s)
            -2*dot(float3(dw.y*dw.z,dw.z*dw.x,dw.x*dw.y),p);
        distanceMoved=sqrt(dot(travel,travel)+max(0.,angular));
        float grip=clothFriction*load*h*h/M;
        float stick=distanceMoved>grip?grip/distanceMoved:1;
        step=lerp(freeStep,carrier,stick);
        spin=lerp(freeSpin,turn,stick);
        slip=max(0.,distanceMoved-grip);
    }
    // Previous local skin candidates constrain the free rigid mode, too.
    // Recheck the finite moving triangle. No stored reaction or adhesion.
    float4 normal=0,surface=0;
    for(uint j=lane;j<count;j+=128){
        uint i=batches[nodes+j],face=reaction[supportFace(i)];
        if(!face)continue;
        Particle a=cloth[i];
        float3 dx=step+rotateStep(a.p-origin-center,spin);
        BoxH box=boxH[countsH.x+face-1];
        if(any(max(a.p,a.p+dx)+a.radius<box.lo.xyz)||any(min(a.p,a.p+dx)-a.radius>box.hi.xyz)){
            reaction[supportFace(i)]=0;
            continue;
        }
        Hit hit=(Hit)0;
        candidate(hit,triH[face-1],sourceH[face-1],a.p,a.p,a.p+dx,a.radius,float2(0,1),i,face-1);
        float closing=min(hit.depth,dot(hit.move-dx,hit.n));
        if(closing>0){
            float w=closing/a.w;
            normal+=float4(w*hit.n,w);
            surface+=float4(w*(hit.move-(dx-step)),0);
        }
    }
    reducePiece(lane,normal,surface);
    if(normal.w>0){
        float3 n=unitH(normal.xyz,0);
        float3 relative=step-surface.xyz/normal.w;
        float closing=max(0.,-dot(relative,n));
        float3 tangent=relative-dot(relative,n)*n;
        step+=closing*n-min(length(tangent),clothFriction*closing)*unitH(tangent,0);
    }
    // Store each island only once, including when several bands support it.
    if(passH&&!lane)for(uint b=0;b<loops;b++)
        workH[loopReport(batches[block+3+b])]=b?0:float3(clothFriction*load,M*distanceMoved/(h*h),slip);
    // Implicit critical damping on internal velocities only. One square
    // of the softer membrane axis gives the component's stiffness scale.
    float4 fabric=first>=fabricH.z?bottomTensor:tensor;
    float rate=h*sqrt(min(fabric.x,fabric.z)/M);
    float keep=rcp(1+2*rate);
    float reach=rate*sqrt(asfloat(batches[block+2]));
    for(uint j=lane;j<count;j+=128){
        uint i=batches[nodes+j],hand=reaction[heldIndex(i)];
        float3 dx=workH[i]-cloth[i].p;
        float3 r=cloth[i].p-origin-center;
        float3 x=cloth[i].p+step+rotateStep(r,spin)+keep*(dx-freeStep-rotateStep(r,freeSpin));
        uint mask=reaction[gripMask()];
        if(mask&(1u<<3))x=pullPath(i,3,x,reach);
        if(mask&(1u<<4))x=pullPath(i,4,x,reach);
        if(hand)x=worldGrip(i,hand);
        workH[i]=x;
    }
}
#ifdef OASIS_TEXTILE_PREDICT
groupshared float4 P[32768/16];
void membrane(Row row,float4 fabric,float limit){
    if(limit>0&&broken(uint(row.v.w)))return;
    uint3 id=row.ids.xyz;
    float3 w=float3(P[id.x].w,P[id.y].w,P[id.z].w);
    float3 x[3];
    [unroll]for(uint k=0;k<3;k++)x[k]=P[id[k]].xyz;
    // Rubber on an open binding has a local stretch mode. A closed
    // ribbon supplies distributed bearing pressure in TextileLoops.
    if((row.ids.w&0xc0000000u)==0x80000000u){
        float3 u=alongTape(x[0],x[1],x[2],row);
        float l=length(u);
        if(l>1){
            float alphaTape=row.u.w/(extentH.z*extentH.z*tapeStiffness(row.ids.w));
            float dl=(1-l)/(dot(w,row.u.xyz*row.u.xyz)+alphaTape);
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
            float dl=-error/denom;
            [unroll]for(uint j=0;j<3;j++)x[j]+=w[j]*g[j]*dl;
        }
    }
    [unroll]for(uint j=0;j<3;j++)P[id[j]].xyz=x[j];
}
#include "garment_curvature.hlsli"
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
// The same scratch holds fold pairs after the body contacts.
// The columns are cloth vertices. Each owner shares its list of skin leaves
// with the faces starting at that vertex. A full list never discards a hit.
RWStructuredBuffer<uint> patchH:register(u11);
static const uint patchHeader=7; // count followed by lower and upper XYZ
void clothContacts(uint i,Particle a,float3 x,inout Contacts hits){
    uint n=fabricH.y;
    uint start=adjacency[n+1+i],end=adjacency[n+2+i];
    bool share=start<end&&fabricH.w>patchHeader;
    float3 lo=min(a.old,x)-a.radius,hi=max(a.old,x)+a.radius;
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
// One sweep and one contact law. No load is fed back into the wearer.
// The prediction prefix stays immutable for neighbouring panel bounds.
[numthreads(64,1,1)]
void TextileContact(uint i:SV_DispatchThreadID){
    if(i>=fabricH.y)return;
    Particle a=cloth[i];
    if(detached(i)){
        cloth[i].v=0;cloth[i].skinLoad=0;
        reaction[heldIndex(i)]=0;reaction[supportFace(i)]=0;
        reaction[pathIndex(i,3)]=0;reaction[pathIndex(i,4)]=0;
#ifdef LARA_TRACE
        saveY(contactStep,i,stateY(a.p,0));
#endif
        return;
    }
    float h=extentH.z;
    float3 x=workH[i],p=x;
    Contacts hits=(Contacts)0;
    clothContacts(i,a,x,hits);
    // Relative displacement over this step includes the carrier motion.
    // Static friction cancels it only within the current Coulomb disk.
    Lambda skin=(Lambda)0,hand=(Lambda)0,ground=(Lambda)0;
    support(p,a.old,x,0,a.w,hits.skin,skin);
    // Full index pressure closes the pinch on the first contact patch.
    // Subsequent contacts still push but cannot recruit more cloth.
    uint held=reaction[heldIndex(i)],mask=gripMask();
    if(!held){
        support(p,a.old,x,0,a.w,hits.glove,hand);
        uint part=hits.glove.part;
        if(hand.normal>0&&part>=3&&part<5){
            if(control[part-3]==1&&(reaction[mask]&(1u<<part))==0){
                held=part;
                reaction[heldIndex(i)]=part;
                workH[gripPoint(i)]=localGrip(p,part);
            }
        }
    }
    if(held){
        InterlockedOr(reaction[mask+1],1u<<held);
#ifdef LARA_TRACE
        InterlockedAdd(eventsH[held-3],1);
#endif
    }
    [unroll]for(uint q=3;q<=4;q++){
        uint at=pathIndex(i,q);
        if(held==q){
            reaction[at]=i+1;reaction[at+1]=0;
        }else if(reaction[mask]&(1u<<q)){
            float3 path=workH[(q-2)*fabricH.y+i];
            reaction[at]=uint(path.x);reaction[at+1]=asuint(path.y);
        }else if(firstH.w&(1u<<q)){
            reaction[at]=0;reaction[at+1]=0;
        }
    }
    if(hits.skin.face)reaction[supportFace(i)]=hits.skin.face;
    Hit slab=floorHit(p,a.radius);
    float3 beforeGround=p;
    support(p,a.old,beforeGround,0,a.w,slab,ground);
    float3 travel=p-a.old;
    inelastic(travel,hits.skin,a.w,skin);
    inelastic(travel,hits.glove,a.w,hand);
    inelastic(travel,slab,a.w,ground);
    if(!clothTree.z){
        transmit(hits.skin,skin,h,9);
        transmit(hits.glove,hand,h,10);
    }
    a.p=p;
    a.v=clothTree.z?0:travel/h;
    a.skinLoad=clothTree.z?0:(skin.sliding?-skin.normal:skin.normal);
    cloth[i]=a;
#ifdef LARA_TRACE
    traceContact(contactStep,i,p,a.v,p-a.old-h*a.v,hits.skin,hits.glove,skin,hand,ground);
#endif
}
// Project a skin edge onto the cloth face. Intersect its parameter
// interval with the three barycentric half-spaces. The gap, including
// the interpolated material thickness, is linear on the clipped interval.
void edgeGap(float4 a,float4 b,float3 va,float3 vb,inout float best,inout float3 carrier){
    float lo=0,hi=1;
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
    }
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
    float depth=0;
    float3 carrier=0,normal=0;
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
        // Orient the two-sided fabric plane with the skin winding.
        float facing=dot(cross(v-u,w-u),N);
        if(facing==0)continue;
        float3 axis=facing>0?n:-n;
        float3 d=float3(dot(u-a,axis),dot(v-a,axis),dot(w-a,axis));
        if(max(d.x,max(d.y,d.z))+pad<=depth)continue;
        float3 x=barycentric(u,a,b,c,N),y=barycentric(v,a,b,c,N),z=barycentric(w,a,b,c,N);
        if(any(max(x,max(y,z))<0))continue;
        float4 A=float4(x,d.x+dot(x,r)),B=float4(y,d.y+dot(y,r)),C=float4(z,d.z+dot(z,r));
        float3 du=u-t.oldA.xyz,dv=v-t.oldB.xyz,dw=w-t.oldC.xyz;
        float previous=depth;
        edgeGap(A,B,du,dv,depth,carrier);
        edgeGap(B,C,dv,dw,depth,carrier);
        edgeGap(C,A,dw,du,depth,carrier);
        if(depth>previous)normal=axis;
    }
    workH[f.draw]=depth*normal;
    workH[clothTree.y+f.draw]=carrier;
}
// Complementary skin-edge contacts consume only closing travel. Neither
// an existing overlap nor a stationary neighbour can launch a vertex.
[numthreads(64,1,1)]
void TextileLift(uint i:SV_DispatchThreadID){
    if(i>=fabricH.y||clothTree.z)return;
    float h=extentH.z;
    float3 incident=h*cloth[i].v,travel=incident;
    [loop]for(uint j=adjacency[i];j<adjacency[i+1];j+=3){
        uint f=adjacency[j+2];
        float3 gap=workH[f];
        float depth=length(gap);
        if(depth==0)continue;
        float3 normal=gap/depth;
        float3 carrier=workH[clothTree.y+f];
        float closing=dot(carrier-travel,normal);
        float used=dot(travel-incident,normal);
        travel+=normal*max(0.,min(closing,depth-used));
    }
    cloth[i].p+=travel-incident;
    cloth[i].v=travel/h;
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
[numthreads(64,1,1)]
void TextileResolve(uint i:SV_DispatchThreadID){
    if(i>=fabricH.y)return;
    // Average simultaneous contacts before computing render normals.
    uint degree=reaction[degreeIndex(i)];
    if(degree){
        uint a=gapIndex(i);
        cloth[i].p+=asfloat(uint3(reaction[a],reaction[a+1],reaction[a+2]))/float(degree);
    }
    Hit hit=guideHit[i];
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
[numthreads(64,1,1)]
void TextileFinish(uint i:SV_DispatchThreadID){
    if(i>=fabricH.y)return;
    if(extentH.z>0&&!clothTree.z)cloth[i].v+=cloth[i].w*forceAt(i);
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
    uint start=fabricH.x+(f.surface>>3);
    uint rim=f.surface&7u;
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
    if(rim){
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
    else InterlockedAdd(eventsH[12],2+8*countbits(rim));
}
