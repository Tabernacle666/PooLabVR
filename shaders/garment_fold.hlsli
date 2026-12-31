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
    float4 x[4];
    [unroll]for(uint j=0;j<4;j++){
        x[j]=P[id[j]];
        x[j].xyz+=x[j].w*dl*g[j];
    }
    float3 dx[4];
    limitFold(x,row.u.z,dx);
    [unroll]for(uint k=0;k<4;k++)P[id[k]].xyz=x[k].xyz+dx[k];
}
