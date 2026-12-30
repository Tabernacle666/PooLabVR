// XPBD in material axes. Multipliers accumulate within the timestep,
// including for the tension-only elastic tape. Vertex ranges contain
// iterates, trial support, incident step / load, and the support reference.
// Material row slots follow those four ranges.
RWStructuredBuffer<float4> solverH:register(u11);
groupshared float4 P[32768/16-1];
groupshared uint peakH;
bool restingCloth(uint i){
    return !clothTree.z&&solverH[3*fabricH.y+i].w!=0;
}
float3 supportReference(uint i){
    Pattern cut=pattern[i];
    uint3 b=cut.bind.xyz+bases[cut.bind.w];
    return (posed(b.x)+posed(b.y)+posed(b.z))/3;
}
void membrane(Row row,float4 fabric,float limit,inout float4 L){
    if(limit>0&&broken(uint(row.v.w)))return;
    uint3 id=row.ids.xyz;
    float3 w=float3(P[id.x].w,P[id.y].w,P[id.z].w);
    // A separate circumferential tape works only in extension. A folded
    // casing alone has the ordinary fabric tensor in both directions.
    if((row.ids.w&0x80000000u)!=0){
        float3 u=(P[id.y].xyz-P[id.x].xyz)*row.u.y+(P[id.z].xyz-P[id.x].xyz)*row.u.z;
        float l=length(u);
        if(l>0&&(l>1||L.w<0)){
            float alphaTape=row.u.w/(hCloth()*hCloth()*fabric.x*control.w);
            float dl=min(-L.w,(1-l-alphaTape*L.w)/(dot(w,row.u.xyz*row.u.xyz)+alphaTape));
            L.w+=dl;
            [unroll]for(uint q=0;q<3;q++)P[id[q]].xyz+=w[q]*row.u[q]*(u/l)*dl;
        }
    }
    float mix=fabric.y/fabric.x;
    float3 alpha=(row.u.w/(hCloth()*hCloth()))/float3(fabric.x,fabric.z-mix*fabric.y,fabric.w);
    // Solve the three scalar material modes sequentially. Re-linearize each
    // one, also for a mould with zero compliance. In particular a stretched
    // triangle must not reuse the shear Jacobian from before the length solve.
    [unroll]for(uint mode=0;mode<3;mode++){
        float3 a=P[id.x].xyz,b=P[id.y].xyz,c=P[id.z].xyz;
        float3 u=(b-a)*row.u.y+(c-a)*row.u.z,v=(b-a)*row.v.y+(c-a)*row.v.z;
        float lu=length(u),lv=length(v);
        if(lu==0||lv==0)return;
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
            float dl=-(error+alpha[mode]*L[mode])/denom;
            L[mode]+=dl;
            [unroll]for(uint j=0;j<3;j++)P[id[j]].xyz+=w[j]*g[j]*dl;
        }
    }
}
void fold(Row row,float limit,inout float L){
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
    float alpha=row.u.y/(hCloth()*hCloth()),denom=alpha;
    [unroll]for(uint k=0;k<4;k++)denom+=P[id[k]].w*dot(g[k],g[k]);
    if(denom<=0)return;
    float dl=-(atan2(sin(angle),cos(angle))+alpha*L)/denom;
    L+=dl;
    [unroll]for(uint j=0;j<4;j++)P[id[j]].xyz+=P[id[j]].w*dl*g[j];
}
// A retained contact is an index into the animated skin, never a pin.
// It is valid only while the finite face still supports the prediction.
// The old barycentric anchor transports static friction with the skin.
bool retainedSkin(Particle a,float3 x,out Hit hit,bool trial=true){
    hit=(Hit)0;
    if(!a.supportFace)return false;
    uint face=a.supportFace-1;
    TriH t=triH[face];
    float3 u=t.oldA.xyz,v=t.oldB.xyz,w=t.oldC.xyz;
    float3 A=t.a.xyz,B=t.b.xyz,C=t.c.xyz;
    float3 oldN=cross(v-u,w-u),N=cross(B-A,C-A);
    if(!any(oldN)||!any(N))return false;
    float3 n=normalize(N);
    float depth=a.radius-dot(x-A,n);
    if(depth<=0||(!trial&&any(barycentric(x,A,B,C,N)<0)))return false;
    float3 bc=barycentric(a.p,u,v,w,oldN);
    if(any(bc<0))return false;
    uint4 src=sourceH[face];
    hit.ids=src.xyz+bases[src.w];
    hit.w=dot(bc*bc,float3(body[hit.ids.x].w,body[hit.ids.y].w,body[hit.ids.z].w));
    hit.n=n;hit.depth=depth;hit.part=src.w;hit.bary=bc;
    hit.move=(A-u)*bc.x+(B-v)*bc.y+(C-w)*bc.z+a.radius*(n-normalize(oldN));
    return true;
}
float verticalCapacity(float ny){
    return max(0.,ny+clothFriction*sqrt(saturate(1-ny*ny)));
}
// Static normal force from the current in-plane strain, in newtons.
// The dynamic multiplier alone vanishes at rest. Differentiate the same
// material energy as membrane(), including the circumferential tape.
float bearingForce(uint i,float4 fabric,Particle a){
    TriH face=triH[a.supportFace-1];
    float3 A=face.a.xyz,B=face.b.xyz,C=face.c.xyz;
    float3 N=cross(B-A,C-A);
    if(!any(N))return 0;
    float3 n=normalize(N);
    if(dot(a.p-A,n)>a.radius+a.radius)return 0;
    float3 force=0;
    for(uint k=adjacency[i];k<adjacency[i+1];k+=3){
        uint draw=adjacency[k+2];
        if(broken(draw))continue;
        ClothFace f=clothFaces[adjacency[adjacency[fabricH.y]+draw]];
        Row row=rows[f.row];
        if(row.u.w<=0)continue;
        uint j=f.ids.x==i?0:f.ids.y==i?1:2;
        float3 b=cloth[adjacency[k]].p-a.p,c=cloth[adjacency[k+1]].p-a.p;
        uint s=(j+1)%3,t=(j+2)%3;
        float3 u=b*row.u[s]+c*row.u[t],v=b*row.v[s]+c*row.v[t];
        float2 strain=max(0,float2(length(u),length(v))-1);
        float2 stress=fabric.xz*strain+fabric.y*strain.yx;
        if(row.ids.w&0x80000000u)stress.x+=fabric.x*control.w*strain.x;
        force-=(unitH(u,0)*stress.x*row.u[j]+unitH(v,0)*stress.y*row.v[j])/row.u.w;
    }
    return max(0.,-dot(force,n))*verticalCapacity(n.y);
}
[numthreads(256,1,1)]
void Textile(uint group:SV_GroupID,uint j:SV_GroupIndex){
    uint header=6*(layerH+group);
    uint begin=batches[header],middle=batches[header+1],end=batches[header+2];
    uint indices=batches[header+3],n=batches[header+4],part=batches[header+5];
    float4 fabric=part?bottomTensor:tensor;
    float limit=failure[part];
    float h=hCloth();
    // Static friction supports a connected patch, not just the mass
    // lumped at its few touching vertices. Resolve the common vertical
    // mode from the available pressure before solving relative motion.
    float gravity=layerH?0:physicsH.y;
    bool balanced=false;
    if(!layerH&&!clothTree.z){
        float4 load=0;
        for(uint i=j;i<n;i+=256){
            uint k=batches[indices+i];
            Particle a=cloth[k];
            load.x+=1/a.w;

            // Recovering rest must take up the actual momentum as well
            // as weight. Compare forces, not an elapsed time or speed cap.
            load.w+=length(a.v)/(a.w*h);
            float3 d=supportReference(k)-solverH[3*fabricH.y+k].xyz;
            if(dot(d,d)>a.radius*a.radius)load.z=1;
            if(a.supportFace){
                float capacity=solverH[2*fabricH.y+k].w;
                if(!restingCloth(k)){
                    capacity=max(capacity,bearingForce(k,fabric,a));
                    solverH[2*fabricH.y+k].w=capacity;
                }
                load.y+=capacity;
            }
        }
        P[j]=load;
        GroupMemoryBarrierWithGroupSync();
        [unroll]for(uint step=128;step;step>>=1){
            if(j<step)P[j]+=P[j+step];
            GroupMemoryBarrierWithGroupSync();
        }
        balanced=P[0].z==0&&P[0].x>0&&P[0].y>=P[0].x*gravity+P[0].w;
        if(P[0].x>0)gravity*=1-saturate(P[0].y/(gravity*P[0].x));
        GroupMemoryBarrierWithGroupSync();
    }
    if(layerH){
        if(!j)peakH=0;
        GroupMemoryBarrierWithGroupSync();
        bool active=false;
        for(uint i=j;i<n;i+=256)active|=!restingCloth(batches[indices+i]);
        if(WaveActiveAnyTrue(active)&&WaveIsFirstLane())InterlockedOr(peakH,1);
        GroupMemoryBarrierWithGroupSync();
        if(!peakH)return;
    }else{
        for(uint i=j;i<n;i+=256){
            uint k=batches[indices+i],slot=3*fabricH.y+k;
            if(balanced){
                solverH[slot].w=1;
                cloth[k].v=0;
            }else solverH[slot]=float4(supportReference(k),0);
        }
        if(balanced)return;
    }
    // Integrate exactly once. The seam solve resumes the same prediction.
    // Local coordinates preserve small corrections as Lara travels.
    for(uint i=j;i<n;i+=256){
        uint k=batches[indices+i];
        Particle a=cloth[k];
        float3 x=(a.p-positionH.xyz)+h*(a.v-float3(0,gravity*h,0));
        if(!layerH&&a.supportFace){
            Hit cached;
            if(retainedSkin(a,x+positionH.xyz,cached))x=a.p-positionH.xyz+cached.move;
        }
        P[i]=float4(x,layerH&&restingCloth(k)?0:a.w);
        solverH[k]=float4(x,a.radius);
        solverH[fabricH.y+k]=0;
    }
    float previous=3.402823466e+38F;
    uint sweep=0;
    [loop]for(;;){
        if(!j)peakH=0;
        AllMemoryBarrierWithGroupSync();
        [loop]for(uint c=begin;c<middle;c++){
            for(uint r=batches[c]+j;r<batches[c+1];r+=256){
                uint slot=4*fabricH.y+r;
                float4 L=sweep?solverH[slot]:0;
                membrane(rows[r],fabric,limit,L);
                solverH[slot]=L;
            }
            GroupMemoryBarrierWithGroupSync();
        }
        [loop]for(uint colour=middle;colour<end;colour++){
            for(uint t=batches[colour]+j;t<batches[colour+1];t+=256){
                uint slot=4*fabricH.y+t;
                float L=sweep?solverH[slot].x:0;
                fold(rows[t],limit,L);
                solverH[slot]=float4(L,0,0,0);
            }
            GroupMemoryBarrierWithGroupSync();
        }
        // Only the *net* change matters. A loaded waistband can have
        // large elastic and contact forces that cancel at equilibrium.
        float peak=0;
        for(uint i=j;i<n;i+=256){
            uint k=batches[indices+i];
            Particle a=cloth[k];
            float3 freeP=P[i].xyz-solverH[fabricH.y+k].xyz;
            float3 projected=freeP;
            Hit skin;
            if(P[i].w>0&&retainedSkin(a,freeP+positionH.xyz,skin)){
                Lambda L=(Lambda)0;
                support(projected,a.p-positionH.xyz,freeP,0,a.w,skin,L);
            }
            P[i].xyz=projected;
            solverH[fabricH.y+k]=float4(projected-freeP,0);
            float3 dp=projected-solverH[k].xyz;
            peak=max(peak,dot(dp,dp)/(a.radius*a.radius));
            solverH[k]=float4(projected,a.radius);
        }
        uint bits=WaveActiveMax(asuint(peak));
        if(WaveIsFirstLane())InterlockedMax(peakH,bits);
        GroupMemoryBarrierWithGroupSync();
        float residual=sqrt(asfloat(peakH));
        // Another sweep must still resolve at least one contact radius.
        // A stall carries forward to the next frame, without a time budget.
        bool done=!(residual>1&&previous-residual>1);
        previous=residual;
        sweep++;
        GroupMemoryBarrierWithGroupSync();
        if(done)break;
    }
    if(!j)InterlockedMax(eventsH[16+part],sweep);
    // Remove the trial support before the single reciprocal exchange.
    // Each lane owns the same vertices throughout the solve.
    for(uint i=j;i<n;i+=256){
        uint k=batches[indices+i];
        float3 freeP=P[i].xyz-solverH[fabricH.y+k].xyz;
        if(layerH&&restingCloth(k))continue;
        if(!layerH)solverH[2*fabricH.y+k]=float4(h*(cloth[k].v-float3(0,gravity*h,0)),0);
        cloth[k].v=(freeP-(cloth[k].p-positionH.xyz))/h;
    }
}
bool detached(uint i){
    if(failure[uint(i>=fabricH.z)]<=0)return false;
    [loop]for(uint k=adjacency[i];k<adjacency[i+1];k+=3)
        if(!broken(adjacency[k+2]))return false;
    return true;
}
[numthreads(64,1,1)]
void TextileContact(uint i:SV_DispatchThreadID){
    if(i>=fabricH.y)return;
    if(detached(i)){cloth[i].v=0;return;}
    bool sleeping=restingCloth(i);
    if(sleeping&&!(firstH.w&24))return;
    Particle a=cloth[i];
    float h=hCloth();
    float3 x=a.p+h*a.v,p=x;
    Contacts hits=(Contacts)0;
    // A tracked glove must always see the full swept path. Otherwise,
    // stay on the supporting face until the material lifts or slides off.
    bool reused=false;
    if(!(firstH.w&24))reused=retainedSkin(a,x,hits.skin,false);
    if(reused){
        hits.skinFace=a.supportFace;
        InterlockedAdd(eventsH[18],1);
    }else{
        float2 time=clothTree.z?float2(1,1):float2(0,1);
        queryH(hits,false,a.p,a.p,x,a.radius,time,i,0);
    }
    Lambda skin=(Lambda)0,hand=(Lambda)0,ground=(Lambda)0;
    support(p,a.p,x,0,a.w,hits.skin,skin);
    support(p,a.p,x,0,a.w,hits.glove,hand);
    Hit slab=floorHit(p,a.radius);
    support(p,a.p,p,0,a.w,slab,ground);
    float pressure=skin.normal;
    if(sleeping){
        if(hand.normal<=0)return;
        solverH[3*fabricH.y+i].w=0;
    }
    float3 travel=p-a.p;
    inelastic(travel,hits.skin,a.w,skin);inelastic(travel,hits.glove,a.w,hand);
    inelastic(travel,slab,a.w,ground);
    transmit(hits.skin,skin,h,9);transmit(hits.glove,hand,h,10);
    // Static friction carries the particle with its support, including
    // the skin's share of the impulse. Release on lift, slip or hand load.
    bool stick=skin.normal>0&&!skin.sliding&&hand.normal==0&&ground.normal==0;
    // A sliding point can still be supported. Recompute friction and
    // check both finite barycentrics before reusing this face.
    a.supportFace=pressure>0?hits.skinFace:0;
    float ny=hits.skin.n.y;
    solverH[2*fabricH.y+i].w=pressure*verticalCapacity(ny)/(h*h);
    if(stick)travel=hits.skin.move-hits.skin.w*(skin.normal*hits.skin.n+skin.tangent);
    // Do not turn stretch, seam mismatch or depenetration into kinetic
    // energy. Keep only the incoming displacement along the allowed path.
    float3 carrier=hand.normal>0?hits.glove.move:skin.normal>0?hits.skin.move:0;
    float3 rel=travel-carrier;
    float3 incoming=(sleeping?0:solverH[2*fabricH.y+i].xyz)-carrier;
    float l2=dot(rel,rel);
    if(!stick&&l2>0)travel=carrier+rel*saturate(dot(incoming,rel)/l2);
    if(!stick&&skin.normal>0&&hand.normal==0){
        float3 dv=travel-hits.skin.move;
        float3 tangent=dv-hits.skin.n*dot(dv,hits.skin.n);
        float speed=length(tangent);
        if(speed>0)travel-=tangent*saturate(max(0.,clothFriction*skin.normal-length(skin.tangent))*a.w/speed);
    }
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
    if(restingCloth(f.ids.x)&&restingCloth(f.ids.y)&&restingCloth(f.ids.z))return;
    float3 a=cloth[f.ids.x].p,b=cloth[f.ids.y].p,c=cloth[f.ids.z].p;
    float3 N=cross(b-a,c-a);
    if(!any(N))return;
    float3 n=normalize(N);
    float3 r=float3(cloth[f.ids.x].radius,cloth[f.ids.y].radius,cloth[f.ids.z].radius);
    float pad=max(r.x,max(r.y,r.z));
    float3 lo=min(a,min(b,c))-pad,hi=max(a,max(b,c))+pad;
    float lift=0,inward=0;
    uint k=1;
    [loop]while(k){
        BoxH box=boxH[k];
        if(any(hi<box.lo.xyz)||any(lo>box.hi.xyz)){k=nextH(k);continue;}
        if(k<countsH.x){k*=2;continue;}
        uint j=k-countsH.x;k=nextH(k);
        if(sourceH[j].w>=3)continue;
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
    if(restingCloth(i))return;
    float3 dp=0;
    [loop]for(uint j=adjacency[i];j<adjacency[i+1];j+=3){
        float3 gap=workH[adjacency[j+2]];
        float d=dot(gap,gap);
        if(d>0)dp+=gap*max(0.,1-dot(dp,gap)/d);
    }
    // Non-penetration drift correction. Actual momentum transfer is
    // already handled by TextileContact. Do not inject a launch velocity.
    cloth[i].p+=dp;
}
// Nonincident vertex/face contacts use the same load exchange as fibre/fabric.
// Both sides gather from a frozen textile configuration.
[numthreads(64,1,1)]
void TextilePairs(uint i:SV_DispatchThreadID){
    if(i>=fabricH.y||extentH.z<=0)return;
    if(detached(i)||restingCloth(i))return;
    Particle a=cloth[i];
    Contacts hits=(Contacts)0;
    queryH(hits,true,a.old,a.old,a.p,a.radius,float2(0,1),i,0);
    Lambda pair=(Lambda)0;
    float3 p=a.p;
    support(p,a.old,a.p,0,a.w,hits.fabric,pair);
    if(pair.normal>0){
        // A crease already interpenetrating at the start of the frame
        // needs separation but has no corresponding impact velocity.
        float3 total=pair.normal*hits.fabric.n+pair.tangent;
        float3 travel=p-a.old;
        inelastic(travel,hits.fabric,a.w,pair);
        float3 dynamicPart=pair.normal*hits.fabric.n+pair.tangent;
        float3 repair=total-dynamicPart;
        if(any(repair)){
            addForce(repairSlot(i),repair);
            [unroll]for(uint j=0;j<3;j++)
                addForce(repairSlot(hits.fabric.ids[j]-bases.w),-repair*hits.fabric.bary[j]);
        }
        if(pair.normal>0){
            transmit(hits.fabric,pair,extentH.z,11);
            addForce(bases.w+i,dynamicPart/extentH.z);
        }
    }
}
[numthreads(64,1,1)]
void ApplyLoads(uint i:SV_DispatchThreadID){
    if(i>=bases.w+fabricH.y)return;
    float dt=extentH.z;
    float3 impulse=forceAt(i);
    if(i<bases.w){
        Particle b=body[i];
        b.v+=b.w*impulse;
        b.p+=dt*b.w*impulse;
        b.old=posed(i)+b.p;
        body[i]=b;
        skinH[skinIndex(i)].p=b.old-positionH.xyz;
    }else{
        uint j=i-bases.w;
        Particle a=cloth[j];
        a.v+=a.w*impulse;
        // Exchange the impulse once over the same physical timestep.
        a.p+=a.w*(hCloth()*impulse+forceAt(repairSlot(j)));
        cloth[j]=a;
    }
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
