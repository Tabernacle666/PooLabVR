#pragma once
// Shared by the recorder and DXC. All offsets are in bytes, all fields 32 bit.
#ifdef __cplusplus
namespace OASIS::Hair02::YTrace {
using uint=unsigned;
struct float3 {float x,y,z;};
struct float4 {float x,y,z,w;};
#endif
static const uint trackedNode=30479;
static const uint initial=0,gravityStep=1,tilesStep=2,seamsStep=3,contactStep=4,
    liftStep=5,damageStep=6,acceptedStep=7,stageCount=8;
// Initial, then [gravity, tiles, seams, contact] for every internal
// interval, then panel lift, damage and finish once for the frame.
static const uint localStages=contactStep-gravityStep+1;
static inline uint stepIndex(uint kind,uint step){return kind+step*localStages;}
static inline uint tailStage(uint kind,uint steps){return kind+(steps?steps-1:0)*localStages;}
static inline uint traceStages(uint steps){return steps?tailStage(stageCount,steps):1;}
static inline uint stageKind(uint index,uint steps){
    if(index==initial)return initial;
    uint tail=tailStage(liftStep,steps);
    return index<tail?gravityStep+(index-gravityStep)%localStages:liftStep+(index-tail);
}
static const uint guideStart=0,guidePredict=1,guideSolve=2,guideProject=3,guideFinish=4,guideImpulse=5,guideCount=6;
struct GuideSample {
    float3 p;uint plane;
    float3 velocity;float gap;
    float3 before;uint asleep;
    float3 prediction;uint modes;
    float4 normal;
    float3 carrier;uint strands;
};
struct ClothSample {
    float3 p,v;
    uint modes;
    float skinWork,handWork;
    float3 repair;
};
struct Totals {
    float4 energy; // kinetic, gravity relative to Dress, membrane, bending
    float4 extra;  // tape, work of skin and glove, broken triangle count
    float4 peak;   // squared repair, displacement, velocity change, kinetic gain
    float4 ids;
    float4 support; // skin stick, slide, glove stick, slide
    float4 floorModes; // floor stick/slide, skin stick->slide and slide->stick
};
static const uint guideBytes=96,sampleBytes=48,totalBytes=96;
#ifdef __cplusplus
static_assert(sizeof(GuideSample)==guideBytes && sizeof(ClothSample)==sampleBytes && sizeof(Totals)==totalBytes);
}
#endif
