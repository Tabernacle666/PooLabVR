// Only included by the recording variants. u9 is free after PredictSkin
// initializes the indirect draw and before HairCull consumes that list.
#include "../src/core/LaraTraceLayout.h"
RWByteAddressBuffer traceH:register(u9);
uint sampleOffset(uint stage,uint i){return guideCount*guideBytes+(stage*fabricH.y+i)*sampleBytes;}
uint damageOffset(uint i){return sampleOffset(stageCount,0)+4*i;}
uint traceMode(Lambda a){return a.normal>0?(a.sliding?1:2):0;}
uint traceModes(Lambda skin,Lambda hand,Lambda ground,Lambda fabric){
    return traceMode(skin)|(traceMode(hand)<<2)|(traceMode(ground)<<4)|(traceMode(fabric)<<6);
}
ClothSample stateY(float3 p,float3 v){
    ClothSample s=(ClothSample)0;s.p=p;s.v=v;return s;
}
void saveY(uint stage,uint i,ClothSample s){traceH.Store<ClothSample>(sampleOffset(stage,i),s);}
void traceContact(uint stage,uint i,float3 p,float3 v,float3 repair,Hit a,Hit b,Lambda skin,Lambda hand,Lambda ground){
    ClothSample s=stateY(p,v);
    s.modes=traceModes(skin,hand,ground,(Lambda)0);
    float h=extentH.z;
    s.skinWork=dot(loadVector(a,skin),a.move)/(h*h);
    s.handWork=dot(loadVector(b,hand),b.move)/(h*h);
    s.repair=repair;
    saveY(stage,i,s);
}
void traceLoads(inout GuideSample s,Lambda skin,Lambda hand,Lambda ground,Lambda fabric){
    s.modes=traceModes(skin,hand,ground,fabric);
    s.normal=float4(skin.normal,hand.normal,ground.normal,fabric.normal);
}
