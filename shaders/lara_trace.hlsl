// Same solver entry points, with stores for values that live only in registers.
#define LARA_TRACE
#define TextileContact RecordTextileContact
#include "hair02.hlsl"

[numthreads(64,1,1)]
void TraceCloth(uint i:SV_DispatchThreadID){
    if(i>=fabricH.y)return;
    uint stage=layerH;
    Particle a=cloth[i];
    float h=extentH.z;
    ClothSample r=stateY(a.p,a.v);
    if(stage==initial){
        r.modes=a.skinLoad<0?1u:a.skinLoad>0?2u:0u;
        for(uint f=i;f<clothTree.y;f+=fabricH.y)traceH.Store(damageOffset(f),uint(broken(f)));
        if(h>0)saveY(gravityStep,i,stateY(workH[i],a.v-float3(0,physicsH.y*h,0)));
    }else if(stage<=seamsStep){
        r=stateY(workH[i],(workH[i]-a.p)/h);
    }else{
        ClothSample hit=traceH.Load<ClothSample>(sampleOffset(contactStep,i));
        r.modes=hit.modes;
        r.skinWork=hit.skinWork;
        r.handWork=hit.handWork;
        r.repair=a.p-traceH.Load<ClothSample>(sampleOffset(initial,i)).p-h*a.v;
    }
    saveY(stage,i,r);
}

// HairFaces only changes damage. A missing dispatch inherits the state
// actually used by the next stage, including the first active dressing.
uint mappedStage(uint stage){
    if(stage==damageStep)stage=liftStep;
    if(stage==liftStep&&clothTree.z)return contactStep;
    if(stage==seamsStep&&!passH)return tilesStep;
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
            if(!closedTape(row.ids.w))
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
// Each loop owns one reduction group per snapshot, only during Y. Store
// signed strain integral, rest area and break flag
// in the temporary energy vector. None of these are membrane contributions.
void measureLoop(inout Totals r,uint stage,uint header,uint lane){
    uint count=batches[header];
    for(uint j=lane;j<count;j+=128){
        uint f=batches[header+1+j];
        if(lostY(stage,f)){r.energy.w=1;continue;}
        uint at=tapeElement(f);
        Row row=rows[batches[at+3]];
        float e=length(alongTape(sampleY(stage,batches[at]).p,sampleY(stage,batches[at+1]).p,
                              sampleY(stage,batches[at+2]).p,row))-1;
        r.energy.xy+=tapeArea(row)*float2(e,1);
    }
}
void mergePeak(inout Totals r,float4 peak,float4 ids){
    [unroll]for(uint j=0;j<4;j++)if(peak[j]>r.peak[j]){r.peak[j]=peak[j];r.ids[j]=ids[j];}
}
void measureMotion(inout Totals r,uint stage,uint part,uint lane){
    uint first=part?fabricH.z:0,end=part?fabricH.y:fabricH.z;
    uint prev=stage?stage-1:initial;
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
        uint3 modes=(a.modes>>uint3(0,2,4))&3;
        r.support+=float4(modes.x==2,modes.x==1,modes.y==2,modes.y==1);
        r.floorModes.xy+=float2(modes.z==2,modes.z==1);
        if(stage==contactStep){
            uint prior=sampleY(initial,i).modes;
            r.floorModes.z+=prior==2&&modes.x==1;
            r.floorModes.w+=prior==1&&modes.x==2;
        }
    }
}
groupshared Totals partialY[128];
[numthreads(128,1,1)]
void TraceReduce(uint3 group:SV_GroupID,uint lane:SV_GroupIndex){
    uint k=group.x,stage=group.y;
    if(extentH.z==0&&stage!=initial)return;
    Totals r=(Totals)0;
    uint firstLoop=2+layerH+passH;
    if(k<2)measureMotion(r,stage,k,lane);
    else if(k<firstLoop)measureMaterial(r,stage,k-2,lane);
    else measureLoop(r,stage,tapeHeader(k-firstLoop),lane);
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
        if(k>=firstLoop){
            uint header=tapeHeader(k-firstLoop);
            r.ids.x=float(batches[tapeElement(batches[header+1])]>=fabricH.z);
            float pos=max(0.,r.energy.x);
            float integral=0;
            if(r.energy.w==0&&r.energy.y>0){
                integral=pos*pos/r.energy.y;
                r.ids.y=1; // one intact loop, including when slack
                r.ids.z=control.w*pos/r.energy.y; // tension per width (N/m)
            }
            // Loop summaries have no per-vertex peaks.
            if(stage==loopStep)r.peak.xyz=workH[loopReport(k-firstLoop)];
            r.extra.x=.5*control.w*integral;
            r.energy=0;
        }else if(k>=2)r.ids.x=float(batches[6*(k-2)+5]);
        uint index=stage*(firstLoop+batches[loopTableH])+k;
        traceH.Store<Totals>(damageOffset(clothTree.y)+index*totalBytes,r);
    }
}
