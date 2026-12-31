// Same solver entry points, with stores for values that live only in registers.
#define LARA_TRACE
#define HairFinish RecordHairFinish
#define Textile RecordTextile
#define TextileContact RecordTextileContact
#define TextileCandidate RecordTextileCandidate
#define TextileYarn RecordTextileYarn
#define TextileCommit RecordTextileCommit
#include "hair02.hlsl"

// This observer never writes a simulation resource. The selected point is
// sampled at each writer. Between writers the report references that sample.
[numthreads(1,1,1)]
void TraceGuide(){
    uint i=trackedNode,stage=layerH;
    if(stage==guideStart)traceH.Store<GuideSample>(guideImpulse*guideBytes,(GuideSample)0);
    if(i>=countsH.z*HAIR_POINTS||(configH.x&&stage<guideSolve))return;
    uint g=i/HAIR_POINTS;
    NodeH a=storeH[i];
    GuideSample s=(GuideSample)0;
    s.p=a.p;s.velocity=a.velocity;s.plane=a.contact;s.gap=a.load;
    s.strands=population[g][firstbithigh(configH.z)-29];
    s.asleep=storeH[g*HAIR_POINTS].gate.w!=0;
    if(stage>=guidePredict&&extentH.z>0&&!configH.x)s.prediction=workH[i];
    if(stage>=guideSolve&&(extentH.z>0||configH.x)){
        FibreStep f=fibreStep[i];
        s.before=f.before;
        if(!s.asleep&&stage!=guideFinish)traceLoads(s,f.skin,f.hand,f.ground,f.fabric);
    }
    if(stage==guideFinish){
        GuideSample info=traceH.Load<GuideSample>(guideImpulse*guideBytes);
        s.modes=info.modes;s.normal=info.normal;s.carrier=info.carrier;
    }
    traceH.Store<GuideSample>(stage*guideBytes,s);
}
[numthreads(64,1,1)]
void TraceCloth(uint i:SV_DispatchThreadID){
    if(i>=fabricH.y)return;
    uint stage=layerH;
    Particle a=cloth[i];
    float h=extentH.z;
    ClothSample r=stateY(a.p,a.v);
    if(stage==initial){
        for(uint f=i;f<clothTree.y;f+=fabricH.y)traceH.Store(damageOffset(f),uint(broken(f)));
        if(h>0){
            float3 v=a.v-float3(0,physicsH.y*h,0);
            // Seam-only vertices have no writer in the first dispatch.
            ClothSample free=stateY(a.p+h*v,v);
            for(uint k=gravityStep;k<=seamsStep;k++)saveY(k,i,free);
        }
    }else if(stage==liftStep){
        r.repair=h>0?textileHit[i].lift:a.p-a.old;
        if(h>0)r.modes=traceH.Load<ClothSample>(sampleOffset(contactStep,i)).modes;
    }else if(stage==foldImpulse||stage==hairImpulse){
        // Pending momentum and clearance target, not an accepted velocity.
        r.modes=traceH.Load<ClothSample>(sampleOffset(contactStep,i)).modes;
        r.v+=a.w*forceAt(bases.w+i);
        r.repair=a.w*forceAt(repairSlot(i));
    }else{
        // Evaluate the retained planes only. No new search, no transmission.
        // This covers vertices absent from the reverse seam dispatch too.
        ClothSupport s=textileHit[i];
        Lambda skin,hand,ground;
        float3 trial=s.predicted+s.delta+h*a.w*forceAt(bases.w+i);
        float3 p=contactPoint(a,s,trial,skin,hand,ground);
        uint unused;
        float3 q=supportedPoint(a,s,a.w*forceAt(repairSlot(i)),p,unused);
        float3 travel=contactTravel(a,s,p,skin,hand,ground);
        // Report the position used to measure strain. Keep the clearance
        // vector available separately, including on the upper panel.
        traceContact(stage,i,physicalStrain(i)?p:q,clothTree.z?0:travel/h,q-p,s.skin,s.glove,skin,hand,ground);
        return;
    }
    saveY(stage,i,r);
}

// A missing seam pass inherits its previous state. HairFaces can change
// the active material rows but never moves a particle.
uint mappedStage(uint stage){
    if(stage==damageStep)return liftStep;
    if(stage==seamsStep&&!passH)return tilesStep;
    if(stage==reverseSeams&&!passH)return trialStep;
    if(stage==foldImpulse&&clothTree.z)return liftStep;
    return stage;
}
ClothSample sampleY(uint stage,uint i){
    return traceH.Load<ClothSample>(sampleOffset(mappedStage(stage),i));
}
bool lostY(uint stage,uint f){
    return stage<damageStep?traceH.Load(damageOffset(f))!=0:broken(f);
}
void measureMaterial(inout Totals result,uint stage,uint tile,uint lane){
    uint header=tile*6;
    uint begin=batches[batches[header]],middle=batches[batches[header+1]],end=batches[batches[header+2]];
    uint ids=batches[header+3],part=batches[header+5];
    float4 D=part?bottomTensor:tensor;
    for(uint k=begin+lane;k<end;k+=128){
        Row row=rows[k];
        if(k<middle){
            if(lostY(stage,uint(row.v.w))){result.extra.w+=1;continue;}
            if(row.u.w<=0)continue; // exact constraint, no finite elastic modulus
        }else if(row.u.y<=0||lostY(stage,uint(row.v.x))||lostY(stage,uint(row.v.y)))continue;
        float3 a=sampleY(stage,batches[ids+row.ids.x]).p;
        float3 e=sampleY(stage,batches[ids+row.ids.y]).p-a;
        float3 p=sampleY(stage,batches[ids+row.ids.z]).p-a;
        if(k<middle){
            float3 u=e*row.u.y+p*row.u.z,v=e*row.v.y+p*row.v.z;
            float x=length(u)-1,y=length(v)-1,z=dot(u,v);
            float area=.5/row.u.w;
            result.energy.z+=area*(D.x*x*x+2*D.y*x*y+D.z*y*y+D.w*z*z);
            result.extra.x+=area*tapeStiffness(row.ids.w)*max(x,0)*max(x,0);
        }else{
            float3 q=sampleY(stage,batches[ids+row.ids.w]).p-a;
            float3 u=cross(e,p),v=cross(q,e);
            if(!any(u)||!any(v)||!any(e))continue;
            float angle=atan2(dot(e/length(e),cross(u,v)),dot(u,v))-row.u.x;
            float bend=atan2(sin(angle),cos(angle));
            result.energy.w+=.5*bend*bend/row.u.y;
        }
    }
}
void mergePeak(inout Totals r,float4 peak,float4 ids){
    [unroll]for(uint j=0;j<4;j++)if(peak[j]>r.peak[j]){r.peak[j]=peak[j];r.ids[j]=ids[j];}
}
void measureMotion(inout Totals r,uint stage,uint part,uint lane){
    uint first=part?fabricH.z:0,end=part?fabricH.y:fabricH.z;
    uint prev=stage?stage-1:initial;
    if(stage==liftStep&&extentH.z==0)prev=initial;
    for(uint i=first+lane;i<end;i+=128){
        ClothSample a=sampleY(stage,i),b=sampleY(prev,i);
        float w=cloth[i].w;
        if(w<=0)continue;
        float3 dp=a.p-b.p,dv=a.v-b.v;
        r.energy.x+=.5*dot(a.v,a.v)/w;
        // Subtract at each vertex before summing to resolve small oscillations.
        r.energy.y+=physicsH.y*(a.p.y-sampleY(initial,i).p.y)/w;
        r.extra.yz+=float2(a.skinWork,a.handWork);
        mergePeak(r,float4(dot(a.repair,a.repair),dot(dp,dp),dot(dv,dv),.5*dot(dv,a.v+b.v)/w),float(i).xxxx);
        if(stage==coupledStep)b.modes=sampleY(reverseTiles,i).modes;
        uint3 modes=(a.modes>>uint3(0,2,4))&3,old=(b.modes>>uint3(0,2,4))&3;
        r.support+=float4(modes.x==2,modes.x==1,modes.y==2,modes.y==1);
        r.floorModes.xy+=float2(modes.z==2,modes.z==1);
        [unroll]for(uint j=0;j<3;j++){
            r.floorModes.z+=old[j]==2&&modes[j]==1;
            r.floorModes.w+=old[j]==1&&modes[j]==2;
        }
    }
}
groupshared Totals partialY[128];
[numthreads(128,1,1)]
void TraceReduce(uint3 group:SV_GroupID,uint lane:SV_GroupIndex){
    uint k=group.x,stage=group.y;
    if(extentH.z==0&&stage!=initial&&!(stage==liftStep&&clothTree.z))return;
    Totals r=(Totals)0;
    if(k<2)measureMotion(r,stage,k,lane);
    else measureMaterial(r,stage,k-2,lane);
    partialY[lane]=r;
    GroupMemoryBarrierWithGroupSync();
    for(uint width=64;width;width>>=1){
        if(lane<width){
            Totals b=partialY[lane+width];
            r.energy+=b.energy;r.extra+=b.extra;
            r.support+=b.support;r.floorModes+=b.floorModes;
            mergePeak(r,b.peak,b.ids);
            partialY[lane]=r;
        }
        GroupMemoryBarrierWithGroupSync();
    }
    if(!lane){
        if(k>=2)r.ids.x=float(batches[6*(k-2)+5]); // material tile owner
        uint index=stage*(2+layerH+passH)+k;
        traceH.Store<Totals>(damageOffset(clothTree.y)+index*totalBytes,r);
    }
}
