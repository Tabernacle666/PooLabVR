// The scalar chord integral is also compiled by tools/test_smoke.cpp.
#ifdef __cplusplus
namespace OASIS::Smoke {
using std::min;
using std::max;
using std::sqrt;
using std::pow;
#endif
static float SmokeChord(float t,float q,float radius,float opacity,float limit){
    if(q>=1.f)return 1.f;
    float halfChord=radius*sqrt(1.f-q);
    float start=max(0.f,t-halfChord),endT=min(limit,t+halfChord);
    if(endT<=start)return 1.f;
    float u=max(0.f,(q-.18f)/.82f);
    float a=opacity*(1.f-u*u*(3.f-2.f*u));
    if(a>=1.f)return 0.f;
    return pow(max(0.f,1.f-a),min(1.f,(endT-start)/(2.f*halfChord)));
}
#ifdef __cplusplus
}
#else
// Translations are done in double precision per eye before this rotation.
float3 SmokeVector(float3 d){
    return float3(dot(d,smokeAxes[0].xyz),dot(d,smokeAxes[1].xyz),dot(d,smokeAxes[2].xyz));
}
bool SmokeBox(float3 o,float3 inv,float limit,uint k){
    float3 a=(smokeBounds[k].xyz-o)*inv,b=(smokeBounds[k+1].xyz-o)*inv;
    float3 nearT=min(a,b),farT=max(a,b);
    return max(0.f,max(nearT.x,max(nearT.y,nearT.z)))<min(limit,min(farT.x,min(farT.y,farT.z)));
}
// Same clipped chord, radial density profile and transmission for both paths.
// A saturated core is opaque even for an eye starting within that core.
float SmokeTransmission(float3 o,float3 d,float limit){
    uint count=(uint)smokeAxes[0].w;
    float3 inv=lerp(-1.f,1.f,step(0.f,d))/max(abs(d),1.e-8f);
    [branch]if(count==0||!SmokeBox(o,inv,limit,0))return 1.f;
    float trans=1.f;
    [loop]for(uint first=0;first<count;first+=8u){
        if(!SmokeBox(o,inv,limit,2u+first/4u))continue;
        [loop]for(uint j=first;j<min(count,first+8u);++j){
            float4 ball=smokeBalls[j];
            float3 v=ball.xyz-o;
            float t=dot(d,v);
            float3 offset=v-t*d;
            float q=dot(offset,offset)/(ball.w*ball.w);
            trans*=SmokeChord(t,q,ball.w,smokeAlpha[j/4u][j%4u],limit);
            if(trans==0.f)return 0.f;
        }
    }
    return trans;
}
#endif
