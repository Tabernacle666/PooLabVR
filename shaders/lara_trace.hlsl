// Same solver entry points, with stores for values that live only in registers.
#define LARA_TRACE
#define HairFinish RecordHairFinish
#include "hair02.hlsl"

// This observer never writes a simulation resource. The selected point is
// sampled at each writer. Between writers the report references that sample.
[numthreads(1,1,1)]
void TraceGuide(){
    uint stage=layerH;
    uint nodes=stage<guideSolve?groom.w:HAIR_POINTS;
    uint i=trackedAt(nodes);
    if(stage==guideStart)traceH.Store<GuideSample>(guideImpulse*guideBytes,(GuideSample)0);
    if(i>=countsH.z*nodes||((configH.x||guideTransfer())&&stage<guideSolve))return;
    uint g=i/nodes;
    NodeH a=storeH[i];
    GuideSample s=(GuideSample)0;
    s.p=a.p;s.velocity=a.velocity;s.plane=a.contact;s.gap=a.load;
    s.strands=population[g][firstbithigh(configH.z)-29];
    s.asleep=storeH[g*nodes].gate.w!=0;
    if(stage>=guidePredict&&extentH.z>0&&!configH.x)s.prediction=workH[trackedAt(HAIR_POINTS)];
    if(stage>=guideSolve&&(extentH.z>0||configH.x)){
        FibreStep f=fibreStep[i];
        s.before=f.before;
        if(!s.asleep&&stage!=guideFinish)traceLoads(s,f.skin,f.hand,f.ground,(Lambda)0);
    }
    if(stage==guideFinish){
        GuideSample info=traceH.Load<GuideSample>(guideImpulse*guideBytes);
        s.modes=info.modes;s.normal=info.normal;s.carrier=info.carrier;
    }
    traceH.Store<GuideSample>(stage*guideBytes,s);
}
