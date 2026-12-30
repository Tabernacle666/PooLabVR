// Small Steps XPBD, one colour sweep per substep. Each row has a fresh
// multiplier. Stretch / shear are in material axes, never in mesh edge axes.
groupshared float4 P[32768/16];
void membrane(Row row){
    if(failure.x>0&&broken(uint(row.v.w)))return;
    uint3 id=row.ids.xyz;
    float3 w=float3(P[id.x].w,P[id.y].w,P[id.z].w);
    float mix=tensor.y/tensor.x;
    float3 alpha=(row.u.w/(hCloth()*hCloth()))/float3(tensor.x,tensor.z-mix*tensor.y,tensor.w);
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
            [unroll]for(uint j=0;j<3;j++)P[id[j]].xyz-=w[j]*g[j]*(error/denom);
        }
    }
}
void fold(Row row){
    if(failure.x>0&&(broken(uint(row.v.x))||broken(uint(row.v.y))))return;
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
    float denom=row.u.y/(hCloth()*hCloth());
    [unroll]for(uint k=0;k<4;k++)denom+=P[id[k]].w*dot(g[k],g[k]);
    float dl=-atan2(sin(angle),cos(angle))/denom;
    [unroll]for(uint j=0;j<4;j++)P[id[j]].xyz+=P[id[j]].w*dl*g[j];
}
[numthreads(256,1,1)]
void Textile(uint part:SV_GroupID,uint j:SV_GroupIndex){
    uint base=part?fabricH.z:0,n=part?fabricH.y-base:fabricH.z;
    float h=hCloth();
    for(uint i=j;i<n;i+=256){
        Particle a=cloth[base+i];
        P[i]=float4(a.p+h*(a.v-float3(0,physicsH.y*h,0)),a.w);
    }
    GroupMemoryBarrierWithGroupSync();
    uint begin=batches[2*part],middle=batches[2*part+1],end=part?batches[layerH]:batches[2]-1;
    [loop]for(uint c=begin;c<middle;c++){
        for(uint r=batches[c]+j;r<batches[c+1];r+=256)membrane(rows[r]);
        GroupMemoryBarrierWithGroupSync();
    }
    [loop]for(uint colour=middle;colour<end;colour++){
        for(uint t=batches[colour]+j;t<batches[colour+1];t+=256)fold(rows[t]);
        GroupMemoryBarrierWithGroupSync();
    }
    for(uint i=j;i<n;i+=256)cloth[base+i].v=(P[i].xyz-cloth[base+i].p)/h;
}
bool detached(uint i){
    if(failure.x<=0)return false;
    [loop]for(uint k=adjacency[i];k<adjacency[i+1];k+=3)
        if(!broken(adjacency[k+2]))return false;
    return true;
}
[numthreads(64,1,1)]
void TextileContact(uint i:SV_DispatchThreadID){
    if(i>=fabricH.y)return;
    if(detached(i)){cloth[i].v=0;return;}
    Particle a=cloth[i];
    float h=hCloth();
    float3 x=a.p+h*a.v,p=x;
    Contacts hits=(Contacts)0;
    float2 time=clothTree.z?float2(1,1):float2(passH,passH+1)/fabricH.w;
    queryH(hits,false,a.p,a.p,x,a.radius,time,i);
    Lambda skin=(Lambda)0,hand=(Lambda)0,ground=(Lambda)0;
    support(p,a.p,x,0,a.w,hits.skin,skin);
    support(p,a.p,x,0,a.w,hits.glove,hand);
    Hit slab=floorHit(p,a.radius);
    support(p,a.p,p,0,a.w,slab,ground);
    float3 travel=p-a.p;
    inelastic(travel,hits.skin,a.w,skin);inelastic(travel,hits.glove,a.w,hand);
    inelastic(travel,slab,a.w,ground);
    transmit(hits.skin,skin,h,9);transmit(hits.glove,hand,h,10);
    // Static dressing has no incoming momentum. Only final equilibrium is kept.
    a.v=clothTree.z?0:travel/h;
    a.p=p;cloth[i]=a;
}
// Nonincident vertex/face contacts use the same load exchange as fibre/fabric.
// Both sides gather from a frozen textile configuration.
[numthreads(64,1,1)]
void TextilePairs(uint i:SV_DispatchThreadID){
    if(i>=fabricH.y||extentH.z<=0)return;
    if(detached(i))return;
    Particle a=cloth[i];
    Contacts hits=(Contacts)0;
    queryH(hits,true,a.old,a.old,a.p,a.radius,float2(0,1),i);
    Lambda pair=(Lambda)0;
    float3 p=a.p;
    support(p,a.old,a.p,0,a.w,hits.fabric,pair);
    if(pair.normal>0){
        transmit(hits.fabric,pair,extentH.z,11);
        addForce(bases.w+i,(pair.normal*hits.fabric.n+pair.tangent)/extentH.z);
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
        // The load arrives at the final textile substep. Transport over that
        // substep only. Momentum carries into the next membrane solve.
        a.p+=hCloth()*a.w*impulse;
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
    uint triangles=1;
    [unroll]for(uint k=0;k<3;k++){
        uint a=f.ids[k],b=f.ids[(k+1)%3];
        float3 p=cloth[a].p,q=cloth[b].p,n=cloth[a].old,m=cloth[b].old;
        float3 d=q-p;
        bool split=control.w==2||(control.w==1&&dot(d,d)>f.rest[k]*f.rest[k]);
        if(hole){p=cloth[f.ids.x].p;split=false;}
        SkinH corner=skinH[start+k];
        corner.p=p-positionH.xyz;
        corner.n=n;
        skinH[start+k]=corner;
        SkinH mid=corner;
        if(split){
            // Cubic Hermite midpoint using edge tangents projected onto
            // the two endpoint tangent planes. Same result in either order.
            mid.p=(p+q)*.5+(dot(d,m)*m-dot(d,n)*n)/8-positionH.xyz;
            mid.n=unitH(n+m,n);
            mid.uv=skinH[start+k+3].uv;
            triangles++;
        }
        skinH[start+k+3]=mid;
    }
    if(hole)InterlockedAdd(eventsH[13],1);
    else InterlockedAdd(eventsH[12],triangles);
}
