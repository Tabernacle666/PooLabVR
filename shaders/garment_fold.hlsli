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
    float angle=atan2(dot(e/l,cross(u,v)),dot(u,v));
    float error=angle-row.u.x;
    float diff=atan2(sin(error),cos(error));
    float weight=0;
    [unroll]for(uint k=0;k<4;k++)weight+=P[id[k]].w*dot(g[k],g[k]);
    if(weight<=0)return;
    // Enforce the caliper in this same angular solve.
    float bound=2*atan2(sqrt(min(uu,vv))/l,row.u.z);
    float dl=-diff/(weight+row.u.y/(clothStep()*clothStep()));
    dl=clamp(dl,(-bound-angle)/weight,(bound-angle)/weight);
    [unroll]for(uint j=0;j<4;j++)P[id[j]].xyz+=P[id[j]].w*dl*g[j];
}
