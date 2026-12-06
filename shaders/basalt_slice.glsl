// A section is the sheet swept by the laser between matched surface
// points. Edge completion extends that sheet towards its two silhouettes.
const float SliceCoverage=0.90;
const float SliceMinWidth=0.025;
shared uint sliceSamples[ContourCapacity];

vec3 rayMiddle(RimPoint point){
    return 0.5*(point.front.xyz+point.back.xyz);
}

vec3 raySpan(RimPoint point){
    return point.back.xyz-point.front.xyz;
}

bool estimateEdge(RimPoint edge,RimPoint inner,out vec3 tip,out float gap){
    vec3 step=rayMiddle(edge)-rayMiddle(inner);
    float stepLength=length(step);
    float edgeDepth2=dot(raySpan(edge),raySpan(edge));
    float innerDepth2=dot(raySpan(inner),raySpan(inner));
    float drop=innerDepth2-edgeDepth2;
    if(stepLength<0.001||drop<1e-6)return false;
    // At a rounded silhouette the square of the chord depth tends to zero.
    // Use the local slope only to estimate the short missing extension.
    gap=stepLength*edgeDepth2/drop;
    tip=rayMiddle(edge)+step*(gap/stepLength);
    return true;
}

void buildSlice(uint count,vec3 start,vec3 finish,vec4 pose,uint body,uint mask){
    uint slot=engraving.cutQueue.x%CutCapacity;
    engraving.cuts[slot].vertices[0]=vec4(start,1);
    for(uint i=0u;i<count;++i){
        RimPoint samplePoint=engraving.rim[sliceSamples[i]];
        engraving.cuts[slot].vertices[1u+i*2u]=vec4(samplePoint.front.xyz,1);
        engraving.cuts[slot].vertices[2u+i*2u]=vec4(samplePoint.back.xyz,1);
    }
    uint tail=1u+count*2u;
    engraving.cuts[slot].vertices[tail]=vec4(finish,1);
    uint outIndex=0u;
    engraving.cuts[slot].indices[outIndex++]=0u;
    engraving.cuts[slot].indices[outIndex++]=1u;
    engraving.cuts[slot].indices[outIndex++]=2u;
    for(uint i=1u;i<count;++i){
        uint a=1u+(i-1u)*2u,b=a+1u,c=a+2u,d=a+3u;
        engraving.cuts[slot].indices[outIndex++]=a;
        engraving.cuts[slot].indices[outIndex++]=c;
        engraving.cuts[slot].indices[outIndex++]=b;
        engraving.cuts[slot].indices[outIndex++]=b;
        engraving.cuts[slot].indices[outIndex++]=c;
        engraving.cuts[slot].indices[outIndex++]=d;
    }
    engraving.cuts[slot].indices[outIndex++]=tail-2u;
    engraving.cuts[slot].indices[outIndex++]=tail;
    engraving.cuts[slot].indices[outIndex++]=tail-1u;
    publishCut(slot,CutSlice,body,mask,tail+1u,outIndex,pose);
}

bool completeSlice(vec4 pose,uint body,uint mask){
    uint first=engraving.contourMeta.z,last=engraving.contourMeta.w;
    if(last<=first||engraving.contourMeta.y<5u||cutQueueFull())return false;
    RimPoint a=engraving.rim[first],b=engraving.rim[last];
    if(engraving.rim[first].front.w>0.025||
       engraving.contourLengths.x-engraving.rim[last].front.w>0.025)return false;
    vec3 frontTravel=b.front.xyz-a.front.xyz;
    vec3 backTravel=b.back.xyz-a.back.xyz;
    if(dot(frontTravel,backTravel)<=0.0)return false;
    vec3 sweep=rayMiddle(b)-rayMiddle(a);
    float width=length(sweep);
    if(width<SliceMinWidth)return false;
    vec3 across=sweep/width;
    if(width<0.60*engraving.contourLengths.x||
       length(frontTravel)<0.45*engraving.contourLengths.x)return false;

    uint count=0u;
    float peakDepth=0.0,progress=0.0;
    vec3 direction=raySpan(a)+raySpan(b);
    if(length(direction)<0.002)return false;
    vec3 aim=normalize(direction);
    for(uint i=first;i<=last;++i){
        RimPoint samplePoint=engraving.rim[i];
        if(samplePoint.back.w<=0.0)continue;
        vec3 span=raySpan(samplePoint);
        float depth=length(span);
        float distanceAcross=dot(rayMiddle(samplePoint)-rayMiddle(a),across);
        // A circular mark turns back, and a second object or change of
        // ray direction must not connect unrelated surface pieces.
        if(distanceAcross<progress-width*0.09||dot(span,aim)<0.72*depth)return false;
        if(count>0u&&distance(rayMiddle(samplePoint),rayMiddle(engraving.rim[sliceSamples[count-1u]]))>0.04)
            return false;
        progress=max(progress,distanceAcross);
        peakDepth=max(peakDepth,depth);
        sliceSamples[count++]=i;
    }
    if(peakDepth<0.008||length(raySpan(a))>0.62*peakDepth||length(raySpan(b))>0.62*peakDepth)
        return false;
    // The central ray must cross substantially deeper than either rim.
    // This stops a short scratch, even if the player releases the trigger.
    uint inset=max(1u,count/4u);
    vec3 start,finish;
    float startGap,finishGap;
    if(!estimateEdge(a,engraving.rim[sliceSamples[inset]],start,startGap)||
       !estimateEdge(b,engraving.rim[sliceSamples[count-1u-inset]],finish,finishGap))return false;
    if(width/(width+startGap+finishGap)<SliceCoverage||
       dot(rayMiddle(a)-start,across)<0.0||dot(finish-rayMiddle(b),across)<0.0)return false;

    // First live publication covers load-bearing yard sections. Keep the
    // original ray-swept sheet for both the exposed cap and the surface clip.
    vec3 sheetNormal=normalize(cross(sweep,aim));
    if(abs(sheetNormal.y)<0.60)return false;
    float height=0.5*(start.y+finish.y);
    vec4 section=vec4(height,0.5*(start.x+finish.x),0.5*(start.z+finish.z),float(count*6u));
    if(body<=2u){
        Prop prop=props[body-1u];
        if(engraving.yardSlots[body-1u]!=0u||height<=prop.low.y+0.035||height>=prop.high.y-0.035)return false;
        engraving.yardCut[body-1u]=section;
        engraving.yardSlots[body-1u]=engraving.cutQueue.x+1u;
    }else if(selectedTree!=INVALID&&engraving.treeSlot.x==0u){
        Instance tree=instances[selectedTree];
        // The first playable tree section is on the clear lower trunk.
        if(height<0.12||height>2.4)return false;
        engraving.treeCut=section;
        engraving.treeInfo=tree.transform;
        engraving.treeSlot=uvec4(engraving.cutQueue.x+1u,selectedTree,tree.data.y,tree.data.x);
    }else return false;
    buildSlice(count,start,finish,pose,body,mask);
    // Match the gap on the front and back of each rim to the same edge tip.
    vec3 normalA=a.frontNormal.xyz+a.backNormal.xyz;
    vec3 normalB=b.frontNormal.xyz+b.backNormal.xyz;
    normalA=length(normalA)>0.2?normalize(normalA):-across;
    normalB=length(normalB)>0.2?normalize(normalB):across;
    writeMark(a.front.xyz,start,a.frontNormal.xyz+normalA,pose,body,mask,0u);
    writeMark(a.back.xyz,start,a.backNormal.xyz+normalA,pose,body,mask,1u);
    writeMark(b.front.xyz,finish,b.frontNormal.xyz+normalB,pose,body,mask,0u);
    writeMark(b.back.xyz,finish,b.backNormal.xyz+normalB,pose,body,mask,1u);
    engraving.contour.w=1u;
    return true;
}
