#include "../src/core/MarineLight.inc"
#include "common.hlsli"
#include "smoke.hlsli"
#include "membrane_shared.hlsli"
#include "debris_layout.hlsli"
#include "projectile_overlay.hlsli"
#include "phosphor_glyphs.hlsli"
#include "forest_fog.hlsli"
// Emissive decorative tongues only. No heat is inferred from the image.
float3 SmokeComposite(float3 color,float3 ray,float limit,uint view,float2 uv){
    float3 o=smokeEye[view].xyz,d=SmokeVector(ray);
    [branch]if(SmokeCovered(uv,flameBounds[view])){
        [loop]for(uint k=0;k<8;++k){
            float4 source=flameSources[k];
            if(k>=2&&source.w<=0)continue;
            float power=k<2?1:source.w;
            float3 local=o-source.xyz;
            float along=clamp(-dot(local,d),0.f,limit);
            float3 closest=local+d*along;
            if(dot(closest,closest)>1.44f)continue;
            [unroll]for(uint j=0;j<5;++j){
                float phase=flameSources[0].w*(8.f+j)+4.8f*k+2.4f*j;
                float h=.22f+.085f*sin(phase)+.06f*cos(phase*1.61f);
                float3 center=float3(.16f*sin(2.4f*j)+.035f*sin(phase),.15f+h,.13f*cos(2.4f*j));
                if(k>=2){
                    h*=power;
                    center.y-=.22f*(2-power);
                    center.x+=.045*sin(phase*.72);
                }
                float3 scale=rcp(float3(.105f,max(.005,h),.105f));
                float3 v=(local-center)*scale,w=d*scale;
                float t=clamp(-dot(v,w)/dot(w,w),0.f,limit);
                float3 radial=v+t*w;
                float glow=saturate(1.f-dot(radial,radial));
                color+=float3(4.f,1.2f*glow,.09f)*glow*power;
            }
        }
    }
    [branch]if(!SmokeCovered(uv,smokeBounds[view]))return color;
    float transmission=SmokeTransmission(o,d,limit,uv,view);
    float3 ash=lerp(float3(.094f,.091f,.089f),float3(.38f,.39f,.40f),transmission)
        *(.12f+.88f*SkyAmbient());
    return lerp(ash,color,transmission);
}

struct Out {float4 position:SV_Position;float2 uv:TEXCOORD0;nointerpolation uint view:TEXCOORD1;};
Out Fullscreen(uint id:SV_VertexID,uint view:SV_ViewID){Out o;o.uv=float2((id<<1)&2,id&2);o.position=float4(o.uv*float2(2,-2)+float2(-1,1),0,1);o.view=view;return o;}
float3 ACES(float3 x){return saturate((x*(2.51*x+.03))/(x*(2.43*x+.59)+.14));}

float AtmosphereShadow(float3 p,float3 light,float shadowSlot){
    [branch]if(shadowSlot<0)return 1.0;
    uint slot=(uint)shadowSlot;
    float3 d=p-light,ad=abs(d);
    uint face=ad.x>=ad.y&&ad.x>=ad.z?(d.x>=0?0:1):ad.y>=ad.z?(d.y>=0?2:3):(d.z>=0?4:5);
    float4 clip=mul(float4(p,1),shadowVP[slot*6+face]);
    if(clip.w<=0)return 1.0;
    float3 ndc=clip.xyz/clip.w;
    if(ndc.z<0||ndc.z>1||any(abs(ndc.xy)>1))return 1.0;
    float2 uv=ndc.xy*float2(.5,-.5)+.5,tile=float2((slot%2)*3+face%3,(slot/2)*2+face/3);
    Texture2D<float> atlas=ResourceDescriptorHeap[ShadowAtlas];
    SamplerComparisonState comparison=SamplerDescriptorHeap[1];
    return atlas.SampleCmpLevelZero(comparison,(clamp(uv,.5/512,1-.5/512)+tile)/float2(6,4),ndc.z+.0006);
}

struct SpherePath {
    float3 ray;
    float entry,exit,sceneDistance;
};

float3 ViewRay(float2 uv,uint view){
    return normalize(EyeVector(uv,.0001f,view));
}

// VR-only pause panel: the same physical plane is sampled from both eyes.
float3 PauseComposite(float3 world,float2 uv,uint view,inout float depth){
    const float3 origin=eye[view].xyz,ray=ViewRay(uv,view);
    const float denom=dot(ray,pauseNormal.xyz);
    const float3 behind=world*.58f;
    if(denom<.01f)return behind;
    const float distance=dot(pauseOrigin.xyz-origin,pauseNormal.xyz)/denom;
    if(distance<=0.f)return behind;
    const float3 hit=origin+ray*distance;
    const float3 delta=hit-pauseOrigin.xyz;
    const float2 q=float2(dot(delta,pauseRight.xyz)/pauseRight.w,
        -dot(delta,pauseUp.xyz)/pauseUp.w);
    if(any(abs(q)>1.f))return behind;
    const float2 p=(q*.5f+.5f)*float2(720.f,480.f);
    const float4 clip=mul(float4(hit,1.f),vp[view]);
    depth=saturate(clip.z/max(.0001f,clip.w));
    float3 panel=float3(.024f,.036f,.045f);
    if(p.y<60.f)panel=float3(.058f,.090f,.103f);
    if(p.y>=70.f&&p.y<406.f){
        const uint row=min(7u,uint((p.y-70.f)/42.f));
        const float y=70.f+42.f*row;
        if(p.x>18.f&&p.x<702.f&&p.y<y+37.f){
            const bool selected=row==pauseMeta.y;
            panel=selected?float3(.13f,.27f,.29f):float3(.042f,.060f,.071f);
            if(selected&&p.x<23.f)panel=float3(.40f,.77f,.73f);
            panel+=float3(.82f,.91f,.92f)*Word(p,float2(32.f,y+9.f),pauseRows[row],2.65f);
            panel+=float3(.58f,.86f,.79f)*Word(p,float2(404.f,y+9.f),pauseValues[row],2.5f);
        }
    }
    panel+=float3(.83f,.94f,.94f)*Word(p,float2(25.f,10.f),uint4(0x4953414fu,0x202d2053u,0x53554150u,0x45u),3.0f);
    panel+=float3(.60f,.83f,.80f)*Word(p,float2(390.f,12.f),pauseTitle,2.6f);
    panel+=float3(.64f,.73f,.74f)*Word(p,float2(25.f,39.f),pauseDetail,2.0f);
    if(p.y>410.f){
        panel+=float3(.73f,.83f,.85f)*Word(p,float2(25.f,424.f),
            pauseMeta.z<3u?uint4(0x4e452041u,0x52455254u,0x0u,0x0u):uint4(0x41532041u,0x47455655u,0x45445241u,0x52u),2.1f);
        panel+=float3(.73f,.83f,.85f)*Word(p,float2(390.f,424.f),uint4(0x45522042u,0x52554f54u,0x0u,0x0u),2.1f);
        if(pauseMeta.z==3u){
            panel+=float3(.63f,.73f,.75f)*Word(p,float2(25.f,450.f),uint4(0x55412058u,0x58u,0x0u,0x0u),2.1f);
            panel+=float3(.63f,.73f,.75f)*Word(p,float2(390.f,450.f),uint4(0x53552059u,0x454e49u,0x0u,0x0u),2.1f);
        }
    }
    return saturate(panel);
}

bool TraceSphereRay(float2 uv,float depth,uint view,float4 sphere,float3 ray,out SpherePath path){
    path=(SpherePath)0;
    const float3 origin=eye[view].xyz;
    path.ray=ray;
    const float3 relative=origin-sphere.xyz;
    const float b=dot(relative,path.ray);
    const float3 closest=relative-b*path.ray;
    const float discriminant=sphere.w*sphere.w-dot(closest,closest);
    if(discriminant<=0.f)return false;
    const float chord=sqrt(discriminant);
    path.entry=-b-chord;
    path.exit=-b+chord;
    if(path.exit<=0.f)return false;
    path.sceneDistance=depth>0.f?length(EyeVector(uv,depth,view)):1.e20f;
    return true;
}
bool TraceSphere(float2 uv,float depth,uint view,float4 sphere,out SpherePath path){
    return TraceSphereRay(uv,depth,view,sphere,ViewRay(uv,view),path);
}
bool TraceAtmosphereSphere(float2 uv,float depth,uint view,out SpherePath path){
    return TraceSphere(uv,depth,view,atmosphereSphere,path);
}

float4 DecodeFloor(uint4 cell){
    const float mass=float(cell.x>>24u)/255.f;
    const float3 tint=float3(cell.x&255u,(cell.x>>8u)&255u,(cell.x>>16u)&255u)/255.f;
    const float metal=saturate(float(cell.y&65535u)/210.f);
    const float soil=saturate(float(cell.y>>16u)/210.f);
    const float melt=max(metal,soil);
    const float since=timing.z-float(max(1u,cell.z>>1u)-1u)/128.f;
    const float heat=cell.z==0u?0.f:saturate(1.f-since*.48f);
    const float3 molten=(cell.z&1u)!=0u?float3(.99f,.14f,.024f):float3(1.25f,.48f,.068f);
    const float3 crust=metal*float3(.17f,.11f,.064f)+soil*float3(.12f,.045f,.025f);
    return float4(tint*(.40f*mass)*(1.f-melt)+crust+molten*(heat*heat*melt),
                  saturate(.46f*mass+.68f*melt));
}

float DepositThickness(uint4 cell){
    const float dust=float(cell.x>>24u)/255.f;
    const float melt=saturate(float((cell.y&65535u)+(cell.y>>16u))/360.f);
    return max(.64f*dust,melt);
}

float4 SampleDeposit(StructuredBuffer<uint4> floorMap,float2 horizontal,uint base,
                     float worldY,out float height){
    const int size=int(DEBRIS_FLOOR_SIZE);
    const float2 grid=(horizontal*.5f+.5f)*float(size)-.5f;
    const int2 origin=clamp(int2(floor(grid)),0,size-2);
    const uint address=base+uint(origin.x+origin.y*size);
    uint4 a=floorMap[address],b=floorMap[address+1u];
    uint4 c=floorMap[address+size],d=floorMap[address+size+1u];
    height=0.f;
    if(((a.x|a.y)|(b.x|b.y)|(c.x|c.y)|(d.x|d.y))==0u)return 0.f;
    if(base==DEBRIS_TERRAIN_BASE){
        const float h=worldY-atmosphereSphere.y+atmosphereSphere.w+29.1262136f;
        a*=abs(asfloat(a.w)-h)<1.89320388f?1u:0u;
        b*=abs(asfloat(b.w)-h)<1.89320388f?1u:0u;
        c*=abs(asfloat(c.w)-h)<1.89320388f?1u:0u;
        d*=abs(asfloat(d.w)-h)<1.89320388f?1u:0u;
    }
    const float2 w=saturate(grid-float2(origin));
    const float4 heights=float4(DepositThickness(a),DepositThickness(b),
        DepositThickness(c),DepositThickness(d));
    height=lerp(lerp(heights.x,heights.y,w.x),lerp(heights.z,heights.w,w.x),w.y);
    const float2 slope=float2(lerp(heights.y-heights.x,heights.w-heights.z,w.y),
                             lerp(heights.z-heights.x,heights.w-heights.y,w.x));
    float4 pile=lerp(lerp(DecodeFloor(a),DecodeFloor(b),w.x),
                     lerp(DecodeFloor(c),DecodeFloor(d),w.x),w.y);
    pile.rgb*=clamp(1.f+dot(slope,float2(-.85f,1.25f)),.46f,1.56f);
    return pile;
}

float3 ShadeDebrisFloor(float3 color,StructuredBuffer<uint4> floorMap,
                        float3 origin,SpherePath path,float distance,bool front){
    const float radius=atmosphereSphere.w;
    const float3 local=origin+path.ray*distance;
    if(local.y>=0.f)return color;
    float height,displacedHeight;
    float4 pile=SampleDeposit(floorMap,local.xz/radius,1u,0.f,height);
    if(height<=0.f)return color;

    // Raise the inner surface under the crust, with a thicker buildup
    // on the membrane than on the island.
    const float inset=radius-min(.26f,.25f*radius)*height;
    const float b=dot(origin,path.ray);
    const float discriminant=b*b+inset*inset-dot(origin,origin);
    if(discriminant>0.f){
        const float t=-b+(front?-1.f:1.f)*sqrt(discriminant);
        if(t>0.f&&t<path.sceneDistance){
            const float3 at=origin+path.ray*t;
            const float4 lifted=SampleDeposit(floorMap,at.xz/radius,1u,0.f,displacedHeight);
            pile=lerp(pile,lifted,.75f);
        }
    }
    const float coverage=saturate(-local.y*5.f/radius);
    return color*(1.f-pile.a*coverage)+pile.rgb*coverage;
}

float3 ApplyDebrisFloor(float3 color,SpherePath path,uint view){
    [branch]if(debrisBindings.y==0xffffffffu)return color;
    const float3 origin=eye[view].xyz-atmosphereSphere.xyz;
    const float inverseRadius=rcp(atmosphereSphere.w);
    const float3 back=(origin+path.ray*path.exit)*inverseRadius;
    const float3 front=(origin+path.ray*path.entry)*inverseRadius;
    const bool seeBack=sphereScene.z==0u&&path.exit<path.sceneDistance&&back.y<0.f;
    const bool seeFront=sphereScene.z==0u&&path.entry>0.f&&path.entry<path.sceneDistance&&front.y<0.f;
    StructuredBuffer<uint4> floorMap=ResourceDescriptorHeap[debrisBindings.y];
    const uint occupied=floorMap[0].x;
    [branch]if(occupied==0u)return color;
    if(seeBack&&(occupied&1u)!=0u)color=ShadeDebrisFloor(color,floorMap,origin,path,path.exit,false);
    if((occupied&2u)!=0u&&path.sceneDistance>=max(0.f,path.entry)&&path.sceneDistance<path.exit){
        const float3 at=origin+path.ray*path.sceneDistance;
        if(sphereScene.z!=0u&&any(abs(at.xz)>atmosphereSphere.w))return color;
        float relief;
        float4 pile=SampleDeposit(floorMap,at.xz*inverseRadius,DEBRIS_TERRAIN_BASE,
                                 at.y+atmosphereSphere.y,relief);
        if(relief>0.f&&path.ray.y<-.12f){
            const float lift=min(.09f,.045f*relief/-path.ray.y);
            float shiftedHeight;
            const float4 raised=SampleDeposit(floorMap,(at-path.ray*lift).xz*inverseRadius,
                DEBRIS_TERRAIN_BASE,at.y+atmosphereSphere.y,shiftedHeight);
            pile=lerp(pile,raised,.65f);
        }
        color=color*(1.f-pile.a)+pile.rgb;
    }
    if(seeFront&&(occupied&1u)!=0u)color=ShadeDebrisFloor(color,floorMap,origin,path,path.entry,true);
    return color;
}

float3 ShadeAtmosphere(float3 scene,SpherePath path,uint view,bool resting,float4 volume,
                       float4 fog,float3 light,float4 emission,float shadowSlot){
    [branch]if(fog.w<=0.f)return scene;
    const float first=max(0.f,path.entry),last=min(path.exit,path.sceneDistance);
    [branch]if(last<=first)return scene;
    const float3 origin=eye[view].xyz;
    float3 samplePosition=origin+path.ray*((first+last)*.5);
    float ground=exp(-max(0.0,samplePosition.y-volume.y+volume.w*.25)*.65);
    float cloud=exp(-abs(samplePosition.y-volume.y-volume.w*.35)*1.1);
    float drift=.88;
    float3 haze=fog.rgb*.035;
    [branch]if(!resting){
        drift+=.12*sin(dot(samplePosition,float3(.83,.23,.61))+timing.z*.16);
        float3 toLight=light-samplePosition;
        float distanceSquared=dot(toLight,toLight);
        float3 eyeToLight=light-origin;
        float phase=.22+.78*pow(saturate(dot(path.ray,eyeToLight*rsqrt(max(dot(eyeToLight,eyeToLight),.000001)))),4);
        float illumination=emission.w*AtmosphereShadow(samplePosition,light,shadowSlot)*phase/(848.336316f+distanceSquared);
        haze+=emission.rgb*illumination*.08;
    }
    float opacity=1-exp(-(last-first)*fog.w*(ground+.3*cloud)*drift);
    return scene*(1-opacity)+haze*opacity;
}
float3 ApplyAtmosphere(float3 scene,SpherePath path,uint view,bool resting){
    return ShadeAtmosphere(scene,path,view,resting,atmosphereSphere,atmosphereColor,
                          atmosphereLight.xyz,atmosphereEmission,atmosphereParams.x);
}

float2 MembraneUV(float3 normal){
    float2 p=normal.xy/(abs(normal.x)+abs(normal.y)+abs(normal.z));
    if(normal.z<0.f)p=(1.f-abs(p.yx))*float2(p.x>=0.f?1.f:-1.f,p.y>=0.f?1.f:-1.f);
    const float size=float(membraneField.y);
    return (1.f+(p*.5f+.5f)*(size-2.f))/size;
}

struct MembraneOptics {
    float3 glow;
    float transmission;
    float2 shift;
    float depth;
};

MembraneOptics ShadeMembrane(SpherePath path,float2 uv,uint view,bool refract){
    MembraneOptics optics=(MembraneOptics)0;
    optics.transmission=1.f;
    const float surfaceDistance=path.entry>0.f?path.entry:path.exit;
    if(path.sceneDistance<=surfaceDistance)return optics;

    const float3 world=eye[view].xyz+path.ray*surfaceDistance;
    const float3 surface=(world-atmosphereSphere.xyz)/atmosphereSphere.w;
    Texture2D<float4> field=ResourceDescriptorHeap[membraneField.x];
    SamplerState linearClamp=SamplerDescriptorHeap[2];
    const float4 film=field.SampleLevel(linearClamp,MembraneUV(surface),0.f);
    const float3 lamp=atmosphereLight.xyz-world;
    const float lampPower=max(atmosphereEmission.w,0.f)/(1.f+dot(lamp,lamp));
    const MembraneLiquid liquid=MembraneLiquidOptics(path.ray,surface,film,membraneOptics.x,atmosphereEmission.rgb*lampPower);
    optics.transmission=liquid.transmission;
    optics.glow=liquid.glow;

    [branch]if(membraneAnimation.w>0.f&&path.entry>0.f&&path.sceneDistance>path.exit){
        const float chord=(path.exit-path.entry)/atmosphereSphere.w;
        const float3 farSide=surface+path.ray*chord;
        const float farCrest=field.SampleLevel(linearClamp,MembraneUV(farSide),0.f).w;
        optics.glow+=float3(.035f,.15f,.11f)*farCrest*.30f*saturate(chord*5.f);
    }

    [branch]if(refract&&membraneOptics.y>0.f){
        const float gap=path.sceneDistance-surfaceDistance;
        const float strength=saturate(gap/max(.1f,atmosphereSphere.w*.48f))*saturate(liquid.facing*6.f);
        const float4 clip=mul(float4(world,1.f),vp[view]);
        const float pixels=membraneOptics.y*float(outputDimensions.x)/2720.f;
        optics.shift=MembraneLiquidShift(liquid,surface,uv,vp[view],strength,pixels);
        optics.depth=clip.z/max(clip.w,.0001f);
    }
    optics.glow*=membraneTint.rgb;
    return optics;
}

float2 PresentSourcePixel(float2 outputPixel){
    float2 pixel=outputPixel*float2(Width,Height)/float2(outputDimensions.xy);
#ifdef OASIS_DLSS_FRAME
    pixel+=dlssJitter.xy;
#endif
    return pixel;
}

uint2 PresentSourceCoord(float2 pixel){
    return uint2(clamp(pixel,0.f,float2(Width,Height)-1.f));
}

float PresentSceneDepth(uint2 xy,uint view){
#ifndef OASIS_DLSS_FRAME
    if(topology.y>1){
        Texture2DMSArray<float,4> depth=ResourceDescriptorHeap[DepthMS];
        float z=0.f;
        [unroll]for(uint k=0;k<4;k++)z=max(z,depth.Load(int3(xy,view),k));
        return z;
    }
#endif
    Texture2DArray<float> depth=ResourceDescriptorHeap[DepthMS];
    return depth.Load(int4(xy,view,0));
}

float3 LoadMergedSceneColor(Texture2DArray<float4> color,Texture2DArray<float4> reflection,
                            uint2 pixel,uint view){
    const int4 address=int4(pixel,view,0);
    return f16tof32(f32tof16(color.Load(address).rgb+reflection.Load(address).rgb));
}

float3 SampleMergedSceneColor(Texture2DArray<float4> color,Texture2DArray<float4> reflection,
                              float2 pixel,uint view){
    const float2 texel=pixel-.5f;
    const uint2 low=uint2(floor(texel));
    const uint2 high=min(low+1u,uint2(Width-1u,Height-1u));
    const float2 weight=frac(texel);
    const float3 top=lerp(LoadMergedSceneColor(color,reflection,low,view),
                         LoadMergedSceneColor(color,reflection,uint2(high.x,low.y),view),weight.x);
    const float3 bottom=lerp(LoadMergedSceneColor(color,reflection,uint2(low.x,high.y),view),
                            LoadMergedSceneColor(color,reflection,high,view),weight.x);
    return lerp(top,bottom,weight.y);
}

float3 PresentSceneColor(float2 outputPixel,float2 sourcePixel,uint2 xy,uint view,bool bent){
    SamplerState linearClamp=SamplerDescriptorHeap[2];
    float3 color;
#ifdef OASIS_DLSS_FRAME
    [branch]if(param2!=0u&&param2!=0xffffffffu){
        Texture2D<float4> upscaled=ResourceDescriptorHeap[NonUniformResourceIndex(dlssOutput[view])];
        [branch]if(bent)color=upscaled.SampleLevel(linearClamp,outputPixel/float2(outputDimensions.xy),0.f).rgb;
        else color=upscaled.Load(int3(uint2(outputPixel),0)).rgb;
    }else
#endif
    {
        Texture2DArray<float4> resolved=ResourceDescriptorHeap[ColorResolved];
        const float2 samplePixel=clamp(sourcePixel,.5f,float2(Width,Height)-.5f);
#ifdef OASIS_DLSS_FRAME
        color=resolved.SampleLevel(linearClamp,float3(samplePixel/float2(outputDimensions.xy),view),0.f).rgb;
#else
        [branch]if(param1!=0u){
            Texture2DArray<float4> reflection=ResourceDescriptorHeap[HistoryCurrent];
            [branch]if(bent)color=SampleMergedSceneColor(resolved,reflection,samplePixel,view);
            else color=LoadMergedSceneColor(resolved,reflection,xy,view);
        }else if(bent)color=resolved.SampleLevel(linearClamp,float3(samplePixel/float2(outputDimensions.xy),view),0.f).rgb;
        else color=resolved.Load(int4(xy,view,0)).rgb;
#endif
    }
#ifdef OASIS_DLSS_FRAME
    [branch]if(dlssOutput.z!=0xffffffffu){
        Texture2DArray<uint> marks=ResourceDescriptorHeap[dlssOutput.z];
        color=BlendProjectile(color,marks.Load(int4(uint2(outputPixel),view,0)));
    }
#endif
    return color;
}

float3 ApplyPassageRefraction(float3 color,float2 pixel,float2 uv,uint view,float4 pulse){
    const float age=pulse.w-1.f;
    const float phase=saturate(age/.18f);
    const float fade=1.f-phase;
    const float2 size=float2(outputDimensions.xy);
    const float2 offset=(uv-.5f)*float2(size.x/size.y,1.f);
    const float distance=length(offset);
    const float ring=distance-(.08f+.63f*phase);
    const float wave=sin(ring*24.f)*saturate(1.f-abs(ring)*3.7f);
    const float2 direction=offset/max(.08f,distance);
    const float3 ray=normalize(EyeVector(uv,.0001f,view));
    const float facing=.7f+.3f*abs(dot(ray,pulse.xyz));
    const float2 shift=direction*(.0045f+.008f*wave)*(fade*fade*facing*size.y);
    const float2 warped=clamp(pixel+shift,.5f,size-.5f);
    const float2 source=PresentSourcePixel(warped);
    const float3 sample=PresentSceneColor(warped,source,PresentSourceCoord(source),view,true);
    return lerp(color,sample,.76f*fade);
}

float2 WarpSphere(float2 uv,SpherePath path,uint view,float4 sphere,float wave){
    if(wave<=0.f||path.entry<=0.f)return 0.f;
    const float4 center=mul(float4(sphere.xyz,1.f),vp[view]);
    if(center.w<=0.f)return 0.f;
    const float2 radial=uv-(center.xy/center.w*float2(.5f,-.5f)+.5f);
    const float radius=max(length(radial),.0001f);
    const float chord=saturate((path.exit-path.entry)/(2.f*sphere.w));
    return radial*(wave*.5f*chord*chord/radius);
}
float3 CosmicBackground(float3 ray){
    if(solarSun.w>0.f)ray=Rotate(ray,solarOrientation);
    const float2 oct=ray.xy/(abs(ray.x)+abs(ray.y)+abs(ray.z));
    const float2 mapped=ray.z>=0.f?oct:(1.f-abs(oct.yx))*sign(oct);
    const float2 grid=(mapped*.5f+.5f)*192.f;
    const uint2 cell=uint2(clamp(floor(grid),0.f,191.f));
    uint seed=cell.x*1597334677u^cell.y*3812015801u;
    seed=(seed^(seed>>16u))*2246822519u;
    seed=(seed^(seed>>13u))*3266489917u;
    float3 background=float3(.008f,.013f,.021f)*SkyAmbient();
    float starVisibility=1.f;
    if(nativeSky.z>0.f){
        const float3 sd=normalize(solarSun.xyz-eye[0].xyz);
        background=DaySkyRadiance(ray,sd);
        starVisibility=1.f-smoothstep(-.309f,-.07f,SkyVertical(sd));
    }
    if(orbitalSky.x>10000.f){
        const float space=smoothstep(10000.f,100000.f,orbitalSky.x);
        background*=1.f-space;
        starVisibility=lerp(starVisibility,1.f,space);
    }
    if((seed&63u)>1u)return background;
    const float2 center=.25f+.5f*float2((seed>>8u)&255u,(seed>>16u)&255u)/255.f;
    const float star=1.f-smoothstep(.035f,.115f,length(frac(grid)-center));
    const float strength=.06f+float(seed>>24u)*(.24f/255.f);
    return background+float3(.77f,.87f,1.f)*(star*strength*starVisibility);
}
void CompositeSun(Out i,float3 ray,inout float3 color,inout float distance,inout float depth){
    [branch]if(solarSun.w<=0.f)return;
    const float3 origin=eye[i.view].xyz;
    const float3 delta=solarSun.xyz-origin;
    const float along=dot(delta,ray);
    const float radial=length(delta-along*ray)/solarSun.w;
    if((along<=0.f&&dot(delta,delta)>=solarSun.w*solarSun.w)||radial>=2.5f)return;
    const float3 glow=float3(1.f,.59f,.27f);
    if(along<distance)color+=glow*(.20f*exp2(-2.3f*radial*radial)*(1.f-smoothstep(1.f,2.5f,radial)))*SkyAmbient();
    if(radial>=1.f)return;
    const float halfChord=solarSun.w*sqrt(max(0.f,1.f-radial*radial));
    const float near=along-halfChord,far=along+halfChord;
    const float hit=near>0.f?near:far;
    if(hit<=0.f||hit>=distance)return;
    const float limb=saturate(halfChord/solarSun.w);
    const float high=smoothstep(0.f,.25f,SkyVertical(normalize(delta)));
    const float3 warmSun=lerp(float3(3.8f,1.56f,.40f),float3(7.2f,4.5f,2.2f),limb);
    color=lerp(warmSun,float3(7.2f,6.9f,6.3f),nativeSky.z>0.f?high:0.f)*SkyAmbient();
    distance=hit;
    const float4 clip=mul(float4(origin+hit*ray,1.f),vp[i.view]);
    depth=saturate(clip.z/max(.0001f,clip.w));
}
// One opposite lunar disc, in the existing sky composite, with correct
// depth against terrain/buildings. It does not allocate a second solar pass.
void CompositeMoon(Out i,float3 ray,inout float3 color,inout float distance,inout float depth){
    [branch]if(nativeSky.z<=0.f||nativeSky.x<=0.f)return;
    const float3 origin=eye[i.view].xyz;
    const float3 center=atmosphereLight.xyz;
    const float radius=length(center-origin)*.00465f;
    const float3 delta=center-origin;
    const float along=dot(delta,ray);
    const float radial2=dot(delta-along*ray,delta-along*ray)/(radius*radius);
    if(along<=0.f||radial2>=1.f)return;
    const float hit=along-radius*sqrt(1.f-radial2);
    if(hit<=0.f||hit>=distance)return;
    const float3 normal=(origin+hit*ray-center)/radius;
    const float mottling=.72f+.12f*sin(dot(normal,float3(8.f,15.f,6.f)))*sin(dot(normal,float3(17.f,-5.f,10.f)));
    const float limb=.60f+.40f*sqrt(1.f-radial2);
    color=lerp(color,float3(.52f,.56f,.64f)*mottling*limb,nativeSky.x);
    distance=hit;
    const float4 clip=mul(float4(origin+hit*ray,1.f),vp[i.view]);
    depth=saturate(clip.z/max(.0001f,clip.w));
}
float3 PairMarks(Out i,float3 color){
    [branch]if(projectileOverlay.z!=0xffffffffu){
        Texture2DArray<uint> marks=ResourceDescriptorHeap[projectileOverlay.z];
        return BlendProjectile(color,marks.Load(int4(min(uint2(i.uv*float2(outputDimensions.xy)),outputDimensions.xy-1u),i.view,0)));
    }
    return color;
}

#include "target_hud.hlsli"

// Stable world-space ecology for the flat, forested extension. The authored
// atlas remains authoritative wherever its original habitat has coverage.
uint ExtensionFogHash(uint n){
    n^=n>>16u;n*=0x7feb352du;n^=n>>15u;n*=0x846ca68bu;n^=n>>16u;return n;
}
float ExtensionFogNoise(float2 p,uint salt){
    const int2 cell=int2(floor(p));
    float2 a=frac(p);a=a*a*(3.f-2.f*a);
    const uint2 q=asuint(cell);
    const uint x=q.x*0x9e3779b9u,z=q.y*0x85ebca6bu;
    const uint xx=(q.x+1u)*0x9e3779b9u,zz=(q.y+1u)*0x85ebca6bu;
    const float scale=1.f/16777215.f;
    return lerp(lerp(float(ExtensionFogHash(x^z^salt)&0xffffffu),
                     float(ExtensionFogHash(xx^z^salt)&0xffffffu),a.x),
                lerp(float(ExtensionFogHash(x^zz^salt)&0xffffffu),
                     float(ExtensionFogHash(xx^zz^salt)&0xffffffu),a.x),a.y)*scale;
}
struct Present {float4 color:SV_Target0;float depth:SV_Depth;};
// Local bioluminescence in the existing stereo composite. The opaque depth
// stops the luminous core and atmospheric halo; the nearest surface receives
// a tiny local tint. No ray queries, additional light clusters or bloom pass.
// Same ecological density law as the existing fog pass.
bool RadialAtmosphere(){return dot(radialAir.xyz,radialAir.xyz)>.5f;}
float MicroFogDensity(float3 p,float d,float heightAboveGround=-1.f){
    const bool extended=forestFogExtension.w!=0.f;
    const float fogAltitude=float(forestFogBinding.z)*.01f;
    const float contrast=forestFogStyle.y;
            float ground=forestAtmosphere.w;
            float horizontal=1.f;
            // Same 10 m cell-center eligibility as TerrainExpansion.
            const float2 tileCenter=(floor(p.xz/10.f)+.5f)*10.f;
            const bool extensionCell=extended&&(forestFogExtension.w<0.f?
                all(abs(p.xz-forestFogExtension.xy)<=-forestFogExtension.w):
                length(tileCenter-forestFogExtension.xy)<=forestFogExtension.w);
            if(extended||RadialAtmosphere()){
                ground=forestFogExtension.z;
                horizontal=0.f;
                if(extensionCell||RadialAtmosphere()){
                    const float broad=ExtensionFogNoise(p.xz/float2(18.f,12.f),0x41544d31u);
                    const float fine=ExtensionFogNoise(p.xz/float2(5.f,8.f),0x464f4732u);
                    // Flat extension has no authored waterway. Preserve the
                    // atlas's broad/fine habitat scales and forest retention.
                    const float retention=.12f+.34f*broad+.16f*fine+.38f*.65f;
                    const float exposure=(1.f-.65f)*(.55f+.45f*broad);
                    horizontal=lerp(1.f,(.35f+1.45f*retention)*(1.f-.42f*exposure),contrast);
                }
            }
            [branch]if(!RadialAtmosphere()&&forestFogBinding.x!=0xffffffffu){
                Texture2D<float4> field=ResourceDescriptorHeap[forestFogBinding.x];
                SamplerState linearClamp=SamplerDescriptorHeap[2];
                const float2 fieldUv=(p.xz-forestFogBounds.xy)*forestFogBounds.zw;
                const float4 habitat=field.SampleLevel(linearClamp,saturate(fieldUv),0.f);
                const float authoredGround=forestFogStyle.z+habitat.a*forestFogStyle.w;
                const float edge=saturate(1.f-512.f*max(max(-fieldUv.x,-fieldUv.y),max(fieldUv.x-1.f,fieldUv.y-1.f)));
                // Independent ecological inputs for later weather control:
                // static retention, river humidity and open-canopy exposure.
                const float retention=habitat.r;
                const float humidity=habitat.g;
                const float exposure=habitat.b;
                const float local=(.35f+1.45f*retention+.55f*humidity)*(1.f-.42f*exposure);
                const float authored=lerp(1.f,local,contrast)*edge;
                if(extensionCell){
                    // The old atlas's R channel already includes land
                    // coverage. Fade to extension ecology over its shoreline
                    // rather than fading the whole forest atmosphere to zero.
                    const float weight=smoothstep(0.f,.12f,habitat.r)*edge;
                    ground=lerp(ground,authoredGround,weight);
                    horizontal=lerp(horizontal,authored,weight);
                }else{
                    ground=authoredGround;
                    horizontal=authored;
                }
            }
            const float height=RadialAtmosphere()?(heightAboveGround>=0.f?heightAboveGround:
                radialAir.w+dot(p-weatherPlayer.xyz,radialAir.xyz)):p.y-ground;
            const float h=abs(max(0.f,height)-fogAltitude);
            // Continuous near-ground shoulder, then a long declining tail.
            const float vertical=rcp(1.f+.30f*h*h)*(1.f-smoothstep(9.f,16.f,h));
            // Local optical budget: stable world noise, soft viewer-distance fade.
            if(nativeSky.z>0.f)horizontal*=1.f-smoothstep(80.f,110.f,d);
            if(shuttleWashAxis.w>0.f&&d<8.f){
                const float3 wash=ShuttleWashAt(p);horizontal*=1.f-.65f*saturate(length(wash));
            }

    return vertical*horizontal;
}
float3 MicroFogScatter(float3 origin,float3 ray,float surfaceDistance){
    if(microInfo.x==0u||forestAtmosphere.x<=0.f)return 0.f;
    float3 scatter=0.f;
    [loop]for(uint j=0;j<microInfo.x;++j){
        const Light source=microLights[j];
        const float3 delta=source.positionRadius.xyz-origin;
        const float along=dot(delta,ray);
        const float perp2=max(0.f,dot(delta,delta)-along*along);
        // Preserve the accepted firefly's atmospheric footprint.
        const float radius=source.parameters.z==0.f?min(.28f,source.positionRadius.w):source.positionRadius.w;
        if(perp2>=radius*radius)continue;
        const float halfLength=sqrt(radius*radius-perp2);
        const float start=max(0.f,along-halfLength),end=min(min(surfaceDistance,110.f),along+halfLength);
        if(end<=start)continue;
        const float stepLength=(end-start)/3.f;
        [unroll]for(uint k=0;k<3u;++k){
            const float d=start+(float(k)+.5f)*stepLength;
            const float3 p=origin+ray*d;
            float3 l;float dist;
            const float3 irradiance=MicroIrradiance(source,p,l,dist);
            // Isotropic single scatter; soft cap near emitter for scatter only.
            const float density=MicroFogDensity(p,d);
            scatter+=min(irradiance,2.f.xxx)*(forestAtmosphere.x*.064f*density*stepLength/(4.f*Pi))*(source.parameters.z==0.f? .12f:1.f);
        }
    }
    return scatter;
}

// Reconstruct an actual visible surface from current depth. The three
// records are world-space contact anchors, never an image/history trail.
float3 FireflyComposite(float3 color,float2 uv,float3 ray,float surfaceDistance,bool hasSurface,uint view){
    const uint count=min(forestFogBinding.w,24u);
    [branch]if(count==0u)return color;
    const float4 bounds=fireflyScreenBounds[view];
    [branch]if(any(uv<bounds.xy)||any(uv>bounds.zw))return color;
    const float3 origin=eye[view].xyz;
    const float3 surface=origin+ray*(hasSurface?surfaceDistance:0.f);
    float3 glow=0.f;
    [loop]for(uint index=0u;index<count;++index){
        const float4 fly=fireflies[index];
        const float3 delta=fly.xyz-origin;
        const float along=dot(delta,ray);
        const float strength=abs(fly.w);
        const float3 tint=fly.w<0.f?float3(.66f,.025f,1.f):float3(.035f,.36f,1.f);
        // Core is millimetric, with a low-intensity centimetric optical halo.
        // Integrate only the segment before the first opaque surface.
        if(along>0.f){
            const float perpendicular2=max(0.f,dot(delta,delta)-along*along);
            if(perpendicular2<.28f*.28f){
                const float radial=sqrt(perpendicular2);
                const float halfChord=sqrt(max(0.f,.28f*.28f-perpendicular2));
                const float segment=max(0.f,min(surfaceDistance,along+halfChord)-max(0.f,along-halfChord));
                const float core=along<surfaceDistance?1.f-smoothstep(.0015f,.0055f,radial):0.f;
                const float halo=along<surfaceDistance?.075f*pow(saturate(1.f-radial/.045f),3.f):0.f;
                const float fog=(microInfo.y==0u?.19f:0.f)*saturate(forestAtmosphere.x)*segment/.56f*
                    pow(saturate(1.f-radial/.28f),2.f);
                // The visible insect is secondary to its reflected light.
                glow+=tint*strength*faunaFlight.y*(2.7f*core+halo+fog);
            }
        }
        if(hasSurface&&microInfo.y==0u){
            const float3 offset=surface-fly.xyz;
            const float d2=dot(offset,offset);
            if(d2<.22f*.22f){
                // A local, approximate bounce on visible bark, leaves or
                // nearby ground, never a light added to the global registry.
                const float fall=saturate(1.f-sqrt(d2)/.22f);
                glow+=tint*strength*.095f*fall*fall;
            }
        }
    }
    return color+glow;
}

// Five CL-864-inspired lights, not room lamps. Their luminous intensity
// is in candela; inverse-square illuminance is integrated over the projected
// lens / unresolved optical point spread. No additional scene light or pass.
float3 AviationBeaconComposite(float3 color,float2 pixel,float2 uv,uint view,float sceneZ){
    [branch]if(nativeSky.z<=0.f)return color;
    const float3 origin=eye[view].xyz;
    [unroll]for(uint j=0u;j<5u;++j){
        const float4 beacon=aviationBeacons[j];
        if(beacon.w<=0.f)continue;
        const float4 clip=mul(float4(beacon.xyz,1.f),vp[view]);
        if(clip.w<=.01f)continue;
        const float3 ndc=clip.xyz/clip.w;
        if(ndc.z<=0.f||ndc.z>1.f)continue;
        const float2 centerUV=ndc.xy*float2(.5f,-.5f)+.5f;
        const float2 center=centerUV*float2(outputDimensions.xy);
        // Angular resolution from the actual per-eye projection, including
        // the cropped FOV. Physical lens radius is 15 cm.
        const float3 delta=beacon.xyz-origin;
        const float d2=max(.01f,dot(delta,delta));
        const float distance=sqrt(d2);
        // _22 contains view pitch as well: derive a stable projection scale
        // from the length of the VP's vertical column instead.
        const float focalY=.5f*float(outputDimensions.y)*length(float3(vp[view]._12,vp[view]._22,vp[view]._32));
        const float radius=max(.85f,.15f*focalY/max(.01f,clip.w));
        const float halo=radius+clamp(2.5f+forestAtmosphere.x*5.f,2.5f,7.f);
        const float2 offset=pixel-center;
        const float radial2=dot(offset,offset);
        if(radial2>halo*halo)continue;
        if(any(centerUV<0.f)||any(centerUV>1.f))continue;
        // Test actual scene depth at the emitter and at the current pixel.
        // Allow the passive lens itself (30 cm housing) to be in front.
        const float centerZ=PresentSceneDepth(PresentSourceCoord(PresentSourcePixel(center)),view);
        if(centerZ>ndc.z&&length(EyeVector(centerUV,centerZ,view))<distance-.35f)continue;
        if(sceneZ>ndc.z&&length(EyeVector(uv,sceneZ,view))<distance-.35f)continue;
        const float vertical=abs(delta.y)/distance;
        // Horizontal omnidirectional main beam plus reduced vertical spill.
        const float beam=lerp(.12f,1.f,1.f-smoothstep(.035f,.24f,vertical));
        // Illuminance (lux) = I/r^2. Approximate the headset's angular PSF;
        // .02 is the scene exposure calibration, not additional lamp power.
        const float signal=.02f*beacon.w*beam*focalY*focalY/(d2*max(1.f,radius*radius));
        const float fog=saturate(forestAtmosphere.x);
        const float transmission=exp(-(.000035f+.00018f*fog)*distance);
        const float core=exp(-2.f*radial2/(radius*radius));
        const float spread=exp(-3.f*radial2/(halo*halo))*(1.f-smoothstep(.7f,1.f,sqrt(radial2)/halo));
        color+=float3(1.f,.012f,.006f)*min(signal,24.f)*transmission*(core+(.08f+.12f*fog)*spread);
    }
    return color;
}

// Clip a view ray to the finite physical beam, then solve the elliptical
// cone inequality inside that interval. No screen masks, billboard or
// arbitrary camera-relative sampling depth. Both eyes use the same world data.
bool ShuttleBeamInterval(float3 origin,float3 ray,float surfaceDistance,float3 lamp,float3 axis,
                         float3 right,float3 up,float2 slope,float apex,float range,
                         out float start,out float end){
    start=0.f;end=0.f;
    const float3 d=origin-lamp;
    const float b=dot(d,ray),c=dot(d,d)-range*range;
    const float discriminant=b*b-c;
    if(discriminant<=0.f)return false;
    const float root=sqrt(discriminant);
    float lo=max(0.f,-b-root),hi=min(surfaceDistance,-b+root);
    if(hi<=lo)return false;
    // Only the forward nappe; the radius sphere bounds even a side-on ray.
    const float z=dot(d,axis),dz=dot(ray,axis);
    if(abs(dz)<1.e-6f){if(z<=0.f)return false;}
    else if(dz>0.f)lo=max(lo,-z/dz);
    else hi=min(hi,-z/dz);
    if(hi<=lo)return false;
    // Work in normalized segment coordinates for numerical conditioning.
    float3 q=ShuttleBeamCoordinates(d+ray*lo,axis,right,up,slope);
    q.z+=apex;
    const float3 v=ShuttleBeamCoordinates(ray*(hi-lo),axis,right,up,slope);
    float a=dot(v.xy,v.xy)-v.z*v.z;
    float bb=2.f*(dot(q.xy,v.xy)-q.z*v.z);
    float cc=dot(q.xy,q.xy)-q.z*q.z;
    const float norm=max(1.e-20f,max(abs(a),max(abs(bb),abs(cc))));
    a/=norm;bb/=norm;cc/=norm;
    float r0=0.f,r1=1.f;
    if(abs(a)<1.e-7f){
        if(abs(bb)>1.e-7f)r0=r1=saturate(-cc/bb);
    }else{
        const float disc=bb*bb-4.f*a*cc;
        if(disc>0.f){
            const float k=-.5f*(bb+(bb>=0.f?1.f:-1.f)*sqrt(disc));
            if(abs(k)>1.e-12f){
                const float u=k/a,w=cc/k;
                r0=saturate(min(u,w));r1=saturate(max(u,w));
            }else r0=r1=saturate(-bb/(2.f*a));
        }
    }
    const float4 cuts=float4(0.f,r0,r1,1.f);
    bool hit=false;
    [unroll]for(uint j=0u;j<3u;++j){
        const float u=cuts[j],w=cuts[j+1u],mid=.5f*(u+w);
        if(w>u&&(a*mid+bb)*mid+cc<=0.f){
            if(!hit)start=lerp(lo,hi,u);
            end=lerp(lo,hi,w);hit=true;
        }
    }
    return hit&&end>start;
}
float ShuttleBeamSample(float3 origin,float3 ray,float t,float stepLength,float4 lamp,float3 axis,
                        float3 right,float3 up,float2 slope,float apex,float range){
    const float3 d=ray*t-lamp.xyz;
    const float d2=max(.0001f,dot(d,d)),r=sqrt(d2);
    const float profile=ShuttleBeamProfile(ShuttleBeamCoordinates(d,axis,right,up,slope),apex);
    if(profile<=0.f)return 0.f;
    const float fogAltitude=float(forestFogBinding.z)*.01f;
    const float height=RadialAtmosphere()?radialAir.w+dot(ray*t,radialAir.xyz):
        (origin.y-forestAtmosphere.w)+ray.y*t;
    const float h=abs(max(0.f,height)-fogAltitude);
    // Clear-air particulates exist at altitude; ground haze is additional.
    // Coefficients are scene exposure calibration, not an aerosol simulation.
    const float density=.075f*max(0.f,shuttleLampRange.z)+
        .22f*max(0.f,forestAtmosphere.x)/(1.f+.30f*h*h);
    const float fade=1.f-smoothstep(.55f,1.f,r/range);
    const float cosTheta=clamp(dot(d,-ray)/r,-1.f,1.f);
    // Modest forward scatter (HG phase, normalized relative to isotropic).
    const float inv=rsqrt(max(.01f,1.0625f-.5f*cosTheta));
    const float phase=.9375f*inv*inv*inv;
    const float transmission=exp(-density*(r+t)*.45f);
    return lamp.w*profile*fade*fade*phase*transmission*density*stepLength/(1.f+.025f*d2);
}
float3 ShuttleBeamVolume(uint view,float3 ray,float surfaceDistance){
    const float3 origin=eye[view].xyz;
    precise float3 relativeHull=(shuttleOrigin.xyz-origin)-eyeLow[view].xyz;
    float scatter=0.f;
    const float visibility=saturate(shuttleLampRange.w);
    const uint count=uint(clamp(ceil(shuttleBeamTuning.z*visibility),1.f,24.f));
    [loop]for(uint k=0u;k<2u;++k){
        const float4 lamp=float4(relativeHull+shuttleLamp[k].xyz,shuttleLamp[k].w),optical=shuttleLampAxis[k];
        const float range=shuttleLampRange[k];
        if(lamp.w<=0.f||range<=0.f||dot(optical.xyz,optical.xyz)<.5f)continue;
        const float3 axis=normalize(optical.xyz);
        float3 right,up;float2 slope;float apex;
        ShuttleBeamBasis(axis,optical.w<-1.5f,optical.w,right,up,slope,apex);
        float lo,hi;
        if(!ShuttleBeamInterval(float3(0,0,0),ray,surfaceDistance,lamp.xyz,axis,right,up,slope,apex,range,lo,hi))continue;
        // Concentrate quadrature near the emitter, on either side of the
        // closest point of the ray. Every step integrates its actual length.
        const float closest=clamp(dot(lamp.xyz,ray),lo,hi);
        const float nearSpan=closest-lo,farSpan=hi-closest;
        uint nearCount=0u;
        if(nearSpan>1.e-5f){
            if(farSpan<=1.e-5f)nearCount=count;
            else if(count>1u)nearCount=uint(clamp(round(float(count)*sqrt(nearSpan)/(sqrt(nearSpan)+sqrt(farSpan))),1.f,float(count-1u)));
            else nearCount=nearSpan>farSpan?1u:0u;
        }
        if(count==1u){
            scatter+=ShuttleBeamSample(origin,ray,.5f*(lo+hi),hi-lo,lamp,axis,right,up,slope,apex,range);
            continue;
        }
        [loop]for(uint j=0u;j<count;++j){
            const bool nearSide=j<nearCount;
            const uint sideCount=nearSide?nearCount:count-nearCount;
            const uint index=nearSide?j:j-nearCount;
            const float span=nearSide?nearSpan:farSpan;
            const float a=float(index)/float(sideCount),b=float(index+1u)/float(sideCount);
            const float t=closest+(nearSide?-1.f:1.f)*span*.5f*(a*a+b*b);
            scatter+=ShuttleBeamSample(origin,ray,t,span*(b*b-a*a),lamp,axis,right,up,slope,apex,range);
        }
    }
    // Linear HDR energy, no hard screen-space brightness ceiling. Existing
    // ACES handles the final display response.
    return float3(.72f,.85f,1.f)*scatter*visibility*max(0.f,shuttleBeamTuning.y);
}

// CAPACITES absorption with a separate surface elevation in every live
// column. Clip against scene depth, including wheels, hands and the new dam.
float3 RiverTap(int2 p){
    uint k=RiverCode(p);
    float h=float(int(k<<16)>>16)*.001f;
    float depth=float((k>>16)&4095u)*.001f;
    float wet=saturate(depth*300.f);
    return float3(h*wet,wet,depth);
}
float2 RiverSurface(float2 xz){
    float2 v=RiverGrid(xz)-.5f;
    int2 p=int2(floor(v));
    float2 t=frac(v);
    float3 c=lerp(lerp(RiverTap(p),RiverTap(p+int2(1,0)),t.x),
                  lerp(RiverTap(p+int2(0,1)),RiverTap(p+1),t.x),t.y);
    return float2(c.x/max(c.y,.001f),c.z);
}
float3 RiverComposite(float3 color,float3 ray,float reach,uint view){
    const float3 o=riverEye[view].xyz,d=RiverVector(ray);
    // The two-lake crossing now writes real scene depth and uses lake PBR.
    // Keep volumetric absorption only for a submerged eye on that crossing.
    [branch]if(riverAxes[0].w>8.f){
        if(abs(o.x)>=riverAxes[0].w||abs(o.z)>=riverAxes[2].w)return color;
        const float2 water=RiverSurface(o.xz);
        if(o.y>=water.x||o.y<water.x-water.y)return color;
    }
    // Intersect a tight, sloping prism before making any grid reads.
    const float3 r=float3(o.x,o.y+o.x*riverAxes[1].w,o.z);
    const float3 v=float3(d.x,d.y+d.x*riverAxes[1].w,d.z);
    const float3 inv=sign(v+1.e-10f)/max(abs(v),1.e-7f);
    const float3 a=(float3(-riverAxes[0].w,riverBounds.x,-riverAxes[2].w)-r)*inv;
    const float3 b=(float3( riverAxes[0].w,riverBounds.y, riverAxes[2].w)-r)*inv;
    const float3 lo=min(a,b),hi=max(a,b);
    const float start=max(0.f,max(lo.x,max(lo.y,lo.z)));
    const float stop=min(reach,min(hi.x,min(hi.y,hi.z)));
    if(stop<=start)return color;
    // March in the horizontal plane. Steep rays typically visit 1-3 taps.
    const float stepM=.19f/max(.001f,length(d.xz));
    float enter=stop,leave=start;
    [loop]for(float t=start;t<stop;t+=stepM){
        const float endT=min(t+stepM,stop);
        const float2 w=RiverSurface(o.xz+d.xz*((t+endT)*.5f));
        if(w.y>.001f){
            float dy=abs(d.y)<1.e-6f?1.e-6f:d.y;
            float t0=(w.x-o.y)/dy,t1=(w.x-w.y-o.y)/dy;
            float u=max(t,min(t0,t1)),l=min(endT,max(t0,t1));
            if(l>u){enter=min(enter,u);leave=l;}
        }
        if(leave>enter&&leave<endT-.001f)break;
    }
    if(leave<=enter)return color;
    float meters=leave-enter;
    float2 xz=o.xz+d.xz*(d.y<0.f?enter:leave);
    float light=.06f+.94f*saturate(nativeSky.w);
    float2 ripple=sin(float2(dot(xz,float2(8.1f,3.7f))-riverEye[view].w*4.f,
                             dot(xz,float2(13.7f,-6.2f))-riverEye[view].w*6.5f));
    float3 n=normalize(float3(riverAxes[1].w+.049f*ripple.x,1.f,.035f*ripple.y));
    float fresnel=.03f+.97f*pow(1.f-saturate(abs(dot(d,n))),5.f);
    float3 transmit=exp(-meters*float3(6.8f,4.5f,3.8f));
    float3 medium=light*float3(.016f,.115f,.139f);
    float3 reflected=light*lerp(float3(.47f,.65f,.77f),float3(.09f,.23f,.38f),saturate(abs(reflect(d,n).y)));
    float3 submerged=lerp(medium,color,transmit);
    return lerp(submerged,reflected,saturate(meters*55.f)*fresnel);
}

// The ray terminates on the real scene depth, including palms, tree trunks
// and displaced sand. The altitude and crossing time belong to this eye.
float MarineWave(float2 p,float t){
    return .095f*sin(p.y*1.6f+p.x*.55f+t*1.7f)+.055f*sin(p.x*2.3f-t*2.1f);
}
// Outward travelling wave packets in metres. These six constants overlay
// the river grid only when its spacing is negative (open sea).
float2 PalmSlope(float2 p){
    float2 slope=0.f;
    [unroll]for(uint i=0;i<4;i++){
        float4 pulse=asfloat(riverCells[i]);
        if(pulse.w<=0.f)continue;
        float2 delta=p-pulse.xy;
        float r=length(delta),front=r-1.14f*pulse.z;
        float envelope=saturate(1.f-abs(front)*3.1f)*saturate(1.f-pulse.z/1.5f);
        slope+=delta/max(.04f,r)*(.31f*pulse.w*envelope*cos(front*38.f));
    }
    return slope;
}
// Falling particles occupy a common 3D lattice in both eyes. Traverse the
// actual ray so that turning one's head never changes the particle field.
float SuspendedMatter(float3 o,float3 d,float reach,float4 lamp,float3 aim,float t,float churn){
    const float cellSize=.36f;
    float3 drift=float3(.024f,-.079f,.017f)*t;
    float3 p=(o-drift)/cellSize;
    float3 cell=floor(p);
    float3 stepDir=step(0.f,d)*2.f-1.f;
    float3 stride=cellSize/max(abs(d),.000001f);
    float3 border=(.5f+stepDir*(cell+.5f-p))*stride;
    float sum=0.f;
    [loop]for(int k=0;k<18;k++){
        float3 a=frac(cell*float3(.1031f,.103f,.0973f));
        a+=dot(a,a.yzx+33.33f);
        float3 jitter=frac((a.xxy+a.yzz)*a.zyx);
        float3 v=(cell-p+.08f+.84f*jitter)*cellSize;
        float range=dot(v,d);
        if(range>.08f&&range<reach){
            float r=length(v-d*range)/(.0016f+.0046f*frac(a.z)+.00051f*range);
            if(r<1.25f){
                float disc=1.f-smoothstep(.35f,1.2f,r);
                float rim=saturate(1.f-abs(r-1.f)*4.f);
                float3 toFlake=(o-lamp.xyz)+v;
                float lum=lamp.w*MarineCone(toFlake,aim,length(toFlake));
                sum+=(lum*disc*.74f+churn*rim*.52f)*smoothstep(.08f,.35f,range)*saturate(1.f-range*.245f);
            }
        }
        float edge=min(border.x,min(border.y,border.z));
        if(edge>min(4.1f,reach))break;
        float3 advance=step(border,edge);
        cell+=advance*stepDir;
        border+=advance*stride;
    }
    return sum;
}
float3 MarineComposite(float3 color,float3 ray,float reach,uint view,float2 uv){
    const float3 o=riverEye[view].xyz,d=RiverVector(ray);
    const float t=riverEye[view].w;
    const float h=o.y-MarineWave(o.xz,t);
    const bool wet=h<0.f;
    const float4 tip=asfloat(riverCells[11u+view]);
    const float age=view==0u?riverBounds.x:riverBounds.y;
    [branch]if(wet&&o.y<=-OASIS_BLACK_DEPTH&&tip.w==0.f)return 0.f;
    [branch]if(!wet&&d.y>=0.f&&age>=2.4f)return color;
    const float dist=min(reach,120000.f);
    float crossing=dist;
    const bool toward=wet?d.y>0.f:d.y<0.f;
    if(toward){
        // A flat first intersection, two wave refinements and curvature.
        crossing=clamp(-h/d.y,0.f,dist);
        [unroll]for(int j=0;j<2;j++){
            float2 q=o.xz+crossing*d.xz;
            float level=MarineWave(q,t)-dot(d.xz,d.xz)*crossing*crossing/12742000.f;
            crossing=clamp((level-o.y)/d.y,0.f,dist);
        }
    }
    float metres=wet?crossing:dist-crossing;
    const float3 hit=o+d*min(dist,100.f);
    const float ambient=smoothstep(-OASIS_BLACK_DEPTH,-OASIS_LIT_DEPTH,o.y);
    const float sunlight=ambient*exp(min(0.f,o.y*OASIS_WATER_ATTENUATION))*(.07f+.93f*saturate(nativeSky.w));
    const float3 offsetToTip=RiverVector(tip.xyz);
    const float4 lamp=float4(o+offsetToTip,tip.w>0.f?1.f:0.f);
    const float3 aim=RiverVector(asfloat(riverCells[5]).xyz);
    const float4 motion=asfloat(riverCells[6]);
    const float churn=motion.x;
    // Reject sky/history outside the lit volume. The surface shader alone
    // evaluates the cone, including close spill and the luminous lens.
    if(wet&&ambient==0.f&&dist>tip.w+length(offsetToTip))color=0.f;
    if(metres>.0001f){
        // The coast carries silt. Blue wavelengths penetrate furthest
        // in clear midwater, while the bottom has no direct sunlight.
        float shallows=smoothstep(-60.f,-1.f,o.y);
        float3 water=lerp(float3(.0008f,.004f,.011f)*ambient,float3(.013f,.224f,.264f),sunlight);
        const float3 sigma=lerp(float3(.137f,.058f,.043f),float3(.262f,.112f,.081f),shallows);
        float3 transmit=exp(-metres*sigma);
        if(!wet)transmit*=1.f-smoothstep(2.6f,max(2.61f,motion.z),metres);
        else if(hit.y<0.f)transmit*=1.f-smoothstep(.68f*motion.w,max(.01f,motion.w),metres);
        // A brief refractive wash on a close pass. Reject silhouettes at
        // a different depth so neither the hand nor the surface smears.
        [branch]if(wet&&churn>.016f&&dist<16.f&&dist>.27f&&ambient>0.f){
            float2 dims=float2(outputDimensions.xy);
            float2 offset=sin(uv.yx*49.f+t*14.f+sin(uv*29.f-t*7.f))*.0028f*churn;
            float2 at=clamp((uv+offset)*dims,.5f,dims-.5f);
            float2 sampleAt=PresentSourcePixel(at);
            uint2 coord=PresentSourceCoord(sampleAt);
            float refZ=PresentSceneDepth(PresentSourceCoord(PresentSourcePixel(uv*dims)),view);
            if(abs(PresentSceneDepth(coord,view)-refZ)<.065f*refZ)
                color=lerp(color,PresentSceneColor(at,sampleAt,coord,view,true),churn*.68f);
        }
        // Refract the bed through the passing wave. Reject samples that
        // would pull the dry glove or deck across the waterline.
        [branch]if(!wet&&crossing<dist&&dist<16.f&&metres>.07f){
            float2 p=o.xz+d.xz*crossing;
            float a=cos(p.y*1.6f+p.x*.55f+t*1.7f);
            float2 slope=float2(.052f*a+.126f*cos(p.x*2.3f-t*2.1f),.152f*a)+PalmSlope(p);
            float2 dims=float2(outputDimensions.xy);
            float2 offset=slope*dims*.013f*saturate(metres*1.7f);
            float2 pixel=uv*dims;
            float z=PresentSceneDepth(PresentSourceCoord(PresentSourcePixel(pixel)),view);
            float3 base=color;
            [unroll]for(int j=-1;j<=1;j+=2){
                float2 shifted=clamp(pixel+offset+j*float2(-offset.y,offset.x)*.41f,.5f,dims-.5f);
                float2 source=PresentSourcePixel(shifted);
                uint2 xy=PresentSourceCoord(source);
                float depth=PresentSceneDepth(xy,view);
                if(depth>0.f&&abs(depth-z)<z*.11f)
                    color+=.34f*(PresentSceneColor(shifted,source,xy,view,true)-base);
            }
        }
        if(wet){
            float2 p=o.xz+d.xz*min(9.f,metres)*.46f;
            float shafts=.45f+.29f*sin(dot(p,float2(1.73f,.61f))+.48f*t)+
                .25f*sin(dot(p,float2(2.84f,-.98f))+.71f*t+sin(1.7f*p.y-t));
            water*=.88f+.24f*shafts*sunlight+.32f*max(0.f,d.y);
        }
        if(hit.y<0.f&&hit.y>-36.f&&dist<80.f){
            float2 p=hit.xz*4.2f+hit.y*.65f;
            float2 warped=p+float2(sin(.64f*p.y+.57f*t),cos(.73f*p.x-.41f*t));
            float caustic=sin(warped.x+sin(warped.y+t))+cos(warped.y*1.4f+sin(warped.x-.8f*t));
            float folds=sin(dot(warped,float2(.81f,.39f))+.61f*t)+cos(p.y-.37f*t);
            float net=pow(saturate(1.f-abs(caustic)),6.f)+.65f*pow(saturate(1.f-abs(folds)),9.f);
            color*=1.f+1.27f*net*exp(.095f*hit.y)*sunlight;
        }
        color=lerp(water,color,transmit);
        // A beam in open water remains visible even when there is no hit.
        // Integrate only up to the nearest surface, biased to the near field.
        [branch]if(wet&&lamp.w>0.f){
            float span=min(metres,9.f);
            float haze=0.f;
            [unroll]for(int k=0;k<4;++k){
                float u=(float(k)+.5f)*.25f;
                float3 delta=d*(u*u*span)-offsetToTip;
                float r=length(delta);
                haze+=u*MarineCone(delta,aim,r)/(1.f+.52f*r*r);
            }
            color+=float3(.022f,.034f,.043f)*(.5f*span*haze);
        }
        // Integrate sediment through four settling ellipsoids in chart space.
        // Each pulse is sourced by the actual moved soil, independent of fps.
        [unroll]for(uint j=0u;j<4u;j++){
            float4 cloud=asfloat(riverCells[7u+j]);
            if(cloud.w<=0.f)continue;
            float life=cloud.w/1.24f;
            float width=.115f+.43f*sqrt(life);
            float3 radius=float3(width,width*.69f,width*1.19f);
            float3 centre=cloud.xyz+float3(.073f*life,.046f+.15f*sin(life*3.14159f)-.064f*life,.039f*life);
            float3 rel=(o-centre)/radius,axis=d/radius;
            float along=clamp(-dot(rel,axis)/dot(axis,axis),0.f,dist);
            float3 v=rel+axis*along;
            float coverage=saturate(1.f-dot(v,v)+.11f*sin(17.f*v.z+12.f*v.y+t*3.f));
            float alpha=1.f-exp(-6.f*coverage*(1.f-smoothstep(.32f,1.f,life)));
            float3 toDust=o+along*d-lamp.xyz;
            float light=lamp.w*MarineCone(toDust,aim,length(toDust))*saturate(1.f-length(toDust)/13.f);
            float3 tint=lerp(float3(.13f,.086f,.047f),float3(.54f,.39f,.23f),smoothstep(-49.f,-33.f,centre.y));
            color=lerp(color,tint*(sunlight+light)*exp(-along*.16f),alpha);
        }
        [branch]if(wet&&(churn*ambient>.025f||(ambient<.98f&&lamp.w>0.f))){
            float particleReach=lamp.w>0.f?4.1f:1.25f;
            float particles=SuspendedMatter(o,d,min(metres,particleReach),lamp,aim,motion.y,churn*ambient);
            color+=particles*float3(.65f,.82f,.9f);
            color=lerp(color,water,churn*.18f*ambient*saturate(dist));
        }
        if(crossing<dist){
            float2 p=o.xz+d.xz*crossing;
            float a=cos(p.y*1.6f+p.x*.55f+t*1.7f);
            float2 slope=float2(.052f*a+.126f*cos(p.x*2.3f-t*2.1f),.152f*a)+PalmSlope(p);
            float3 n=normalize(float3(-slope.x,1.f,-slope.y));
            float cosine=saturate(abs(dot(n,d)));
            float f=.025f+.975f*pow(1.f-cosine,5.f);
            if(wet)f=max(f,1.f-smoothstep(.63f,.69f,cosine))*exp(-.09f*metres);
            float3 skyReflect=lerp(float3(.14f,.37f,.53f),float3(.64f,.81f,.89f),pow(1.f-cosine,3.f));
            color=lerp(color,wet?water:skyReflect*sunlight,f);
        }
    }
    float fade=1.f-saturate(age/(wet?1.1f:2.4f));
    if(fade>0.f){
        float2 a=uv*(wet?23.f:9.f)+float2(0.f,age*(wet?11.f:-2.f));
        float seed=frac(sin(dot(floor(a),float2(17.1f,79.3f)))*4532.3f);
        float2 v=frac(a)-.32f-.36f*float2(seed,frac(17.f*seed));
        float edge=saturate(1.f-abs(length(v)-.16f*seed)*44.f);
        color+=float3(.21f,.37f,.47f)*edge*fade*step(.39f,seed);
    }
    return color;
}
// One finite free surface in the existing stereo resolve, including sky.
// Scene depth clips the liquid against the published bed, tyres, hands and fill.
float3 TrenchWave(float2 p){
    const float t=timing.z;
    const float2 phase=float2(dot(p,float2(4.1f,2.4f))+t*2.6f,dot(p,float2(-1.8f,6.8f))-t*3.5f);
    float2 sn,cs;sincos(phase,sn,cs);
    float h=dot(sn,float2(.004f,.002f));
    float2 slope=float2(4.1f,2.4f)*(.004f*cs.x)+float2(-1.8f,6.8f)*(.002f*cs.y);
    [loop]for(uint j=0;j<8;++j){
        const float4 w=trenchRipples[j];
        if(w.w<=0.f)continue;
        const float2 d=p-w.xy;
        const float r=length(d),x=r-1.75f*w.z;
        if(abs(x)>.94f)continue;
        const float amp=w.w*exp(-5.f*x*x-1.65f*w.z)*(1.f-smoothstep(1.2f,1.6f,w.z));
        float s,c;sincos(17.f*x,s,c);
        h+=amp*s;
        slope+=amp*(17.f*c-10.f*x*s)*d/max(.025f,r);
    }
    return float3(h,slope);
}
float3 TrenchComposite(float3 color,float3 ray,float reach,uint view){
    const float3 origin=trenchEye[view].xyz;
    const float3 d=float3(dot(ray,trenchAxes[0].xyz),dot(ray,trenchAxes[1].xyz),dot(ray,trenchAxes[2].xyz));
    const float2 bounds=float2(trenchAxes[0].w,trenchAxes[2].w);
    const float2 inv=1.f/float2(abs(d.x)<1.e-7f?1.e-7f:d.x,abs(d.z)<1.e-7f?1.e-7f:d.z);
    const float2 a=(-bounds-origin.xz)*inv,b=(bounds-origin.xz)*inv;
    const float2 lo=min(a,b),hi=max(a,b);
    float enter=max(0.f,max(lo.x,lo.y)),leave=min(reach,min(hi.x,hi.y));
    if(leave<=enter)return color;
    float y0=origin.y+enter*d.y,y1=origin.y+leave*d.y;
    if(min(y0,y1)>.13f||max(y0,y1)<-4.f)return color;
    // Correct the plane hit for the small local waves. Anchor nearly
    // horizontal rays at their nearest endpoint instead of dividing by zero.
    const float dy=abs(d.y)<1.e-6f?1.e-6f:d.y;
    float hit=clamp(-origin.y/dy,enter,leave);
    float3 wave=TrenchWave(origin.xz+d.xz*hit);
    hit=(wave.x-origin.y)/dy;
    const bool interfaceHit=hit>=enter&&hit<=leave;
    if(dy>0.f)leave=min(leave,hit);else enter=max(enter,hit);
    if(leave<=enter)return color;
    const float path=leave-enter;
    float3 tr=exp(-path*float3(.62f,.255f,.166f));
    const float light=.06f+.94f*saturate(nativeSky.w);
    const float3 scatter=float3(.021f,.151f,.184f)*light;
    if(dy<0.f&&reach<=leave+.005f){
        const float2 p=origin.xz+reach*d.xz;
        const float f=sin(p.x*11.f+sin(p.y*8.f+timing.z))+sin(p.y*13.f+timing.z*1.4f+p.x);
        color*=1.f+.32f*light*saturate(path*3.f)*pow(saturate(1.f-abs(f)),6.f);
    }
    if(interfaceHit){
        const float3 n=normalize(float3(-wave.y,1.f,-wave.z));
        const float cosine=saturate(abs(dot(d,n)));
        const float fresnel=.021f+.979f*pow(1.f-cosine,5.f);
        if(dy>0.f){
            // Internal reflection outside the critical cone.
            color=lerp(color,scatter*1.4f,max(fresnel,1.f-smoothstep(.63f,.69f,cosine)));
        }else{
            const float3 skyTint=light*lerp(float3(.50f,.65f,.76f),float3(.10f,.28f,.52f),saturate(reflect(d,n).y));
            const float highlight=pow(saturate(dot(reflect(d,n),normalize(float3(.36f,.78f,.49f)))),180.f);
            return lerp(color*tr+scatter*(1.f-tr),skyTint,saturate(fresnel+.042f))+
                light*(.7f*highlight+.065f*length(wave.yz));
        }
    }
    return color*tr+scatter*(1.f-tr);
}

Present Tonemap(Out i){
    // SV_Position is in the full swapchain; UV is local to the cropped scene.
    float2 pixel=i.uv*float2(outputDimensions.xy);
    float2 source=PresentSourcePixel(pixel);
    uint2 xy=PresentSourceCoord(source);
    const float z=PresentSceneDepth(xy,i.view);
    float2 uv=i.uv;
#ifdef OASIS_DLSS_FRAME
    uv+=dlssJitter.xy/float2(Width,Height);
#endif
    const bool dense=spherePair.x==2u;
    const bool fixedWorld=sphereScene.z!=0u;
    const bool stellarSky=dense||fixedWorld;
    const bool drawMembrane=membraneField.x!=0xffffffffu;
    SpherePath path=(SpherePath)0;
    bool hasPath=false,bent=false;
    MembraneOptics optics=(MembraneOptics)0;
    optics.transmission=1.f;
    [branch]if(!fixedWorld&&(!dense||sphereScene.x!=0u)&&atmosphereSphere.w>0.f&&
               (drawMembrane||atmosphereColor.w>0.f||debrisBindings.y!=0xffffffffu)){
        hasPath=TraceAtmosphereSphere(uv,z,i.view,path);
        [branch]if(hasPath&&drawMembrane){
            optics=ShadeMembrane(path,uv,i.view,true);
            [branch]if(dot(optics.shift,optics.shift)>.25f){
                const float2 candidate=clamp(pixel+optics.shift,.5f,float2(outputDimensions.xy)-.5f);
                const float2 candidateSource=PresentSourcePixel(candidate);
                const uint2 candidateCoord=PresentSourceCoord(candidateSource);
                if(PresentSceneDepth(candidateCoord,i.view)<=optics.depth+.00002f){
                    pixel=candidate;
                    source=candidateSource;
                    xy=candidateCoord;
                    bent=true;
                }
            }
        }
    }
    float3 fieldRay=0.f;
    if(stellarSky)fieldRay=hasPath?path.ray:ViewRay(uv,i.view);
    const bool sky=stellarSky&&(bent?PresentSceneDepth(xy,i.view)==0.f:z==0.f);
    float3 color=sky?CosmicBackground(fieldRay):PresentSceneColor(pixel,source,xy,i.view,bent);
    const float4 passage=membranePassagePulses[0];
    // After crossing, the local surface is behind the view rays. Keep its
    // refraction beside the eyes until the short passage veil has faded.
    [branch]if(passage.w>=1.f&&passage.w<1.18f)
        color=ApplyPassageRefraction(color,pixel,uv,i.view,passage);
    float depth=z;
    float distance=(spherePair.x!=0u||fixedWorld)&&z>0.f?length(EyeVector(uv,z,i.view)):1.e20f;
    if(stellarSky){
        // The local sun and moon discs belong behind opaque Earth terrain,
        // even where the native surface is farther than their proxy depth.
        if(sky||orbitalSky.y==0.f){
            CompositeSun(i,fieldRay,color,distance,depth);
            CompositeMoon(i,fieldRay,color,distance,depth);
            [branch]if(vehicleWeather.y>0.f&&sky&&nativeSky.z>0.f){
                const float3 sd=normalize(solarSun.xyz-eye[0].xyz);
                color=GarageCloudLayer(color,fieldRay,sd,0.f);
            }
        }
        // Full native geometry contributes true scene depth and shading;
        // translucent sky objects are blended on top of its actual raster.
        [branch]if(sky&&nativeSky.y>0.f){
            Texture2DArray<float4> resolved=ResourceDescriptorHeap[ColorResolved];
            float4 layer=resolved.Load(int4(xy,i.view,0));
#ifndef OASIS_DLSS_FRAME
            [branch]if(param1!=0u){
                Texture2DArray<float4> reflection=ResourceDescriptorHeap[HistoryCurrent];
                layer.rgb=LoadMergedSceneColor(resolved,reflection,xy,i.view);
            }
#endif
            if(layer.a>0.f)color=color*(1.f-saturate(layer.a))+layer.rgb;
        }
    }
    [branch]if(hasPath){
        color=ApplyDebrisFloor(color,path,i.view);
        color=ApplyAtmosphere(color,path,i.view,false);
    }else if(fixedWorld&&z>0.f&&debrisBindings.y!=0xffffffffu){
        // Terrain deposits survive; no ray intersection with a shell.
        path.ray=fieldRay;path.entry=0.f;path.exit=1.e20f;
        path.sceneDistance=length(EyeVector(uv,z,i.view));
        color=ApplyDebrisFloor(color,path,i.view);
    }
    // A segment entirely below the wave trough receives only marine extinction.
    bool submergedPath=false;
    [branch]if(riverBounds.w<0.f&&riverEye[i.view].y<-.15f){
        const float upRay=RiverVector(ViewRay(uv,i.view)).y;
        submergedPath=riverEye[i.view].y+max(0.f,upRay)*distance<-.15f;
    }
    // Ecological height haze, three world-space samples in the existing composite.
    [branch]if(fixedWorld&&!submergedPath&&forestAtmosphere.x>0.f&&(z>0.f||RadialAtmosphere())){
        const float units=1.f;
        const float3 origin=eye[i.view].xyz;
        const float3 segment=z>0.f?EyeVector(uv,z,i.view)/units:normalize(fieldRay);
        const float segmentMeters=z>0.f?length(segment):1.e20f;
        const float3 direction=normalize(segment);
        const bool extended=forestFogExtension.w!=0.f;
        const float fogAltitude=float(forestFogBinding.z)*.01f;
        float startMeters=0.f,endMeters=min(segmentMeters,110.f);
        if(RadialAtmosphere()){
            // The native haze fades within 110 m. Over that arc the tangent
            // approximation differs from the spherical height by under 1 mm.
            const float slope=dot(direction,radialAir.xyz);
            const float top=16.f+fogAltitude;
            if(abs(slope)>1.e-6f){
                const float a=-radialAir.w/slope,b=(top-radialAir.w)/slope;
                startMeters=max(0.f,min(a,b));endMeters=min(endMeters,max(a,b));
            }else if(radialAir.w<0.f||radialAir.w>top)endMeters=0.f;
        }else if(extended){
            // Sample the actual near-ground height band, even for a distant
            // aerial eye. Integrate the finite visible ray, not the first
            // 110 m of empty air in front of the headset.
            const bool localBeta=nativeSky.z>0.f;
            const float lower=localBeta?forestFogExtension.z:min(forestFogStyle.z,forestFogExtension.z);
            const float upper=(localBeta?forestFogExtension.z:max(forestFogStyle.z+forestFogStyle.w,forestFogExtension.z))+16.f+fogAltitude;
            endMeters=localBeta?min(segmentMeters,110.f):segmentMeters;
            if(abs(direction.y)>1.e-6f){
                const float a=(lower-origin.y)/direction.y,b=(upper-origin.y)/direction.y;
                startMeters=max(0.f,min(a,b));
                endMeters=min(endMeters,max(a,b));
            }else if(origin.y<lower||origin.y>upper)endMeters=0.f;
        }
        const float rayMeters=max(0.f,endMeters-startMeters);
        const float daylight=saturate(SkyVertical(normalize(solarSun.xyz-origin))*2.f);
        const float contrast=forestFogStyle.y;
        float density=0.f;
        [branch]if(rayMeters>0.f){
        [unroll]for(uint j=0u;j<3u;++j){
            const float d=startMeters+rayMeters*(float(j)+.5f)/3.f;
            const float3 p=origin+direction*(d*units);
            density+=MicroFogDensity(p,d,max(0.f,radialAir.w+d*dot(direction,radialAir.xyz)));

        }
        }
        float opticalDepth=forestAtmosphere.x*.064f*rayMeters*density/3.f;
        // Retain local ecological detail; the shared spherical core is a
        // lower bound on the continuous optical depth beyond that detail.
        if(RadialAtmosphere()&&shuttleWashAxis.w<=0.f)
            opticalDepth=max(opticalDepth,ForestFogCoreDepth(radialAir,direction,fogAltitude,
                forestAtmosphere.x,segmentMeters));
        const float opacity=RadialAtmosphere()?ForestFogOpacity(opticalDepth):
            min(.58f,1.f-exp(-opticalDepth));
        const float tone=forestFogStyle.x;
        const float grey=lerp(lerp(.018f,.075f,tone),lerp(.13f,.68f,tone),daylight)*SkyAmbient();
        color=lerp(color,grey.xxx,opacity);
    }
    // No volumetric work in full daylight. Surface PBR stays independent.
    [branch]if(fixedWorld&&shuttleLampRange.w>.001f&&shuttleBeamTuning.y>0.f&&
        (shuttleLampRange.z>0.f||forestAtmosphere.x>0.f)&&
        shuttleLamp[0].w+shuttleLamp[1].w>0.f&&dot(fieldRay,fieldRay)>.5f)
        color+=ShuttleBeamVolume(i.view,normalize(fieldRay),distance);
    [branch]if(fixedWorld&&microInfo.x!=0u)color+=MicroFogScatter(eye[i.view].xyz,fieldRay,distance);
    [branch]if(fixedWorld&&forestFogBinding.w!=0u)
        color=FireflyComposite(color,uv,fieldRay,distance,z>0.f,i.view);

    color=AviationBeaconComposite(color,i.uv*float2(outputDimensions.xy),i.uv,i.view,z);
    // Existing present pass, analytic rain extinction only in the upper layer.
    [branch]if(fixedWorld&&!submergedPath&&weatherDrift.w>0.f&&weatherParams.z>0.f){
        const float storm=weatherDrift.w;
        const float extinction=1.f-exp(-min(max(distance,0.f),240.f)*(.002f*storm+.020f*storm*storm));
        const float3 haze=lerp(float3(.018f,.023f,.032f),float3(.34f,.39f,.45f),saturate(nativeSky.w));
        color=lerp(color,haze,extinction);
    }
    // Aerial perspective, not low clouds: clear foreground, progressive
    // separation of distant terrain. No volumetric sampling or terrain edits.
    [branch]if(fixedWorld&&!submergedPath&&weatherDrift.w<0.f&&z>0.f&&!sky&&nativeSky.z>0.f){
        const bool snow=weatherDrift.w<-1.5f;
        const float haze=min(.76f,1.f-exp(-max(0.f,distance-65.f)/(snow?6800.f:4800.f)));
        const float3 air=(snow?float3(.43f,.57f,.73f):float3(.62f,.49f,.34f))*SkyAmbient();
        // A long ray through vacuum does not accumulate local dust.
        // Share the orbital sky transition and attenuate with height above ground.
        const float localAir=exp(-max(0.f,radialAir.w)/2400.f)*
            (1.f-smoothstep(10000.f,100000.f,orbitalSky.x));
        color=lerp(color,air,haze*localAir);
    }
    [branch]if(riverBounds.w>0.f)color=RiverComposite(color,ViewRay(uv,i.view),distance,i.view);
    else if(riverBounds.w<0.f)color=MarineComposite(color,ViewRay(uv,i.view),distance,i.view,uv);
    [branch]if(trenchAxes[1].w>0.f)color=TrenchComposite(color,ViewRay(uv,i.view),distance,i.view);
    [branch]if(smokeAxes[1].w>0.f&&(SmokeCovered(uv,smokeBounds[i.view])||SmokeCovered(uv,flameBounds[i.view])))
        color=SmokeComposite(color,ViewRay(uv,i.view),distance,i.view,uv);
    color=color*optics.transmission+optics.glow;
    if(spherePair.x!=0u)color=PairMarks(i,color);
    Present o;
    float3 displayColor=ACES(color);
    [branch]if(targetOrigin.w>0.f)displayColor=TargetOverlay(displayColor,i.uv,uv,z,i.view);
    [branch]if(pauseMeta.x!=0u)displayColor=PauseComposite(displayColor,uv,i.view,depth);
    o.color=float4(displayColor,1.f);
    o.depth=depth;
    return o;
}
