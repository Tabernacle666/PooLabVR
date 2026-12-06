float sectionCross(vec2 a,vec2 b){return a.x*b.y-a.y*b.x;}

float triangleHeight(vec2 p,vec3 a,vec3 b,vec3 c,out float inside){
    vec2 ab=b.xz-a.xz,ac=c.xz-a.xz,ap=p-a.xz;
    float det=sectionCross(ab,ac);
    if(abs(det)<1e-8){inside=-1e8;return a.y;}
    float u=sectionCross(ap,ac)/det,v=sectionCross(ab,ap)/det;
    inside=min(min(u,v),1.0-u-v);
    return a.y+(b.y-a.y)*u+(c.y-a.y)*v;
}

vec2 pairMiddle(uint slot,uint index){
    return .5*(engraving.cuts[slot].vertices[1u+index*2u].xz+
               engraving.cuts[slot].vertices[2u+index*2u].xz);
}

float heightAt(uint slot,vec2 p,float nominal){
    uint count=engraving.cuts[slot].mesh.z/2u-1u;
    vec3 start=engraving.cuts[slot].vertices[0].xyz;
    vec3 finish=engraving.cuts[slot].vertices[1u+2u*count].xyz;
    vec2 along=normalize(finish.xz-start.xz);
    float coordinate=dot(p,along);
    uint lo=0u,hi=count-1u;
    while(hi>lo+1u){
        uint mid=(lo+hi)/2u;
        if(dot(pairMiddle(slot,mid),along)<coordinate)lo=mid;
        else hi=mid;
    }
    // The actual swept triangles define the local cut height. Decode only a
    // few adjacent strips around the sample, keeping work local to the asset.
    float best=-1e8,height=nominal;
    uint first=lo>1u?lo-2u:0u;
    for(uint i=first;i<=min(lo+2u,count-1u);++i){
        vec3 a=engraving.cuts[slot].vertices[1u+2u*min(i,count-1u)].xyz;
        vec3 b=engraving.cuts[slot].vertices[2u+2u*min(i,count-1u)].xyz;
        vec3 c=i==count?finish:engraving.cuts[slot].vertices[1u+2u*min(i+1u,count-1u)].xyz;
        vec3 d=i==count?finish:engraving.cuts[slot].vertices[2u+2u*min(i+1u,count-1u)].xyz;
        if(i==count-1u){c=finish;d=finish;}
        float score;
        float sampleHeight=triangleHeight(p,a,c,b,score);
        if(score>best){best=score;height=sampleHeight;}
        sampleHeight=triangleHeight(p,b,c,d,score);
        if(score>best){best=score;height=sampleHeight;}
        if(i==0u){
            sampleHeight=triangleHeight(p,start,a,b,score);
            if(score>best){best=score;height=sampleHeight;}
        }
    }
    return clamp(height,nominal-0.25,nominal+0.25);
}
