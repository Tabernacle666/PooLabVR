#ifndef OASIS_PRAIRIE_WEAR
#define OASIS_PRAIRIE_WEAR
// Shared by technical soil, the terrain material and the grass transforms.
// Each lane contributes only the animals whose paths crossed this point.
// Re-evaluating the integral at the same time never adds a second passage.
#ifdef __cplusplus
#include <cmath>
#include <algorithm>
namespace OASIS::Lamar {
using std::sin;using std::cos;using std::floor;using std::abs;using std::min;using std::max;
using std::exp2;
#define PRAIRIE_FN inline
#else
#define PRAIRIE_FN
#endif
PRAIRIE_FN float PrairieWave(float x){
    return 7.6f*sin(.0061f*x)+3.2f*sin(.0124f*x+.53f);
}
PRAIRIE_FN float PrairieSlope(float x){
    return .04636f*cos(.0061f*x)+.03968f*cos(.0124f*x+.53f);
}
PRAIRIE_FN float PrairieLead(float band){
    return 42.f*sin(.39f*band)+19.f*sin(1.13f*band)+8.f*cos(.21f*band);
}
PRAIRIE_FN float PrairieStagger(float lane){
    return 6.3f*sin(lane*2.379f)+3.8f*cos(lane*4.13f);
}
// Compress and stretch neighbouring files independently along the run.
// At a block boundary the phase changes by at most 0.8 m, leaving clearance.
PRAIRIE_FN float PrairieSurge(float band,float row){
    return 4.f*sin(.024f*row+band*2.219f);
}
PRAIRIE_FN float PrairieDry(float x,float z){
    return min(1.f,max(0.f,.48f+.38f*sin(.037f*x+.021f*z)+.28f*cos(.067f*z-.019f*x)));
}
struct PrairieState {float passes,folded,work,bare;};
PRAIRIE_FN PrairieState PrairieAt(float x,float z,float time,float heads){
    PrairieState p;
    p.passes=0.f;p.folded=0.f;p.work=0.f;p.bare=0.f;
    float laneCoord=(z-PrairieWave(x))/3.1f;
    float lane=floor(laneCoord);
    if(time<=0.f||lane<0.f||lane>=min(heads,512.f))return p;
    float band=floor(lane/8.f);
    float startX=-118.f+PrairieLead(band)+PrairieStagger(lane-8.f*band);
    float rows=1.f+floor((heads-1.f-lane)/512.f);
    float initial=(startX-x)/6.4f;
    float leading=initial+time*1.875f;
    // Invert the smooth density field at both ends of the swept interval.
    initial+=PrairieSurge(band,initial)/6.4f;
    leading+=PrairieSurge(band,leading)/6.4f;
    // Integrate the fraction of a body that has passed. Clamp both ends
    // independently: no tracks ahead of the herd or behind its spawn.
    p.passes=max(0.f,min(rows,leading+.5f)-max(0.f,initial+.5f));
    if(p.passes<=0.f)return p;
    float shoulder=abs(laneCoord-lane-.5f)*2.f;
    float strength=1.f-shoulder*shoulder;
    float clumps=.5f+.25f*sin(x*1.19f+z*1.83f)+.25f*cos(x*.83f-z*3.73f);
    float traffic=p.passes*(.15f+.85f*strength);
    // A blade folds quickly. Its root survives much longer, especially
    // between paths or on dry ground. Work is in root fracture units.
    p.folded=1.f-exp2(-1.7f*traffic);
    p.work=traffic*(.003f+.048f*(1.f-PrairieDry(x,z)))*(.02f+1.98f*clumps*clumps);
    float damage=min(1.f,max(0.f,(p.work-.32f)/1.12f));
    p.bare=damage*damage*(3.f-2.f*damage);
    return p;
}
#undef PRAIRIE_FN
#ifdef __cplusplus
}
#endif
#endif
