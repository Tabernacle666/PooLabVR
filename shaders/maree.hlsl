#include "mg2_ray.hlsl"
ByteAddressBuffer board:register(t10);
float4 row(uint n){return asfloat(board.Load4(n*16));}
float3 ramp(float3 x){
    x=max(0.,x);
    return saturate((x*(2.51*x+.03))/(x*(2.43*x+.59)+.14));
}
float rand3(float3 p){
    p=frac(p*.1031);
    p+=dot(p,p.yzx+33.33);
    return frac((p.x+p.y)*p.z);
}
float noise(float3 p){
    float3 a=floor(p),f=frac(p);f=f*f*(3-2*f);
    float4 h=float4(rand3(a),rand3(a+float3(1,0,0)),rand3(a+float3(0,1,0)),rand3(a+float3(1,1,0)));
    a.z+=1;
    float4 k=float4(rand3(a),rand3(a+float3(1,0,0)),rand3(a+float3(0,1,0)),rand3(a+float3(1,1,0)));
    h=lerp(h,k,f.z);
    return lerp(lerp(h.x,h.y,f.x),lerp(h.z,h.w,f.x),f.y);
}
float3 sky(float3 d,float eclipse,float time){
    float3 sun=normalize(float3(-1,.36,-.31));
    float a=distance(d,sun),moon=distance(d,normalize(sun+float3(.2*(1-eclipse)+.009,.004,0)));
    float3 horizon=lerp(float3(1.4,.65,.33),float3(.3,.13,.24),eclipse);
    float3 c=lerp(horizon,float3(.025,.18,.22)*(1-.87*eclipse),smoothstep(0.,.85,d.y));
    float3 uv=d*4/max(.09,d.y+.15)+float3(time*.009,0,0);
    float f=noise(uv)*.55+noise(uv*2.3)*.28+noise(uv*6.2)*.17;
    c+=smoothstep(.48,.82,f)*float3(.8,.54,.37)*smoothstep(.01,.24,d.y);
    c+=float3(1,.58,.26)*(.038/max(.018,a)+6*exp(-abs(a-.095)*128));
    c+=float3(9,6,2)*(1-smoothstep(.094,.096,a));
    c=lerp(c,float3(.004,.009,.024),1-smoothstep(.092,.094,moon));
    float band=d.y+.33*d.x-.41+.085*sin(4*d.z+time*.09);
    float aurora=exp(-19*abs(band))*(.34+.66*f)*(.22+.78*eclipse);
    c+=aurora*lerp(float3(.026,.9,.78),float3(.68,.21,1),smoothstep(-.06,.04,band));
    float orbit=abs(dot(d,normalize(float3(-.45,.83,.32)))-.19);
    c+=float3(.67,.48,.29)*(.6*exp(-180*orbit)+.25*exp(-430*abs(orbit-.013)));
    return c+smoothstep(.998,1.,rand3(floor(d*460)))*eclipse;
}
float3 tint(uint tag){
    if(tag==2||tag==6)return float3(1,.065,.018);
    if(tag==3)return float3(1,.43,.036);
    if(tag==4)return float3(.09,.13,.15);
    if(tag==11)return float3(.76,.23,1.);
    return float3(.024,.84,1.);
}
struct Contact {
    float t;
    uint id;
    uint tag;
    uint kind;
    float3 norm;
    float3 local;
    float4 pigment;
};
Contact visit(float3 o,float3 d,float lo,float hi,uint eye,bool primary){
    Contact c=(Contact)0;c.t=hi;c.id=Invalid;
    RayDesc ray={traceOrigin.xyz+o,lo,d,hi};
    RayQuery<RAY_FLAG_FORCE_OPAQUE> q;
    q.TraceRayInline(mg2,RAY_FLAG_NONE,255,ray);
    while(q.Proceed()){}
    if(q.CommittedStatus()!=COMMITTED_TRIANGLE_HIT)return c;
    uint id=NvRtGetCommittedClusterID(q);
    c.t=q.CommittedRayT();c.id=q.CommittedInstanceID();
    Instance inst=instances[c.id];c.tag=inst.data.w&255;c.kind=inst.data.x;
    Cluster cl=clusters[id];Group group=groups[cl.group];
    if(primary){
        float scale=MaxInstanceScale(inst);
        float cone=params.x*max(length(WorldPoint(inst,group.sphere.xyz)-o)-group.sphere.w*scale,.04)/max(eyes[eye].w*scale,1.e-6);
        InterlockedMin(hitSamples[cl.pad.x!=0?cl.pad.x-1:cl.group],asuint(max(cone,0.)));
    }
    uint4 r=resident[cl.group];
    uint first=r.y+cl.firstIndex-r.w+q.CommittedPrimitiveIndex()*3u;
    uint base=r.x+cl.firstVertex-r.z;
    Vertex a=vertices[base+indices[first]],b=vertices[base+indices[first+1]],e=vertices[base+indices[first+2]];
    float2 uv=q.CommittedTriangleBarycentrics();
    float3 n=a.normal*(1-uv.x-uv.y)+b.normal*uv.x+e.normal*uv.y;
    c.local=a.position*(1-uv.x-uv.y)+b.position*uv.x+e.position*uv.y;
    n=Mg2Rotate(inst,n/Mg2Scale(inst));n*=rsqrt(max(1.e-14,dot(n,n)));
    c.norm=dot(n,d)>0?-n:n;
    c.pigment=geos[groupGeometry[cl.group]].color;
    return c;
}
float3 secondary(float3 p,float3 d,uint eye,float e,float tm){
    Contact c=visit(p,d,.008,460,eye,false);
    if(c.id==Invalid)return row(11).w==3?float3(.034,.069,.11):row(11).x>0?float3(.025,.075,.09):sky(d,e,tm);
    float3 base=c.pigment.xyz;
    if(c.pigment.w==4||c.pigment.w==10)return tint(c.tag)*2;
    return base*(.24+.87*saturate(dot(c.norm,normalize(sunPosition.xyz-p))))+float3(.036,.055,.07);
}
bool shadow(float3 p,float3 L){
    RayDesc r={p+traceOrigin.xyz,.007,L,390};
    RayQuery<RAY_FLAG_FORCE_OPAQUE|RAY_FLAG_ACCEPT_FIRST_HIT_AND_END_SEARCH> test;
    test.TraceRayInline(mg2,RAY_FLAG_NONE,255,r);while(test.Proceed()){}
    return test.CommittedStatus()==COMMITTED_TRIANGLE_HIT;
}
float sunlight(float3 p,float3 L,float quality){
    if(quality<1)return 1;
    if(quality==1)return shadow(p,L)?.13:1;
    float3 u=normalize(cross(L,abs(L.y)<.98?float3(0,1,0):float3(1,0,0)));
    float3 v=cross(u,L);
    int count=int(quality-1)*4;
    float blocked=0;
    [loop]for(int j=0;j<count;j++){
        float a=j*2.3999632;
        float r=.028*sqrt((j+.5)/count);
        float3 sampleDir=normalize(L+r*(u*cos(a)+v*sin(a)));
        blocked+=shadow(p,sampleDir)?1:0;
    }
    return 1-.87*blocked/count;
}
float3 shade(Contact c,float3 p,float3 d,float tm,float eclipse,uint eye,bool mine){
    float3 n=c.norm;
    float3 world=p+row(3).xyz;
    uint mat=uint(c.pigment.w);
    float3 base=c.pigment.rgb;
    if(mat==4||mat==10)return tint(c.tag)*(c.tag==4?.45:2.7);
    if(mat==5)return float3(3,.36,.03)*(1+.24*sin(tm*6+world.x));
    float variation=noise(c.local*4);
    if(mat==11||mat==7){
        float h=noise(world*.13)*.54+noise(world*.85)*.3+variation*.16;
        float seam=abs(sin(1.5*world.y+4*h+world.x*.1));
        base=lerp(float3(.03,.036,.045),float3(.28,.166,.125),h*h*1.6);
        base+=float3(.8,.16,.01)*exp(-seam*75)*smoothstep(.4,.63,h);
        if(mat==11){
            float flow=noise(float3(world.xz*.009,2.5))+.17*h;
            float coral=smoothstep(.42,.78,flow)*smoothstep(0.,8.,world.y);
            base=lerp(base,float3(.08,.24,.21)*(.52+1.6*h),coral);
            base=lerp(base,float3(.49,.42,.68),smoothstep(31.,62.,world.y+8*h));
            float band=abs(sin(world.y*2.7+flow*4+seam*.15));
            base+=float3(.015,.29,.38)*exp(-band*25)*smoothstep(.34,.7,flow);
            base+=float3(.04,.31,.33)*exp(-abs(world.y-row(3).w)*2.1);
        }
        n=normalize(n+.18*float3(variation-.5,0,h-.5));
    }else if(mat==1||mat==2||mat==0){
        float f=sin(dot(c.local,float3(240,490,170)));
        base*=.76+.25*variation+.067*f;
        base=lerp(base,float3(.045,.32,.29),.5*smoothstep(.67,.91,variation)*(mat==2));
        if(c.kind==30&&c.tag==3)base=float3(.63,.28,.04);
        if(c.kind==30&&mine)base*=.52+.6*step(.08,frac(world.z*.31));
    }
    float facing=saturate(-dot(d,n)),rim=pow(1-facing,4);
    float3 L=normalize(sunPosition.xyz-p);
    float diffuse=saturate(dot(n,L));
    float4 options=row(16);
    if(!mine&&diffuse>0)diffuse*=sunlight(p+n*.008,L,options.x);
    float3 key=float3(1,.69,.44)*1.5*(1-.8*eclipse);
    float3 ambient=lerp(float3(.061,.047,.064),float3(.32,.48,.62),n.y*.5+.5);
    if(mine){
        float t=frac((world.z+2)*.095);
        L=normalize(float3(6-p.x,10-p.y,5-10*t));
        key=lerp(float3(.11,1,1.2),float3(1.9,.52,.12),.5+.5*sin(world.z*.124));
        diffuse=saturate(dot(n,L))*(1.15+.5*cos(world.z*1.2));
        ambient*=.67;
    }
    if(row(11).w==3){
        float3 delta=world-row(10).xyz;
        float3 flash=world-row(8).xyz;
        float alarm=pow(saturate(cos(tm*2+world.x*.52)),8);
        float pulse=pow(saturate(cos(length(delta)*2.4-tm*4)),16);
        ambient=float3(.14,.22,.32)+.19*n.y*n.y;
        ambient+=float3(1.65,.51,.05)*(1+2.4*pulse)/(1+dot(delta,delta)*.18)*(1-row(10).w);
        ambient+=float3(.08,.93,1.44)*exp(-abs(world.z-14)*.72)*(.35+row(10).w);
        ambient+=float3(.93,.17,.03)*alarm*smoothstep(10.,16.,abs(world.x));
        ambient+=float3(5,1.7,.26)*pow(row(11).y,3)/(1+.31*dot(flash,flash));
        key=float3(1.1,.88,.61);
        if(c.kind==30&&n.y>.95){
            float2 plate=abs(frac((world.xz+1)*.5)-.5);
            base*=.83+.17*step(.39,max(plate.x,plate.y));
            if(all(abs(plate-.396)<.016))base=float3(.74,.54,.29);
        }
    }
    float spec=pow(saturate(dot(n,normalize(L-d))),mat==1?66:31);
    float3 rgb=base*(ambient+key*diffuse)+key*spec*(mat==8?.06:.36)*diffuse;
    if(mat==3||mat==6){
        float3 rainbow=.5+.5*cos(9*facing+float3(0,2,4)+variation);
        rgb+=rainbow*(mat==6?.54:.19)+base*rim;
    }
    float reach=options.y==1?60:options.y==2?100:options.y==3?160:220;
    if(options.y>0&&(mat==1||mat==2||mat==6)&&c.t<reach){
        float3 direction=reflect(d,n);
        float3 refl=secondary(p+n*.01,direction,eye,eclipse,tm);
        if(options.y>=3&&mat!=6&&c.t<60){
            float3 tangent=normalize(cross(direction,abs(direction.y)<.97?float3(0,1,0):float3(1,0,0)));
            float3 bitangent=cross(direction,tangent);
            int count=options.y==3?2:4;
            float blur=mat==1?.035:.018;
            float3 extra=0;
            [loop]for(int k=0;k<count;k++){
                float3 spread=k<2?tangent:bitangent;
                extra+=secondary(p+n*.01,normalize(direction+spread*((k%2==0?1:-1)*blur)),eye,eclipse,tm);
            }
            refl=lerp(refl,(refl+extra)/(count+1),saturate((60-c.t)/12));
        }
        rgb+=refl*(.16+.47*rim)*saturate((reach-c.t)*.1);
    }
    if(options.z>=4&&!mine&&row(11).w!=3&&mat==11&&world.y<row(3).w){
        float2 q=world.xz*4+world.y*.8;
        float band=abs(sin(q.x+1.4*sin(q.y+tm))+cos(q.y+1.6*sin(q.x-.63*tm)));
        rgb+=float3(.16,.62,.54)*exp(-10*band)*saturate(n.y)*(1-eclipse)*exp((world.y-row(3).w)*.38)*saturate(1-c.t/90);
    }
    if(c.tag==4)rgb*=.43;
    if(c.tag==1||c.tag==2)rgb+=rim*tint(c.tag)*.32;
    return rgb;
}
Primary MareePS(VOut i){
    Primary r;r.depth=0;r.color=1;
    float3 o=eyes[i.eye].xyz;float3 d=normalize(i.ray);
    float4 right=row(0),up=row(1),front=row(2),origin=row(3);
    float tm=up.w,e=row(4).w;
    float3 eye=o/right.w;
    bool cue=row(9).w>0;
    if(cue){
        eye-=row(9).xyz;
        right.xyz=row(13).xyz;up.xyz=row(14).xyz;front.xyz=row(15).xyz;
    }
    float4 plane=row(7),layout=row(18),guide=row(17),options=row(16);
    float3 overlay=0;
    float alphaHud=0;
    float dz=dot(d,front.xyz),offset=dot(eye,front.xyz);
    if(dz>0&&plane.z>offset){
        float3 pt=eye+d*((plane.z-offset)/dz);
        float2 uv=layout.xy*.5+plane.w*float2(dot(pt,right.xyz)-plane.x,plane.y-dot(pt,up.xyz));
        if(all(uv>=0)&&all(uv<layout.xy)){
            uint raw=board.Load(uint(layout.z)+(uint(uv.y)*uint(layout.x)+uint(uv.x))*4);
            float2 shift=abs(uv-float2(row(13).w,row(14).w));
            if(max(shift.x,shift.y)<8.5&&min(shift.x,shift.y)<1.5)raw=0xffffba47u;
            uint opacity=raw>>24;
            if(opacity>0){
                overlay=float3((raw>>16)&255,(raw>>8)&255,raw&255)/255.;
                if(opacity==255){
                    r.color.rgb=pow(overlay,2.1);
                    return r;
                }
                alphaHud=saturate(guide.w*opacity/200.);
            }
        }
        if(guide.z>offset&&guide.z>0&&!cue&&alphaHud==0){
            float3 ghost=eye+d*((guide.z-offset)/dz);
            float2 delta=abs(float2(dot(ghost,right.xyz),dot(ghost,up.xyz))-guide.xy)*layout.w;
            float2 edge=layout.xy*.5-delta;
            if(all(edge>=0)&&min(edge.x,edge.y)<3&&max(edge.x,edge.y)<54){
                overlay=float3(.25,.97,.93);
                alphaHud=.9;
            }
        }
    }
    bool mine=row(11).x>0,interior=row(11).w==3;
    if(interior)e=0;
    float low=params.w*length(i.ray),far=mine?312.:interior?180.:6300.;
    float3 col=0;float3 trans=1;float distanceHit=far;
    float3 ray=d,src=o;
    bool liquid=!mine&&!interior&&abs(d.y)>.0001;
    int layers=int(options.w);
    [loop]for(int j=0;j<layers;j++){
        Contact c=visit(src,ray,low,far,i.eye,true);
        float water=(origin.w-origin.y-src.y)/(abs(ray.y)>.0001?ray.y:.0001);
        if(liquid&&water>low&&water<c.t){
            float3 p=src+ray*water;float3 wp=p+origin.xyz;
            float3 n=normalize(float3(.04*sin(2*wp.x+tm)+.028*cos(4*wp.z+tm),1,.055*cos(wp.x+wp.z-tm)));
            if(options.z>=2&&water<120){
                float2 uvWater=wp.xz;
                float2 ripple=float2(cos(dot(uvWater,float2(14,8))+tm*2.8),sin(dot(uvWater,float2(-9,17))-tm*3.7));
                n=normalize(n+float3(ripple.x,0,ripple.y)*.021*saturate(1-water/120));
            }
            if(ray.y>0)n=-n;
            float f=.09+.89*pow(1-saturate(-dot(n,ray)),5);
            float3 reflected=reflect(ray,n);
            float3 glint=float3(.19,.39,.45);
            if(options.z>0)glint=secondary(p+n*.01,reflected,i.eye,e,tm);
            col+=trans*f*glint;
            if(options.z>=3&&ray.y<0&&c.pigment.w==11&&c.t-water<2.4){
                float foam=noise(float3(wp.xz*3,tm*.75));
                float edge=saturate(1-(c.t-water)*abs(ray.y)*1.6);
                float white=edge*smoothstep(.38,.65,foam+.22*edge)*saturate(1-water/180);
                col+=trans*white*float3(.55,.79,.76);
                trans*=1-.65*white;
            }
            trans*=(1-f)*float3(.36,.76,.78);
            ray=normalize(lerp(ray,-n,.18));src=p;liquid=false;low=.008;continue;
        }
        if(c.id==Invalid){
            float3 backdrop;
            if(interior){
                float2 xy=float2(dot(ray,right.xyz),dot(ray,up.xyz));
                backdrop=lerp(float3(.007,.014,.031),float3(.039,.109,.15),exp(-3.*dot(xy,xy)));
            }else backdrop=mine?float3(.024,.061,.071):sky(ray,e,tm);
            col+=trans*backdrop;break;
        }
        float3 p=src+ray*c.t;
        distanceHit=min(distanceHit,length(p-o));
        float rim=pow(1-saturate(-dot(c.norm,ray)),3);
        if(c.tag==5||c.tag==6||c.tag==7||c.tag==8||c.tag==9||c.tag==10||c.pigment.w==9){
            float3 ink=tint(c.tag);float alpha=.095+.47*rim;
            if(c.tag==7){
                float pulse=pow(saturate(cos(c.local.y*72-tm*5)),14);
                alpha=.024+rim*.52+.15*pulse;
            }else if(c.tag==8){
                ink=float3(.27,.28,.29);alpha=.42*noise(c.local*4+tm*.55);
            }else if(c.tag==5||c.tag==6||c.tag==10){
                alpha=.18+.34*rim+.22*step(.87,frac(p.y*5-tm));
            }else{
                ink=.46+.44*cos(5*rim+float3(0,2,4)+p.y*2);
                float3 bend=refract(ray,c.norm,.89);
                ray=normalize(lerp(ray,bend,.43));
                trans*=exp(-float3(.09,.035,.017)/max(.23,1-rim));
            }
            col+=trans*ink*alpha;trans*=1-alpha;
            if(j+1==layers)col+=trans*float3(.048,.092,.12);
            src=p;low=.003;continue;
        }
        col+=trans*shade(c,p,ray,tm,e,i.eye,mine);break;
    }
    float3 haze=mine?float3(.048,.17,.21):lerp(float3(.67,.49,.39),float3(.19,.22,.32),e);
    float density=mine?.012:row(11).w==0?.0026/max(1.,right.w*.023):.00117;
    if(distanceHit<far&&!interior)col=lerp(haze,col,exp(-distanceHit*density));
    if(origin.y<origin.w&&!mine&&!interior)col=lerp(float3(.013,.086,.12),col*float3(.36,.83,.92),exp(-distanceHit*.038));
    if(front.w==1&&row(12).w>0){
        float3 delta=row(12).xyz-o;float h=length(cross(d,normalize(delta)));
        if(dot(delta,d)>0)col+=float3(.06,.73,.92)*exp(-h*150);
    }
    if(interior&&row(8).w>0)col*=float3(.42,.56,.74);
    if((front.w==0||front.w==3)&&row(5).w>0){
        float3 a=row(5).xyz-o,b=row(6).xyz;
        float k=dot(d,b),u=(dot(d,a)*k-dot(a,b))/max(1.e-5,1-k*k);
        float v=dot(a+b*u,d);
        float h=length(a+b*u-d*v)/max(.00001,v);
        if(u>0&&v>0&&v<distanceHit&&u<length(row(4).xyz-row(5).xyz))
            col+=float3(.03,1,1)*.7*exp(-h*330);
    }
    r.color.rgb=ramp(col);
    if(alphaHud>0)r.color.rgb=pow(lerp(pow(r.color.rgb,1./2.1),overlay,alphaHud),2.1);
    return r;
}
