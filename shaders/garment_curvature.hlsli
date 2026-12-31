// Polygonal MinRad (Millett, Piatek & Rawdon, def. 2.5), applied to
// the section normal to the hinge. The tangent arc reaches the midpoint
// of the shorter projected side. 2R = min(height)/tan(|dihedral|/2).
// Use the *current* faces, including on a mould with nonzero rest angle.
struct FoldSection {
    float3 axis,u,v;
    float height2;
};
FoldSection sectionOf(float3 a,float3 b,float3 p,float3 q){
    float3 e=b-a,u=cross(e,p-a),v=cross(q-a,e);
    float ee=dot(e,e),uu=dot(u,u),vv=dot(v,v);
    FoldSection s=(FoldSection)0;
    if(min(ee,min(uu,vv))>0){
        s.axis=e*rsqrt(ee);
        s.u=u*rsqrt(uu);
        s.v=v*rsqrt(vv);
        s.height2=min(uu,vv)/ee;
    }
    return s;
}
// Zero for a regular admissible section or a collapsed face with no
// defined dihedral. For an obstructed fold rank the relative shortfall
// in squared radius, reserving a nonzero vote for exact equality.
uint foldViolation(FoldSection s,float thickness){
    if(s.height2==0)return 0;
    float3 sum=s.u+s.v,diff=s.u-s.v;
    float lhs=s.height2*dot(sum,sum),rhs=thickness*thickness*dot(diff,diff);
    if(lhs>rhs||rhs==0)return 0;
    return 1u+asuint((rhs-lhs)/rhs);
}
float3 turnDelta(float3 r,float3 axis,float angle){
    float sn,cs;
    sincos(angle,sn,cs);
    float3 tangent=cross(axis,r);
    return sn*tangent+(1-cs)*cross(axis,tangent);
}
// Unilateral angular stop. Keep both triangle metrics by rotating their
// free corners about the edge. Share the angle by inverse inertia, then
// remove the translation of the centre of mass. No elastic term here.
bool limitFold(float4 x[4],float thickness,out float3 dx[4]){
    [unroll]for(uint i=0;i<4;i++)dx[i]=0;
    float3 p=x[2].xyz-x[0].xyz,q=x[3].xyz-x[0].xyz;
    FoldSection s=sectionOf(x[0].xyz,x[1].xyz,x[2].xyz,x[3].xyz);
    if(!foldViolation(s,thickness))return false;
    float angle=atan2(dot(s.axis,cross(s.u,s.v)),dot(s.u,s.v));
    float bound=2*atan2(sqrt(s.height2),thickness);
    // Strictly inside the open interval, by one representable angle.
    float excess=sign(angle)*max(0.,abs(angle)-asfloat(asuint(bound)-1u));
    float3 u=cross(s.axis,p),v=cross(s.axis,q);
    float ip=dot(u,u)/x[2].w,iq=dot(v,v)/x[3].w;
    dx[2]=turnDelta(p,s.axis,excess*iq/(ip+iq));
    dx[3]=turnDelta(q,s.axis,-excess*ip/(ip+iq));
    float mass=1/x[0].w+1/x[1].w+1/x[2].w+1/x[3].w;
    float3 drift=(dx[2]/x[2].w+dx[3]/x[3].w)/mass;
    [unroll]for(uint j=0;j<4;j++)dx[j]-=drift;
    return true;
}
