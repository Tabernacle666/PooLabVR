#ifndef OASIS_MEMBRANE_SHARED
#define OASIS_MEMBRANE_SHARED
// Canonical liquid film: original OASIS membrane equations.
// Surface coordinates are normalized to the support radius (sphere or disk).
float3 MembraneIdleGradient(float3 surface,float patternTime){
    const float3 driftA=float3(5.4f,3.1f,-3.9f);
    const float3 driftB=float3(-4.2f,6.5f,7.1f);
    float a,da,b,db;
    sincos(dot(surface,driftA)+patternTime*.53f,a,da);
    sincos(dot(surface,driftB)-patternTime*.37f,b,db);
    return .015f*da*driftA+.007f*db*driftB;
}
void MembraneHandRipple(float3 surface,float4 pulse,float duration,float strength,
                        inout float3 gradient,inout float crest){
    if(pulse.w<=0.f||pulse.w>=1.f+duration)return;
    const float age=pulse.w-1.f;
    const float travel=.016f+age*.55f;
    const float width=.038f+.036f*age;
    const float3 offset=surface-pulse.xyz;
    const float square=dot(offset,offset);
    const float farSide=travel+width,nearSide=max(0.f,travel-width);
    if(square<nearSide*nearSide||square>=farSide*farSide)return;
    const float distance=sqrt(square);
    const float local=(distance-travel)/width;
    const float shape=saturate(1.f-local*local);
    const float fade=1.f-age/duration;
    const float envelope=.55f*strength*fade*fade*shape;
    crest+=envelope*shape;
    gradient+=.019f*envelope*(1.f-5.f*local*local)*offset/(width*max(distance,.0001f));
}
void MembraneHandStroke(float3 surface,float4 start,float4 end,
                        inout float3 gradient,inout float crest){
    if(end.w<=0.f)return;
    const float3 segment=end.xyz-start.xyz;
    const float u=saturate(dot(surface-start.xyz,segment)/max(dot(segment,segment),1.e-5f));
    const float3 offset=surface-lerp(start.xyz,end.xyz,u);
    const float width=start.w*4.35f;
    const float distance2=dot(offset,offset)/(width*width);
    if(distance2>=1.f)return;
    const float wake=end.w*(.38f+.62f*u)*(1.f-distance2);
    crest+=wake*(.32f+.80f*distance2);
    gradient+=wake*(2.1f*distance2-1.f)*offset/width*.40f;
}
struct MembraneLiquid {
    float3 tangent;
    float facing,graze,rim,ridge,transmission;
    float3 glow;
};
MembraneLiquid MembraneLiquidOptics(float3 ray,float3 surface,float4 film,
                                   float opacity,float3 lamp){
    MembraneLiquid liquid;
    liquid.tangent=film.xyz-surface*dot(film.xyz,surface);
    const float3 normal=normalize(surface-liquid.tangent);
    liquid.facing=saturate(abs(dot(ray,normal)));
    liquid.graze=1.f-liquid.facing;
    liquid.rim=liquid.graze*liquid.graze;
    const float idleFacing=saturate(abs(dot(ray,surface)));
    const float idleGraze=1.f-idleFacing,idleRim=idleGraze*idleGraze;
    liquid.transmission=1.f-opacity*(1.f+.30f*idleRim);
    liquid.ridge=smoothstep(.04f,.28f,length(liquid.tangent));
    liquid.glow=lamp*(.018f+.12f*liquid.rim)*liquid.ridge;
    liquid.glow+=float3(.15f,.23f,.20f)*film.w*(.22f+.20f*liquid.rim);
    return liquid;
}
float2 MembraneLiquidShift(MembraneLiquid liquid,float3 surface,float2 uv,
                           float4x4 viewProjection,float strength,float pixels){
    const float3 bend=liquid.tangent*(1.4f+.9f*liquid.ridge)+surface*(.04f*liquid.graze);
    const float4 projected=mul(float4(bend,0.f),viewProjection);
    const float2 ndc=uv*float2(2.f,-2.f)+float2(-1.f,1.f);
    const float2 screenShift=(projected.xy-projected.w*ndc)*float2(.5f,-.5f);
    const float2 shift=screenShift*(7.f*strength);
    return pixels*shift*rsqrt(max(1.f,dot(shift,shift)));
}
#endif
