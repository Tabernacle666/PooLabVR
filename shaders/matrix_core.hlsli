#ifndef OASIS_MATRIX_CORE
#define OASIS_MATRIX_CORE
#include "phosphor_glyphs.hlsli"
// Material class 16: opaque cut cap only. Metre UVs are local to the body.
uint MatrixHash(uint n){
    n^=n>>16u;n*=0x7feb352du;n^=n>>15u;n*=0x846ca68bu;return n^(n>>16u);
}
float MatrixInk(float2 uv,float phase){
    const float2 q=uv/float2(.006f,.009f);
    const int2 cell=int2(floor(q));
    const uint column=MatrixHash(asuint(cell.x));
    const uint phaseTick=uint(max(0.f,phase)*(4.f+float(column&7u)));
    const uint seed=MatrixHash(column^asuint(cell.y)^MatrixHash(phaseTick));
    const float rainBand=frac(float(cell.y)*.173f+phase*(.6f+float(column&3u)*.25f)+float(column&255u)/255.f);
    const float intensity=rainBand<.28f?0.f:rainBand>.93f?1.8f:.12f+.55f*rainBand;
    return intensity*Ink(48u+seed%10u,frac(q)*float2(6.f,8.f));
}
float3 MatrixCoreColor(float2 uv,float2 parallax,float time,float detail){
    const float deep=MatrixInk(uv+parallax+float2(.019f,.031f),time*.83f);
    const float nearInk=MatrixInk(uv+parallax*.22f,time);
    const float glyph=lerp(.13f,nearInk+.23f*deep,saturate(detail));
    return float3(.001f,.002f,.001f)+glyph*float3(.035f,1.15f,.17f);
}
#endif
