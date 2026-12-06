// A cut owns one ordered list of ray samples. A and B at index i are
// correspondences, even if a later stroke resumes from the opposite face.
const float CloseDistance=0.003;
const float ResumeDistance=0.008;
const float MaxStep=0.065;
const float MinPerimeter=0.045;
// Only the workgroup leader edits these after the hit reduction.
shared uint rimLinks[ContourCapacity];
shared uint rimCaps[6u*ContourCapacity];

float completion(float lengthOnSurface,vec3 from,vec3 to){
    return lengthOnSurface/(lengthOnSurface+distance(from,to));
}

vec2 projectPoint(vec3 p,uint axis){
    if(axis==0u)return p.yz;
    return axis==1u?p.zx:p.xy;
}

vec3 contourPoint(uint index,bool reverseFace){
    return reverseFace?engraving.rim[index].back.xyz:engraving.rim[index].front.xyz;
}

float cross2(vec2 a,vec2 b){return a.x*b.y-a.y*b.x;}

bool crosses(vec2 a,vec2 b,vec2 c,vec2 d){
    return cross2(b-a,c-a)*cross2(b-a,d-a)<0.0 &&
           cross2(d-c,a-c)*cross2(d-c,b-c)<0.0;
}

// Project only for ear selection. The triangle vertices stay on the
// respective 3D rim. Reject an ambiguous or self-crossed projection.
bool capRim(uint count,bool rear,uint offset){
    vec3 area=vec3(0);
    vec3 origin=contourPoint(0u,rear);
    for(uint i=1u;i+1u<count;++i)
        area+=cross(contourPoint(i,rear)-origin,contourPoint(i+1u,rear)-origin);
    vec3 magnitude=abs(area);
    uint axis=magnitude.x>magnitude.y?(magnitude.x>magnitude.z?0u:2u):(magnitude.y>magnitude.z?1u:2u);
    if(magnitude[axis]<1e-5)return false;
    float orientation=sign(area[axis]);
    for(uint i=0u;i<count;++i){
        rimLinks[i]=(i+1u)%count;
        vec2 a=projectPoint(contourPoint(i,rear),axis);
        vec2 b=projectPoint(contourPoint(rimLinks[i],rear),axis);
        for(uint j=i+2u;j<count;++j){
            if(i==0u&&j+1u==count)continue;
            vec2 c=projectPoint(contourPoint(j,rear),axis);
            vec2 d=projectPoint(contourPoint((j+1u)%count,rear),axis);
            if(crosses(a,b,c,d))return false;
        }
    }

    uint left=count,previous=0u,misses=0u;
    uint base=rear?count:0u;
    while(left>2u){
        uint current=rimLinks[previous],next=rimLinks[current];
        vec2 a=projectPoint(contourPoint(previous,rear),axis);
        vec2 b=projectPoint(contourPoint(current,rear),axis);
        vec2 c=projectPoint(contourPoint(next,rear),axis);
        bool ear=cross2(b-a,c-a)*orientation>1e-8;
        for(uint k=rimLinks[next];ear&&k!=previous;k=rimLinks[k]){
            vec2 p=projectPoint(contourPoint(k,rear),axis);
            ear=min(min(cross2(b-a,p-a),cross2(c-b,p-b))*orientation,
                    cross2(a-c,p-c)*orientation)<-1e-8;
        }
        if(ear){
            rimCaps[offset++]=base+previous;
            rimCaps[offset++]=base+(rear?current:next);
            rimCaps[offset++]=base+(rear?next:current);
            rimLinks[previous]=next;
            --left;
            misses=0u;
        }else{
            if(++misses>=left)return false;
            previous=current;
        }
    }
    return true;
}

bool buildRimMesh(uint count,vec4 pose,uint body,uint mask){
    // Cap B winds opposite cap A. The lateral triangles share rim indices.
    uint slot=engraving.cutQueue.x%CutCapacity;
    if(!capRim(count,false,0u)||!capRim(count,true,3u*(count-2u)))return false;
    uint write=6u*(count-2u);
    for(uint i=0u;i<write;++i)engraving.cuts[slot].indices[i]=rimCaps[i];
    for(uint i=0u;i<count;++i){
        uint j=(i+1u)%count;
        engraving.cuts[slot].vertices[i]=vec4(engraving.rim[i].front.xyz,1);
        engraving.cuts[slot].vertices[count+i]=vec4(engraving.rim[i].back.xyz,1);
        engraving.cuts[slot].indices[write++]=i;
        engraving.cuts[slot].indices[write++]=j;
        engraving.cuts[slot].indices[write++]=count+j;
        engraving.cuts[slot].indices[write++]=i;
        engraving.cuts[slot].indices[write++]=count+j;
        engraving.cuts[slot].indices[write++]=count+i;
    }
    publishCut(slot,CutVolume,body,mask,2u*count,write,pose);
    return true;
}

void completeRim(vec4 pose,uint body,uint mask){
    uint count=engraving.contour.x;
    if(count<6u||engraving.contourLengths.x<MinPerimeter||engraving.contourMeta.y<3u||cutQueueFull())return;
    vec3 a0=engraving.rim[0].front.xyz;
    vec3 a1=engraving.rim[count-1u].front.xyz;
    // The measured counterpart can be shorter. Estimate its completeness
    // using only observed edges and the projected bridge across missing rays.
    uint begin=engraving.contourMeta.z,end=engraving.contourMeta.w;
    vec3 b0=engraving.rim[begin].back.xyz,b1=engraving.rim[end].back.xyz;
    float lengthA=engraving.contourLengths.x,lengthB=engraving.contourLengths.y;
    float unmeasuredEnds=engraving.rim[begin].front.w+lengthA-engraving.rim[end].front.w;
    float gapB=engraving.contourLengths.z+distance(b0,b1)+max(unmeasuredEnds,0.0);
    bool closedA=distance(a0,a1)<=CloseDistance;
    bool closedB=begin==0u&&end+1u==count&&engraving.contourLengths.z==0.0&&distance(b0,b1)<=CloseDistance;
    bool nearA=completion(lengthA,a0,a1)>0.9;
    bool nearB=lengthB>9.0*gapB;
    if(!(closedA||closedB||(nearA&&nearB)))return;
    if(shot.origin.w-engraving.contourLengths.w<0.09)return;
    engraving.contourLengths.w=shot.origin.w;

    // Fill missing exit samples along the matching front path, using the
    // measured front-to-back offsets on either side. Wrap at the closing seam.
    uint previous=end;
    uint index=(end+1u)%count;
    while(index!=end){
        if(engraving.rim[index].back.w>0.0){previous=index;index=(index+1u)%count;continue;}
        uint next=(index+1u)%count;
        while(engraving.rim[next].back.w==0.0)next=(next+1u)%count;
        vec3 start=engraving.rim[previous].front.xyz;
        vec3 finish=engraving.rim[next].front.xyz;
        vec3 from=engraving.rim[previous].back.xyz-start;
        vec3 to=engraving.rim[next].back.xyz-finish;
        float segmentLength=0.0;
        for(uint k=previous;k!=next;k=(k+1u)%count)
            segmentLength+=distance(engraving.rim[k].front.xyz,engraving.rim[(k+1u)%count].front.xyz);
        float covered=0.0;
        for(uint k=previous;k!=next;){
            uint j=(k+1u)%count;
            covered+=distance(engraving.rim[k].front.xyz,engraving.rim[j].front.xyz);
            if(j!=next){
                float t=covered/max(segmentLength,1e-6);
                engraving.rim[j].back=vec4(engraving.rim[j].front.xyz+mix(from,to,t),-1.0);
                vec3 normal=mix(engraving.rim[previous].backNormal.xyz,engraving.rim[next].backNormal.xyz,t);
                if(length(normal)<0.1)normal=engraving.rim[previous].backNormal.xyz;
                engraving.rim[j].backNormal=vec4(normalize(normal),0);
            }
            k=j;
        }
        index=next;
    }
    // A nearly exact retrace of the start is a duplicate polygon vertex.
    if(distance(engraving.rim[0].front.xyz,engraving.rim[count-1u].front.xyz)<0.0012&&
       distance(engraving.rim[0].back.xyz,engraving.rim[count-1u].back.xyz)<0.0012)--count;
    if(buildRimMesh(count,pose,body,mask)){
        for(uint i=0u;i<count;++i){
            uint j=(i+1u)%count;
            RimPoint a=engraving.rim[i],b=engraving.rim[j];
            if(j==0u)writeMark(a.front.xyz,b.front.xyz,a.frontNormal.xyz+b.frontNormal.xyz,pose,body,mask,0u);
            if(j==0u||a.back.w<0.0||b.back.w<0.0)
                writeMark(a.back.xyz,b.back.xyz,a.backNormal.xyz+b.backNormal.xyz,pose,body,mask,1u);
        }
        engraving.contour.w=1u;
    }else{
        for(uint i=0u;i<engraving.contour.x;++i)if(engraving.rim[i].back.w<0.0)engraving.rim[i].back.w=0.0;
    }
}

void trackRim(SurfaceHit front,SurfaceHit back,bool rearHit,bool continuing,vec4 pose,uint body,uint mask){
    uint count=engraving.contour.x;
    bool same=engraving.contour.y==body&&engraving.contour.z==shot.flags.w;
    if(engraving.contour.w!=0u&&continuing&&same)return;
    if(count>0u&&same&&engraving.contour.w==0u&&!continuing){
        RimPoint tail=engraving.rim[count-1u];
        // A player coming around the object can pick up the tail on side B.
        if(rearHit&&tail.back.w>0.0&&
           distance(tail.back.xyz,front.point.xyz)<ResumeDistance&&
           distance(tail.front.xyz,back.point.xyz)<ResumeDistance)
            engraving.contourMeta.x=1u;
        else if(distance(tail.front.xyz,front.point.xyz)<ResumeDistance)
            engraving.contourMeta.x=0u;
    }
    if(same&&engraving.contourMeta.x!=0u&&rearHit&&engraving.contour.w==0u){
        SurfaceHit tmp=front;front=back;back=tmp;
    }
    float stepLength=count==0u?0.0:distance(engraving.rim[count-1u].front.xyz,front.point.xyz);
    bool restart=!same||count==0u||engraving.contour.w!=0u||
                 stepLength>(continuing?MaxStep:ResumeDistance);
    if(restart){
        count=0u;
        stepLength=0.0;
        engraving.contour=uvec4(0u,body,shot.flags.w,0u);
        engraving.contourMeta=uvec4(0u);
        engraving.contourLengths=vec4(0,0,0,-1);
    }
    float spacing=count<128u?0.0025:(count<192u?0.005:0.010);
    if(count!=0u&&distance(engraving.rim[0].front.xyz,front.point.xyz)<0.015)spacing=0.0025;
    if(count!=0u&&stepLength<spacing){
        // A closed stroke may need one last attempt after the GPU rate limit.
        completeRim(pose,body,mask);
        return;
    }
    if(count>=ContourCapacity)return;
    bool observedRear=rearHit;
    if(observedRear&&engraving.contourMeta.y!=0u){
        uint last=engraving.contourMeta.w;
        float rearStep=distance(engraving.rim[last].back.xyz,back.point.xyz);
        if(last+1u==count&&rearStep<MaxStep)engraving.contourLengths.y+=rearStep;
        else engraving.contourLengths.z+=rearStep;
    }
    if(observedRear){
        if(engraving.contourMeta.y==0u)engraving.contourMeta.z=count;
        engraving.contourMeta.w=count;
        engraving.contourMeta.y++;
    }
    engraving.rim[count]=RimPoint(vec4(front.point.xyz,engraving.contourLengths.x+stepLength),vec4(back.point.xyz,observedRear?1.0:0.0),
                                  front.normal,back.normal);
    engraving.contour.x=count+1u;
    engraving.contourLengths.x+=stepLength;
    completeRim(pose,body,mask);
    if(engraving.contour.w==0u)completeSlice(pose,body,mask);
}
