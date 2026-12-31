// A single angular solve for bending and caliper. Rotate both faces
// about their common edge. No linearised stretch on a tight fold.
void fold(Row row,float limit){
    if(limit>0&&(broken(uint(row.v.x))||broken(uint(row.v.y))))return;
    uint4 id=row.ids;
    float4 a=P[id.x],b=P[id.y],c=P[id.z],d=P[id.w];
    FoldSection s=sectionOf(a.xyz,b.xyz,c.xyz,d.xyz);
    if(s.height2==0)return;
    float3 p=c.xyz-a.xyz,q=d.xyz-a.xyz;
    float3 u=cross(s.axis,p),v=cross(s.axis,q);
    float ip=c.w/dot(u,u),iq=d.w/dot(v,v);
    if(ip+iq<=0)return;
    float angle=atan2(dot(s.axis,cross(s.u,s.v)),dot(s.u,s.v));
    float compliance=row.u.y/(extentH.z*extentH.z);
    float move=(angle-row.u.x)*(ip+iq)/(ip+iq+compliance);
    float bound=2*atan2(sqrt(s.height2),row.u.z);
    bound=asfloat(asuint(bound)-1u);
    float delta=angle-clamp(angle-move,-bound,bound);
    float3 dp=turnDelta(p,s.axis,delta*ip/(ip+iq));
    float3 dq=turnDelta(q,s.axis,-delta*iq/(ip+iq));
    float3 drift=0;
    if(min(min(a.w,b.w),min(c.w,d.w))>0)
        drift=(dp/c.w+dq/d.w)/(1/a.w+1/b.w+1/c.w+1/d.w);
    P[id.x].xyz=a.xyz-drift;
    P[id.y].xyz=b.xyz-drift;
    P[id.z].xyz=c.xyz+dp-drift;
    P[id.w].xyz=d.xyz+dq-drift;
}
