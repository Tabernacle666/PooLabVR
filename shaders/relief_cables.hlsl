// Cable geometry is projected from the same undistorted late stereo views as ORBIT.
// Width is in display pixels. Neither centreline nor height is exaggerated.
cbuffer CableViews : register(b0) {
    row_major float4x4 cableVP[4];
    float4 cableEye[4];       // sphere-relative, distance to horizon
    float4 cableScreen[4];    // half viewport, near Z, minimum radius
};
cbuffer CableDraw : register(b1) { uint cableIndex; uint cableFirst; };
struct Segment {float3 start; float power; float3 finish; float diameter;};
struct CableVertex {
    float4 clip : SV_Position;
    noperspective float2 uv : TEXCOORD0;
    nointerpolation float3 style : TEXCOORD1;
    float horizon : SV_ClipDistance0;
};

float horizonDistance(float3 p,float4 eye,float radius) {
    // A sightline is above the solid core if its central angle is at most
    // the sum of the two endpoints' horizon angles.
    return dot(p,eye.xyz)-radius*radius+eye.w*sqrt(max(0.,dot(p,p)-radius*radius));
}

CableVertex ReliefCableVertex(uint vertex:SV_VertexID,uint instance:SV_InstanceID,uint view:SV_ViewID) {
    StructuredBuffer<Segment> cables=ResourceDescriptorHeap[cableIndex];
    Segment s=cables[cableFirst+instance];
    float4 eye=cableEye[view],screen=cableScreen[view];
    float4 a=mul(float4(s.start-eye.xyz,1.),cableVP[view]);
    float4 b=mul(float4(s.finish-eye.xyz,1.),cableVP[view]);
    float ha=horizonDistance(s.start,eye,screen.w);
    float hb=horizonDistance(s.finish,eye,screen.w);
    CableVertex o=(CableVertex)0;
    if(max(ha,hb)<0. || max(a.w,b.w)<screen.z) {
        o.clip=float4(0.,0.,0.,1.);
        o.horizon=-1.;
        return o;
    }
    // Clip the axis before dividing by W. Do not stretch a segment that
    // straddles the viewer across the entire headset.
    if(a.w<screen.z) {
        float t=(screen.z-a.w)/(b.w-a.w);
        a=lerp(a,b,t);ha=lerp(ha,hb,t);
    } else if(b.w<screen.z) {
        float t=(screen.z-b.w)/(a.w-b.w);
        b=lerp(b,a,t);hb=lerp(hb,ha,t);
    }
    float2 delta=(b.xy/b.w-a.xy/a.w)*screen.xy;
    float len=length(delta);
    float2 axis=len>0.?delta/len:float2(1.,0.);
    // Once an arm spans several pixels, give the cylinder room for its
    // rounded highlight. Subpixel arcs fade with projected length.
    float visibleLength=min(len,2.*length(screen.xy));
    // Snake groups use the pixel footprint of their support only when
    // unresolved. Never extend a 50 m axis or move its endpoints.
    float support=s.diameter<0.?-s.diameter:1.;
    float diameter=s.diameter<0.?1.:s.diameter;
    float radius=.5*sqrt(diameter*diameter+visibleLength)*saturate(len*support);
    float pad=radius+.5;
    bool last=vertex>=2;
    float along=last?pad:-pad;
    float across=(vertex&1)?pad:-pad;
    o.clip=last?b:a;
    o.clip.xy+=(axis*along+float2(-axis.y,axis.x)*across)*o.clip.w/screen.xy;
    o.uv=float2((last?len:0.)+along,across);
    o.style=float3(len,radius,s.power);
    o.horizon=last?hb:ha;
    return o;
}

float4 ReliefCablePixel(CableVertex i):SV_Target {
    float2 p=i.uv;
    p.x-=clamp(p.x,0.,i.style.x);
    float d=length(p);
    float coverage=saturate(i.style.y+.5-d)-saturate(.5-i.style.y-d);
    float q=abs(i.style.z);
    float3 color=i.style.z>0.?lerp(float3(.12,.14,.17),float3(1.,1.,1.),q)
                              :lerp(float3(.005,.05,.48),float3(0.,1.,.92),q);
    float normalized=d/(i.style.y+.5);
    float light=sqrt(saturate(1.-normalized*normalized));
    return float4(color*coverage*sqrt(q)*light,coverage);
}
