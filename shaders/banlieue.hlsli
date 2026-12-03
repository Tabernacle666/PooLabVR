#ifndef OASIS_BANLIEUE_CORE
#define OASIS_BANLIEUE_CORE
// BANLIEUE-01 -- independent, texture-free analytic glass gallery.
// Contract: metres, Y up, Z longitudinal, floor Y=0. Direction normalized.
// All geometry and optical identities are world-space, never eye-space.
// Linear HDR is internal; BanlieueTrace returns display-linear RGB.
static const float BQ_PI=3.14159265359f;
static const float BQ_RX=2.8f,BQ_RY=3.65f,BQ_SLAB=3.f,BQ_FAR=84.f;
struct BQHit {float t;float3 p;float3 n;float floorHit;float valid;};
struct BQCell {float2 q;float2 id;float seed;float3 pigment;};

float BQHash(float2 p){
    float3 q=frac(float3(p.x,p.y,p.x)*float3(.1031f,.1030f,.0973f));
    q+=dot(q,q.yzx+33.33f);
    return frac((q.x+q.y)*q.z);
}
float BQCenterKnot(float z){
    // Same lateral recipe as the legacy path, without its altitude changes.
    return 1.42f*(2.35f*sin(.112f*z)+.78f*sin(.32f*z)+.24f*cos(.66f*z));
}
float2 BQSlabLine(float index){
    float z=index*BQ_SLAB;
    float a=BQCenterKnot(z),b=BQCenterKnot(z+BQ_SLAB);
    return float2(a,(b-a)/BQ_SLAB);
}
float BanlieueCenterX(float z){
    float index=floor(z/BQ_SLAB);float2 line=BQSlabLine(index);
    return line.x+line.y*(z-index*BQ_SLAB);
}
float BanlieueFloorY(float z){return 0.f;}
float3 BQNormal(float3 p,float slope){
    float x=(p.x-BanlieueCenterX(p.z))/(BQ_RX*BQ_RX);
    return normalize(float3(x,p.y/(BQ_RY*BQ_RY),-x*slope));
}
// Exact ellipse intersection in a straight longitudinal slab. Segment boundaries
// are continuous; the same center function must be used by navigation/collision.
float BQRoot(float3 o,float3 d,float baseZ,float2 line,float begin,float end){
    float2 u=float2((o.x-line.x-line.y*(o.z-baseZ))/BQ_RX,o.y/BQ_RY);
    float2 v=float2((d.x-line.y*d.z)/BQ_RX,d.y/BQ_RY);
    float a=dot(v,v),b=dot(u,v),c=dot(u,u)-1.f;
    if(a<1.e-10f)return -1.f;
    float disc=b*b-a*c;if(disc<0.f)return -1.f;
    float s=sqrt(disc);
    float lo=(-b-s)/a,hi=(-b+s)/a;
    if(lo>=begin&&lo<=end&&o.y+d.y*lo>=-.0001f)return lo;
    if(hi>=begin&&hi<=end&&o.y+d.y*hi>=-.0001f)return hi;
    return -1.f;
}
BQHit BQCast(float3 ro,float3 rd,float maxT,uint maxSlabs,bool floorEnabled){
    BQHit h;h.t=maxT;h.p=ro+rd*maxT;h.n=float3(0,1,0);h.floorHit=0;h.valid=0;
    if(floorEnabled&&rd.y<-.000001f){
        float t=-ro.y/rd.y;
        if(t>=.0001f&&t<maxT){
            float3 p=ro+rd*t;
            if(abs(p.x-BanlieueCenterX(p.z))<=BQ_RX+.0001f){
                h.t=t;h.p=p;h.floorHit=1;h.valid=1;
            }
        }
    }
    float start=.0001f;
    float direction=rd.z>=0.f?1.f:-1.f;
    float index=floor((ro.z+rd.z*start+direction*.00005f)/BQ_SLAB);
    // Forward DDA, not sphere marching. At most one quadratic per slab.
    [loop]for(uint i=0;i<maxSlabs&&start<h.t;++i){
        float z=index*BQ_SLAB;float2 line=BQSlabLine(index);
        float end=h.t;
        if(abs(rd.z)>1.e-6f){
            float boundary=z+(direction>0.f?BQ_SLAB:0.f);
            end=min(end,max(start,(boundary-ro.z)/rd.z));
        }
        float t=BQRoot(ro,rd,z,line,start,end);
        if(t>=0.f){
            h.t=t;h.p=ro+rd*t;h.n=BQNormal(h.p,line.y);
            h.floorHit=0;h.valid=1;return h;
        }
        if(end>=h.t||abs(rd.z)<=1.e-6f)break;
        start=end;index+=direction;
    }
    return h;
}
float2 BQWallUV(float3 p){
    float angle=atan2(max(0.f,p.y)/BQ_RY,(p.x-BanlieueCenterX(p.z))/BQ_RX);
    return float2(angle*3.2f,p.z*1.35f);
}
float3 BQPigment(float seed){
    // Jewel tones: warm amber / fuchsia / amethyst / cyan / cobalt / red.
    if(seed<.19f)return float3(1.f,.20f,.025f);
    if(seed<.42f)return float3(.93f,.035f,.37f);
    if(seed<.63f)return float3(.38f,.055f,1.f);
    if(seed<.81f)return float3(.025f,.75f,1.f);
    if(seed<.93f)return float3(.055f,.18f,1.f);
    return float3(1.f,.035f,.08f);
}
BQCell BQGlassCell(float3 p){
    float2 uv=BQWallUV(p);
    // Smooth STATIC warp of the tessellation; seams never swim with time.
    uv+=.19f*float2(sin(uv.y*1.38f+.8f*sin(uv.x*1.7f)),
                    sin(uv.x*2.17f+.6f*sin(uv.y*.91f)));
    const float2 s=float2(1.f,1.7320508f);
    float2 a=floor(uv/s),b=floor((uv-.5f*s)/s);
    float2 qa=uv-(a+.5f)*s,qb=uv-(b+1.f)*s;
    bool first=dot(qa,qa)<dot(qb,qb);
    BQCell c;c.q=first?qa:qb;c.id=first?2.f*a+1.f:2.f*b+2.f;
    c.seed=BQHash(c.id+float2(8.31f,3.71f));c.pigment=BQPigment(c.seed);return c;
}
float BQEdge(float2 q){
    q=abs(q);return .5f-max(q.x,.5f*q.x+.8660254f*q.y);
}
float BQFracture(BQCell c,float fraction,float blur){
    // Stable polygonal missing fragments, NOT animated transparency masks.
    // Widening this aperture simulates a small penumbra in the volume.
    float h=BQHash(c.id+float2(41.13f,17.83f));
    if(h>=.18f*saturate(fraction))return 0.f;
    float angle=BQHash(c.id+float2(5.7f,68.1f))*2.f*BQ_PI;
    float sn,cs;sincos(angle,sn,cs);
    float2 q=c.q-.13f*float2(cs,sn);
    q=float2(cs*q.x+sn*q.y,-sn*q.x+cs*q.y);
    float extent=.11f+.12f*BQHash(c.id+float2(73.2f,12.1f));
    float f=max(max(abs(q.x)*.83f,abs(q.y)*1.2f),abs(q.x*.74f+q.y*.91f));
    return (1.f-smoothstep(extent-blur,extent+blur,f))*smoothstep(-blur,blur,BQEdge(c.q));
}
float3 BQSun(float time){
    // Always above the floor: continuous moving incidence, no light teleport.
    float a=time*.23f;
    return normalize(float3(.75f*sin(a),1.f,.48f*cos(a*.73f)));
}
float BQLiquid(float2 q,float seed,float time){
    // Moving internal flow only; the glass geometry and fractures are fixed.
    float2 v=q*11.f+float2(seed*19.f,seed*31.f);
    v+=1.45f*float2(sin(v.y*.61f-time*.83f),cos(v.x*.72f+time*.57f));
    float a=sin(v.x+1.2f*sin(v.y-time*.54f)+time*.47f);
    float b=cos(v.y*1.22f+.9f*sin(v.x*.83f+time*.38f));
    float c=sin((v.x-v.y)*1.41f+time*.69f);
    return saturate(.5f+.25f*a+.17f*b+.08f*c);
}
float3 BQGlassSurface(BQHit h,float3 rd,float3 sun,float time,float fraction){
    BQCell c=BQGlassCell(h.p);
    float opening=BQFracture(c,fraction,.012f);
    float seam=1.f-smoothstep(.008f,.039f,BQEdge(c.q));
    float f=BQLiquid(c.q,c.seed,time);
    float ridge=pow(saturate(1.f-abs(2.f*f-1.f)),9.f);
    float pool=pow(f,2.3f);
    float incident=saturate(dot(h.n,sun));
    float grazing=pow(1.f-saturate(abs(dot(h.n,rd))),3.f);
    float glint=pow(saturate(dot(reflect(-sun,h.n),-rd)),28.f);
    // Deep colored pools, illuminated suspended folds and narrow hot ridges.
    float3 dark=c.pigment*c.pigment*.12f;
    float3 body=lerp(dark,c.pigment,.19f+.68f*pool);
    float3 color=body*(.36f+1.15f*incident)+c.pigment*ridge*(.26f+incident*.95f);
    color+=lerp(c.pigment,float3(1.f,.89f,.98f),.42f)*
        (ridge*ridge*.19f+glint*.75f+grazing*.15f);
    float3 frame=lerp(float3(.023f,.012f,.033f),c.pigment*.28f,ridge);
    color=lerp(color,frame,seam*.94f);
    // Real hole sees bright fictitious exterior; no fake second scenery pass.
    float3 outside=float3(2.6f,2.24f,2.9f)*(.48f+.52f*incident);
    return lerp(color,outside,opening);
}
// Directional transmission through precisely the SAME fixed aperture as wall.
// Projection uses the real slab geometry, not a light-facing billboard.
// Returned irradiance is view independent, usable by floor, hands and vehicles.
float3 BQTransmitted(float3 p,float3 sun,float time,float fraction){
    if(p.y<-.003f||p.y>BQ_RY+.003f)return 0.f;
    // Sun has a strong positive Y component, so a source is within 6 metres.
    BQHit source=BQCast(p+sun*.002f,sun,8.f,5u,false);
    if(source.valid<.5f)return 0.f;
    BQCell c=BQGlassCell(source.p);
    float blur=.025f+.019f*source.t;
    float open=BQFracture(c,fraction,blur);
    float film=BQLiquid(c.q,c.seed,time);
    float incident=saturate(dot(source.n,sun));
    float transmission=(.015f+.075f*film)*(1.f-.7f*(1.f-smoothstep(0.f,.04f,BQEdge(c.q))));
    float3 filtered=c.pigment*transmission;
    // Fracture is near-white, with some colored edge bleed from the glass.
    float3 direct=lerp(float3(1.f,.93f,1.f),c.pigment,.25f);
    return (filtered+direct*open*2.8f)*incident/(1.f+.045f*source.t*source.t);
}
float3 BanlieueLight(float3 p,float time,float crystalFraction){
    return BQTransmitted(p,BQSun(time),time,crystalFraction);
}
float3 BQFloorSurface(BQHit h,float3 rd,float3 sun,float time,float fraction){
    float3 light=BQTransmitted(h.p+float3(0,.012f,0),sun,time,fraction);
    float2 uv=h.p.xz;
    float vein=.5f+.5f*sin(uv.x*4.5f+uv.y*.8f+.35f*sin(uv.y*2.f));
    float3 floorColor=float3(.075f,.043f,.095f)*(.78f+.22f*vein)+light*.64f;
    // One coherent reflected ray, no screen-space history or recursive bounce.
    float3 rr=reflect(rd,float3(0,1,0));
    BQHit reflected=BQCast(h.p+float3(0,.003f,0),rr,28.f,11u,false);
    if(reflected.valid>.5f){
        float3 reflection=BQGlassSurface(reflected,rr,sun,time,fraction);
        float fresnel=.20f+.65f*pow(1.f-saturate(abs(rd.y)),4.f);
        floorColor+=reflection*fresnel*exp(-.055f*reflected.t);
    }
    return floorColor;
}
float3 BQTone(float3 c){
    // Preserve jewel-tone saturation, allow fractures to reach display white.
    return saturate(c/(1.f+.42f*max(c.r,max(c.g,c.b))));
}
float3 BanlieueTrace(float3 ro,float3 rd,float time,float crystalFraction,
                     float fogMultiplier,out float distance){
    float3 sun=BQSun(time);
    BQHit h=BQCast(ro,rd,BQ_FAR,30u,true);
    distance=h.valid>.5f?h.t:0.f;
    float3 col=float3(.019f,.010f,.036f);
    if(h.valid>.5f){
        if(h.floorHit>.5f)col=BQFloorSurface(h,rd,sun,time,crystalFraction);
        else col=BQGlassSurface(h,rd,sun,time,crystalFraction);
    }
    float density=.052f*max(0.f,fogMultiplier);
    if(density>0.f){
        // Uniform real 3-D extinction and directional inscatter. No sprites.
        // Sampling in metres; fixed cap independent of resolution/path length.
        float lengthRay=min(h.t,32.f);
        uint steps=uint(clamp(ceil(lengthRay*.9f),4.f,10.f));
        float ds=lengthRay/float(steps);
        float stepT=exp(-density*ds),alpha=1.f-stepT,trans=1.f;
        float3 volume=0.f;
        float phase=.78f+.42f*pow(saturate(dot(rd,sun)),2.f);
        [loop]for(uint i=0;i<steps;++i){
            float3 p=ro+rd*((float(i)+.5f)*ds);
            float3 beam=BQTransmitted(p,sun,time,crystalFraction);
            volume+=trans*alpha*(float3(.022f,.010f,.038f)+beam*(2.15f*phase));
            trans*=stepT;
        }
        float tail=exp(-density*max(0.f,h.t-lengthRay));
        col=col*(trans*tail)+volume;
    }
    return BQTone(col);
}
#endif
