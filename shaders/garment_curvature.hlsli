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
float3 turnDelta(float3 r,float3 axis,float angle){
    float sn,cs;
    sincos(angle,sn,cs);
    float3 tangent=cross(axis,r);
    return sn*tangent+(1-cs)*cross(axis,tangent);
}
