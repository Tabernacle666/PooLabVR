// One dashboard pane in the existing opaque cockpit pass. North is up.
// Words 0..27: lane. 28..39: symbols. 40..43: counts, page, heading.
// Rows 11..15: category, target, context, distance and scale or coordinates.
uint GtWord(uint i){return gt94Map[i>>2u][i&3u];}
float2 GtPoint(uint w){return (float2(w&65535u,w>>16u)-32768.f)*.25f;}
float GtStroke(float2 p,float2 a,float2 b,float width){
    float2 d=b-a;
    float2 r=p-a-d*saturate(dot(p-a,d)/max(.001f,dot(d,d)));
    return saturate(width+.6f-length(r));
}
float GtBox(float2 p,float2 size){
    float2 q=abs(p)-size;
    return saturate(1.f-abs(max(q.x,q.y)));
}
float3 Gt94Map(float2 uv,bool icon){
    const float3 amber=float3(1.35f,.43f,.036f);
    const float3 black=float3(.014f,.006f,.003f);
    if(icon){
        float2 p=uv*float2(52,55);
        // OPTIONS / SIEGE / CARTE
        float v=Word(p,float2(2,5),uint4(0x4954504fu,0x00534e4fu,0,0),1.16f);
        if(abs(p.y-17.f)<.6f)v=.65f;
        v+=Word(p,float2(5,23),uint4(0x47454953u,0x45u,0,0),1.46f);
        v+=Word(p,float2(5,39),uint4(0x54524143u,0x45u,0,0),1.46f);
        return black+amber*v;
    }
    const float2 p=uv*float2(192,128);
    const uint4 meta=gt94Map[10];
    const bool details=(meta.z&256u)!=0u;
    const bool follow=(meta.z&255u)==0u;
    const float scan=.89f+.11f*cos(3.14159265f*p.y);
    float v=0.f;
    [branch]if((meta.z&512u)!=0u){
        // Four large amber rows and a contextual legend on the existing CRT.
        const uint row=min(3u,(uint)(p.y/25.f));
        const bool selected=row==(meta.z&3u);
        if(p.y<100.f){
            const float top=25.f*float(row);
            const float ink=Word(p,float2(11,top+5),gt94Map[11u+row],2.2f);
            const bool bar=selected&&p.x>3.f&&p.x<189.f&&p.y>top+1.f&&p.y<top+24.f;
            v=bar?1.15f*(1.f-ink):ink*.92f;
        }else{
            v=Word(p,float2(8,107),gt94Map[15],2.f);
            if(p.y<101.f)v=.6f;
        }
        return black+amber*(v*scan);
    }
    [branch]if(p.y<18.f){
        v=Word(p,float2(5,3),gt94Map[11],1.6f);
        v+=Word(p,float2(101,3),gt94Map[14],1.55f);
        if(p.y>16.f)v=.58f;
    }else if(p.y>109.f){
        v=Word(p,float2(6,112),follow?gt94Map[13]:gt94Map[12],1.88f);
        if(p.y<111.f)v=.58f;
    }else if(details&&p.y>65.f){
        v=Word(p,float2(8,71),follow?gt94Map[12]:gt94Map[13],1.8f);
        v+=Word(p,float2(8,89),gt94Map[15],1.8f);
        if(p.y<67.f)v=.45f;
    }else{
        float2 grid=abs(frac((p-float2(96,64))/24.f+.5f)-.5f);
        v=.13f*saturate(1.f-min(grid.x,grid.y)*24.f);
        float2 a=GtPoint(GtWord(0));
        [loop]for(uint j=1;j<meta.x;++j){
            const float2 b=GtPoint(GtWord(j));
            if(all(p>=min(a,b)-2.f)&&all(p<=max(a,b)+2.f))
                v=max(v,.69f*GtStroke(p,a,b,1.32f));
            a=b;
        }
        [loop]for(uint i=0;i<meta.y;++i){
            const uint w=GtWord(28u+i);
            const float2 q=p-float2(w&255u,(w>>8u)&255u);
            if(any(abs(q)>9.f))continue;
            const uint kind=w>>16u;
            float m;
            if(kind==1u){
                float sn,cs;sincos(radians(float(meta.w)),sn,cs);
                float2 h=float2(dot(q,float2(cs,sn)),dot(q,float2(-sn,cs)));
                m=saturate(min(6.f-h.y,3.5f+.47f*h.y-abs(h.x)));
            }else if(kind==2u){
                m=max(GtBox(q,float2(4,3)),GtStroke(q,float2(-2,-5),float2(2,-5),.9f));
            }else if(kind==3u)m=saturate(1.6f-abs(length(q)-5.f));
            else m=saturate(1.6f-abs(abs(q.x)+abs(q.y)-6.f));
            v=max(v,1.5f*m);
        }
        if(!follow){
            const float2 q=abs(p-float2(96,details?42:64));
            if(min(q.x,q.y)>4.f)v=max(v,GtBox(q,float2(10,10)));
        }
        v=max(v,Word(p,float2(6,23),uint4(78,0,0,0),1.5f));
        if(!details){
            v=max(v,GtStroke(p,float2(6,104),float2(54,104),.8f));
            v=max(v,Word(p,float2(6,92),gt94Map[15],1.3f));
        }
    }
    return black+amber*(v*scan);
}
