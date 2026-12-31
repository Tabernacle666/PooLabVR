#pragma once
// Shared by the recorder and DXC. All offsets are in bytes, all fields 32 bit.
#ifdef __cplusplus
namespace OASIS::Hair02::YTrace {
using uint=unsigned;
struct float3 {float x,y,z;};
struct float4 {float x,y,z,w;};
#endif
static const uint trackedNode=30479;
#ifdef __cplusplus
inline
#endif
uint trackedAt(uint nodes){
    // Follow the same guide and nearest material fraction at each resolution.
    return (trackedNode/38)*nodes+((trackedNode%38)*(nodes-1)+37/2)/37;
}
static const uint initial=0,gravityStep=1,warmStep=2,tilesStep=3,seamsStep=4,contactStep=5,liftStep=6,
    damageStep=7,foldImpulse=8,hairImpulse=9,trialStep=10,reverseSeams=11,reverseTiles=12,
    baseStep=13,driveStep=14,coupledStep=15,yarnStep=16,acceptedStep=17,stageCount=18;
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
    float4 floorModes; // floor stick, slide, stick->slide, slide->stick
};
static const uint guideBytes=96,sampleBytes=48,totalBytes=96;
#ifdef __cplusplus
static_assert(sizeof(GuideSample)==guideBytes && sizeof(ClothSample)==sampleBytes && sizeof(Totals)==totalBytes);
}
#endif
