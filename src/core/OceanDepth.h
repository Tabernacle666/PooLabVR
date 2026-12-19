#ifndef OASIS_OCEAN_DEPTH
#define OASIS_OCEAN_DEPTH
// Metres below the shared air/water interface. Join the old shallow
// shelf continuously to dry soil, preserving the 12 m optical profile.
#ifdef __cplusplus
namespace OASIS {
inline constexpr
#endif
float EarthFilmDepth(){return .14f;}
#ifdef __cplusplus
inline
#endif
float OceanDepth(float coast){
    if(coast<=0.f)return 0.f;
    if(coast>=100.f)return 12.f;
    if(coast<22.f)return .54f*(coast/22.f);
    float t=(coast-22.f)/78.f;
    return .54f+11.46f*t*t*(3.f-2.f*t);
}
#ifdef __cplusplus
}
#endif
#endif
