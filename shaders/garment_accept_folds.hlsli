// The same hinge can straddle prediction tiles. Vertex ids here are local
// to the whole piece, packed in pairs by FabricData before tile remapping.
uint4 foldIds(uint at,uint first){
    uint a=batches[at],b=batches[at+1];
    return first+uint4(a&65535u,a>>16,b&65535u,b>>16);
}
bool tornFold(uint at,uint part){
    return failure[part]>0&&(broken(batches[at+3])||broken(batches[at+4]));
}
// A hinge constrains only relative geometry. Always use the current
// contact solution, including at seams. Never rewind world positions,
// velocities or friction anchors to resolve a neighbouring fold.
void acceptFolds(uint part,uint lane,uint first){
    uint header=passH+batches[passH+2+part],colors=batches[header];
    uint begin=passH+batches[header+1],last=passH+batches[header+1+colors];
    const uint stride=5; // two index pairs, caliper, two damage indices
    uint previous=~0u;
    [loop]while(true){
        // The last sewing colour can disturb an earlier hinge. Recheck
        // the shared result and continue only while the worst violation
        // decreases. A blocked contact must not lock the layer in space.
        uint worst=0;
        for(uint at=begin+stride*lane;at<last;at+=stride*256){
            if(tornFold(at,part))continue;
            uint4 id=foldIds(at,first);
            float3 p[4];
            [unroll]for(uint j=0;j<4;j++)p[j]=drawPoint(id[j],first).xyz;
            FoldSection s=sectionOf(p[0],p[1],p[2],p[3]);
            worst=max(worst,foldViolation(s,asfloat(batches[at+2])));
        }
        if(worst)InterlockedMax(drawPeak,worst);
        AllMemoryBarrierWithGroupSync();
        if(lane==0){
            drawAgain=drawPeak>0&&drawPeak<previous?1u:0u;
            previous=drawPeak;
            drawPeak=0;
        }
        GroupMemoryBarrierWithGroupSync();
        if(!drawAgain)break;
        // Reopen only obstructed hinges, in disjoint sewing colours.
        // The support law owns the admissible part of each displacement.
        for(uint c=0;c<colors;c++){
            uint h=header+1+c;
            for(uint at=passH+batches[h]+stride*lane;at<passH+batches[h+1];at+=stride*256){
                if(tornFold(at,part))continue;
                uint4 id=foldIds(at,first);
                float4 x[4];
                [unroll]for(uint j=0;j<4;j++)x[j]=drawPoint(id[j],first);
                float3 dx[4];
                if(!limitFold(x,asfloat(batches[at+2]),dx))continue;
                [unroll]for(uint k=0;k<4;k++){
                    float3 pull=yarnDirection(id[k],x[k].xyz,dx[k],false);
                    if(any(pull)){
                        x[k].xyz=yarnContact(id[k],pull);
                        putDrawPoint(id[k],first,x[k]);
                    }
                }
            }
            AllMemoryBarrierWithGroupSync();
        }
    }
}
