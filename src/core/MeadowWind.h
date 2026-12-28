#ifndef OASIS_MEADOW_WIND
#define OASIS_MEADOW_WIND
// Shared by PTLAS, the ray hit normal and the stand sampling calculation.
// Two advected scales like the layered gusts described by Sucker Punch
// (PlayStation Blog, Jan 2021). Retain the prairie wave numbers, bend
// amplitudes and response rates, but discard the periodic oscillators.
#ifdef __cplusplus
#include <cmath>
#include <cstdint>
namespace OASIS::Forest::Grass {
using uint=uint32_t;
using std::floor;
#define MEADOW_FN inline
#define MEADOW_CONST inline constexpr
#else
#define MEADOW_FN
#define MEADOW_CONST static const
#endif
MEADOW_CONST float MeadowShort=.29f;
MEADOW_FN float MeadowHash(int x,int z){
    uint h=uint(x)*0x9e3779b9u^uint(z)*0x85ebca6bu;
    h^=h>>16;h*=0x7feb352du;h^=h>>15;h*=0x846ca68bu;h^=h>>16;
    return float(h&0x00ffffffu)/16777215.f;
}
MEADOW_FN float MeadowNoise(float x,float z){
    int i=int(floor(x)),j=int(floor(z));
    float a=x-float(i),b=z-float(j);
    a=a*a*(3.f-2.f*a);b=b*b*(3.f-2.f*b);
    float l=MeadowHash(i,j),r=MeadowHash(i,j+1);
    l+=(MeadowHash(i+1,j)-l)*a;
    r+=(MeadowHash(i+1,j+1)-r)*a;
    return l+(r-l)*b;
}
struct MeadowBend {float along,across;};
MEADOW_FN MeadowBend MeadowAt(float x,float z,float time,float height){
    // The two response times scale with stem height (metres, relative
    // to the one metre source). Spatial retardation needs no frame history.
    // Five m/s is the transport speed used in WeatherField.h.
    float u=x-5.f*(time-height/1.86f);
    float gust=MeadowNoise(.094f*u+.056f*z,.094f*z-.056f*u);
    float v=x-5.f*(time-height/3.7f);
    float ripple=MeadowNoise(MeadowShort*v,MeadowShort*z+gust);
    MeadowBend b;
    // Pressure increases with speed squared. Waves pass downstream;
    // the crosswind changes direction without reversing the mean flow.
    b.along=.19f*gust+.14f*gust*gust+.084f*ripple*ripple;
    b.across=.084f*(2.f*ripple-1.f)*gust;
    return b;
}
#ifdef __cplusplus
}
#else
float3 MeadowAxis(float3 up,float3 east,float3 north,MeadowBend bend){
    float3 drift=east*bend.along+north*bend.across;
    return normalize(up+(drift-up*dot(drift,up)));
}
#endif
#undef MEADOW_CONST
#undef MEADOW_FN
#endif
