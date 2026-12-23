// WEATHER-01: world-anchored analytic field; no additional dispatch or texture.
float3 WeatherBuildingLocal(float3 p,float yaw){
    if(yaw==0.f)return p;
    float sn,cs;sincos(yaw,sn,cs);
    return float3(cs*p.x-sn*p.z,p.y,sn*p.x+cs*p.z);
}
float WeatherWeight(float d){
    return 1.f-smoothstep(.75f*max(3.f,weatherParams.x),max(3.f,weatherParams.x),d);
}
float3 WeatherWind(float3 p,out float gust,out float flutter,bool obstacles){
    const float t=weatherParams.w*.2f,physical=clamp(weatherParams.y,0.f,2.f);
    const float i=min(1.f,physical),severity=max(1.f,physical);
    const float angle=.4f+.25f*sin(t*.008f);
    const float3 along=float3(cos(angle),0,sin(angle)),side=float3(-along.z,0,along.x);
    const float down=dot(p,along),across=dot(p,side);
    const float phase=(down-t*5.f)*.024f;
    gust=smoothstep(.66f,.98f,.65f*sin(phase)+.35f*sin(phase*.593f+1.7f));
    const float local=.5f+.5f*sin(down*.13f+across*.18f-t*1.05f);
    const float speed=.12f+5.f*i+(.8f+1.5f*i)*smoothstep(.3f,.9f,local)+(5.f+5.f*i)*gust;
    float3 v=along*speed+side*(.25f*sin(t*.7f+across*.12f));
    flutter=.025f+.12f*i+.25f*local+.6f*gust;
    if(obstacles){
        [unroll]for(uint j=0;j<5u;++j){
            const float3 h=weatherHalves[j].xyz,q=p-weatherCenters[j].xyz;
            if(any(h<=0.f))continue;
            const float yaw=weatherCenters[j].w;
            const float len=dot(abs(WeatherBuildingLocal(along,yaw)),h),wid=dot(abs(WeatherBuildingLocal(side,yaw)),h);
            const float x=dot(q,along),z=dot(q,side);
            const float height=1.f-smoothstep(h.y,h.y+10.f,abs(q.y));
            const float wake=smoothstep(len*.7f,len+2.f,x)*(1.f-smoothstep(len+3.f,len+4.f*wid+8.f,x))*(1.f-smoothstep(wid*.6f,wid*1.5f+2.f,abs(z)))*height;
            const float edge=(1.f-smoothstep(2.f,10.f,abs(abs(z)-wid)))*(1.f-smoothstep(len,len+12.f,abs(x)))*height;
            const float front=(1.f-smoothstep(2.f,12.f,abs(x+len)))*(1.f-smoothstep(wid*.5f,wid+5.f,abs(z)))*height;
            const float swirl=sin(t*.65f+x*.17f+z*.3f);
            v+=along*(speed*(.45f*edge-.80f*wake))+side*(wake*swirl*speed*.45f);
            v.y+=speed*(wake*.20f*swirl-front*.18f+edge*.08f);
        }
    }
    const float altitudeScale=1.f+3.f*smoothstep(110.f,150.f,p.y-weatherPlayer.w);
    flutter*=severity*altitudeScale;
    return v*(severity*altitudeScale);
}
float3 WeatherLeafWorld(float3 p,GpuInstance inst){
    [branch]if(weatherParams.x<=0.f||(inst.flags&OASIS_INSTANCE_FOREST)==0u||
        (inst.flags&(OASIS_INSTANCE_METRIC_BARK|OASIS_INSTANCE_FOREST_INSECTS))!=0u)return p;
    const float3 delta=p-weatherPlayer.xyz;
    const float d2=dot(delta,delta);
    [branch]if(d2>=weatherParams.x*weatherParams.x)return p;
    const float d=sqrt(d2),weight=WeatherWeight(d);
    float gust,flutter;
    const float3 wind=WeatherWind(p,gust,flutter,false);
    const float detail=rcp(max(1.f,d2/144.f));
    const float anchor=saturate((p.y-weatherPlayer.w)*.55f);
    const float oscillation=sin(dot(p,float3(.51f,.19f,.41f))-weatherParams.w*1.8f);
    const float micro=sin(dot(p,float3(3.1f,1.7f,2.7f))-weatherParams.w*7.f);
    // The same traveling envelope drives audio and a deliberately visible
    // crown flex; no independent gust oscillator or bark deformation.
    const float3 bend=wind*(.004f+.008f*gust)*(.45f+.55f*oscillation);
    const float3 tremor=float3(micro,.4f*micro,-micro)*((.018f*flutter+.035f*gust)*detail);
    const float3 displacement=weight*anchor*(bend+tremor);
    return p+displacement*min(1.f,.22f*rsqrt(max(1.e-8f,dot(displacement,displacement))));
}
bool WeatherParticleId(uint id){return id>=0x53000001u&&id<=0x53000005u;}
struct WeatherParticleFrame {float3 center,axisX,axisY;};
WeatherParticleFrame WeatherParticleBasis(Vertex v,GpuInstance inst){
    const uint kind=inst.id-0x53000001u;
    const float t=weatherParams.w;
    if(kind>=3u){
        // Camera-relative output, but a world-fixed 32 m lattice with split
        // eye phase. Both eyes share the same particle centres and motion.
        const float3 up=normalize(radialAir.xyz);
        const float3 wind=normalize(weatherDrift.xyz+float3(.00001f,0,0));
        const float3 across=normalize(cross(up,wind));
        const float3 eyePhase=frac(eye[0].xyz/32.f)+eyeLow[0].xyz/32.f;
        const float3 move=wind*(kind==3u?5.f:3.8f)*t;
        float3 offset=(frac(v.position+move/32.f-eyePhase+.5f)-.5f)*32.f;
        offset-=up*dot(offset,up);
        const float groundHeight=.10f+pow(v.position.y,2.f)*(kind==3u?.75f:1.4f);
        offset+=up*(groundHeight-radialAir.w);
        const float range=length(offset);
        const float strength=weatherParams.y;
        const float visible=strength*smoothstep(.55f,1.5f,range)*(1.f-smoothstep(9.f,18.f,range));
        WeatherParticleFrame result=(WeatherParticleFrame)0;
        result.center=offset;
        result.axisX=up*visible*(kind==3u?.018f:.033f);
        result.axisY=normalize(wind+across*.11f*sin(v.uv1.y*17.f))*visible*(kind==3u?.29f:.16f);
        return result;
    }
    const float reach=min(weatherParams.x,v.uv1.x<.5f?6.f:v.uv1.x<1.5f?18.f:v.uv1.x<2.5f?45.f:112.f);
    const float period=2.f*max(3.f,reach);
    // Millimetre rain quads disappear if added directly to ECEF coordinates.
    // Keep the lattice and corners relative to the first eye until projection.
    [branch]if(orbitalSky.y>0.f&&kind<2u){
        WeatherParticleFrame flake=(WeatherParticleFrame)0;
        float densityHere=kind==0u?max(0.f,weatherParams.z):max(0.f,-weatherParams.z);
        if(v.uv1.y>=densityHere||reach<=0.f)return flake;
        float3 vertical=normalize(radialAir.xyz);
        float3 breeze=weatherDrift.xyz-vertical*dot(weatherDrift.xyz,vertical);
        float descent=kind==0u?7.5f:.78f;
        float3 phaseEye=frac(eye[0].xyz/period)+eyeLow[0].xyz/period;
        float3 deltaEye=(frac(v.position+(breeze-vertical*(descent*t))/period-phaseEye+.5f)-.5f)*period;
        float distanceEye=length(deltaEye);
        if(distanceEye>=reach||dot(vertical,deltaEye)<.04f-radialAir.w)return flake;
        float gain=smoothstep(.30f,1.15f,distanceEye)*(1.f-smoothstep(.78f,1.f,distanceEye/reach));
        float3 lateral=normalize(cross(vertical,-deltaEye)+float3(.00001f,0,0));
        flake.center=deltaEye;
        flake.axisX=gain*lateral*(kind==0u?.009f:.029f);
        flake.axisY=gain*(kind==0u?vertical*.15f:normalize(cross(lateral,deltaEye)+float3(0,.00001f,0))*.032f);
        return flake;
    }
    const float3 viewer=weatherPlayer.xyz;
    const float fall=kind==0u?7.5f:kind==1u?.65f:.95f;
    // Periodic world lattice: recentering does not translate visible particles.
    const float angle=.4f+.25f*sin(t*.2f*.008f);
    const float physical=clamp(weatherParams.y,0.f,2.f);
    const float3 mean=float3(cos(angle),0,sin(angle))*(.12f+5.f*min(1.f,physical))*max(1.f,physical)*(1.f+3.f*weatherDrift.w);
    // Integral published once by the CPU: changing intensity does not shift
    // the entire particle lattice by the new velocity times session age.
    const float3 drift=weatherDrift.xyz-float3(0,fall*t,0);
    float3 p=viewer+(frac(v.position+(drift-viewer)/period+.5f)-.5f)*period;
    WeatherParticleFrame result=(WeatherParticleFrame)0;
    result.center=p;
    const float density=kind==0u?max(0.f,weatherParams.z):kind==1u?max(0.f,-weatherParams.z):1.f;
    // Skip invisible particles before turbulence. A stable rank, not a new
    // random per frame, makes density changes free of temporal scintillation.
    [branch]if(v.uv1.y>=density||dot(p-viewer,p-viewer)>pow(reach+30.f,2.f))return result;
    float gust,flutter;
    // Preserve close rain eddies and all snow/leaf wakes; distant rain uses
    // the shared traveling wind without five obstacle evaluations.
    const float3 delta=p-viewer;
    const float3 wind=WeatherWind(p,gust,flutter,kind!=0u||dot(delta,delta)<144.f);
    const float phase=t*.8f+v.uv1.y*6.2831853f;
    // Bounded secondary advection; ascending wake offsets may overcome snow fall.
    p+=(wind-mean)*sin(phase)*(.6f+(kind==0u?0.f:.8f));
    if(kind==2u)p.y=weatherPlayer.w+.1f+frac(v.position.y+t*.15f)*(1.f+gust*5.f);
    if(shuttleWashAxis.w>0.f&&dot(delta,delta)<64.f)p+=ShuttleWashAt(p)*(.4f+.3f*sin(phase));
    float visible=WeatherWeight(length(p-viewer))*(1.f-smoothstep(.87f,1.f,length(p-viewer)/max(3.f,reach)));
    if(p.y<weatherPlayer.w+.04f)visible=0.f;
    [unroll]for(uint j=0;j<5u;++j)if(all(abs(WeatherBuildingLocal(p-weatherCenters[j].xyz,weatherCenters[j].w))<weatherHalves[j].xyz))visible=0.f;
    if(kind==2u)visible*=smoothstep(.55f,.85f,gust);
    const float3 facing=normalize(viewer-p+float3(.00001f,0,0));
    const float3 right=normalize(cross(float3(0,1,0),facing)+float3(.00001f,0,0));
    const float3 up=kind==0u?normalize(float3(0,fall,0)-wind*.65f):cross(facing,right);
    const float width=kind==0u?.006f:kind==1u?.022f:.055f;
    const float height=kind==0u?.14f*(1.f+.7f*weatherDrift.w):kind==1u?.027f:.065f;
    result.center=p;result.axisX=visible*right*width;result.axisY=visible*up*height;
    return result;
}
float3 WeatherParticlePosition(WeatherParticleFrame f,float2 corner){
    return f.center+f.axisX*corner.x+f.axisY*corner.y;
}
float3 WeatherParticleVertex(Vertex v,GpuInstance inst){
    return WeatherParticlePosition(WeatherParticleBasis(v,inst),v.uv);
}
