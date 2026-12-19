#include "common.hlsli"
#include "debris_layout.hlsli"
#include "cut_surface.hlsli"

static const uint Projectile=0u, HotMetal=1u, HotSoil=2u, Crust=3u;
static const float DustDuration=11.f, MeltDuration=3.f;

uint DebrisHash(uint x){
    x=(x^(x>>16u))*0x7feb352du;
    x=(x^(x>>15u))*0x846ca68bu;
    return x^(x>>16u);
}
float Random(uint x){return float(DebrisHash(x)>>8u)*(1.f/16777216.f);}

struct Grain {
    float3 offset,velocity;
    float gravity,period,drag;
    bool fleeting;
};
Grain MakeGrain(uint kind,uint eventSeed,uint id){
    const uint seed=eventSeed+id*5u;
    const float3 noise=float3(Random(seed),Random(seed+1u),Random(seed+2u));
    const float r=Random(seed+3u);
    Grain g;
    const uint local=id%DEBRIS_DRAW_BLOCK;
    g.fleeting=kind==Projectile?local<20u:local>=12u;
    g.drag=kind==Projectile?.49f:0.f;
    if(kind==DEBRIS_KIND_BETA_FINE_DUST){
        g.fleeting=true;g.drag=1.8f;
        g.velocity=(noise-.5f)*float3(.5f,.35f,.5f);
        g.velocity.y+=.10f;
        g.offset=(noise-.5f)*.012f;
        g.gravity=.9f;g.period=.25f+(DEBRIS_BETA_DUST_DURATION-.25f)*r;
    }else if(kind==Crust){
        g.fleeting=false;
        g.velocity=(noise-.5f)*float3(5.82524271f,5.24271844f,5.82524271f);
        g.offset=(noise-.5f)*1.33980582f;
        g.gravity=75.7281553f;
        g.period=MeltDuration;
    }else if(kind==Projectile){
        // Fine grey dust rolls out quickly. Heavier colored dust spreads and falls.
        g.velocity=(noise*2.f-1.f)*float3(27.961165f,13.6893204f,27.961165f);
        g.velocity.y+=9.32038834f;
        g.velocity*=.35f+.65f*r;
        g.offset=(noise-.5f)*2.03883495f;
        g.gravity=g.fleeting?1.60194175f:13.6893204f;
        g.period=g.fleeting?(.38f+1.00f*r):DustDuration;
    }else if(g.fleeting){
        g.velocity=(noise-.5f)*float3(99.0291261f,32.0388349f,99.0291261f);
        g.velocity.y+=16.6019417f;
        g.offset=(noise-.5f)*0.786407766f;
        g.gravity=64.0776698f;
        g.period=.10f+.29f*r;
    }else{
        g.velocity=float3((noise.x-.5f)*1.39805825f,-2.33009708f,(noise.z-.5f)*1.39805825f);
        g.offset=(noise-.5f)*1.45631068f;
        g.gravity=113.592233f;
        g.period=MeltDuration;
    }
    return g;
}

float3 GrainPosition(Grain g,float3 origin,float age){
    float3 p=origin+g.offset+g.velocity*(age/(1.f+.29f*g.drag*age));
    p.y-=g.gravity*age*age/(1.f+g.drag*age);
    return p;
}

// Column queries use the published triangles, including open holes.
static const float NoTerrain=-1.e10f;
float TerrainBelow(float3 origin,uint4 cache,float lowest){
    if(debrisBindings.z==0xffffffffu||debrisBindings.w==0xffffffffu||
       cache.z!=1u||cache.x>1u)return NoTerrain;
    StructuredBuffer<CutSpatialNode> nodes=ResourceDescriptorHeap[debrisBindings.z];
    StructuredBuffer<CutSpatialBlock> blocks=ResourceDescriptorHeap[NonUniformResourceIndex(
        cache.x==0u?cutRaster.y:cutRaster.z)];
    uint pending[32];
    pending[0]=debrisBindings.w;
    uint count=1u;
    float highest=lowest;
    while(count>0u){
        const CutSpatialNode node=nodes[pending[--count]];
        if(any(origin.xz<node.lower.xz)||any(origin.xz>node.upper.xz)||
           node.lower.y>origin.y||node.upper.y<=highest)continue;
        if(node.rightChild!=0xffffffffu){
            if(count+2u>32u)return NoTerrain;
            pending[count++]=node.leftOrBlock;
            pending[count++]=node.rightChild;
            continue;
        }
        const CutSpatialBlock block=blocks[node.leftOrBlock];
        if(block.geometryState==2u)continue;
        const bool changed=block.geometryState==1u;
        const uint first=changed?block.activeFirst:block.firstTriangle;
        const uint length=changed?block.activeCount:block.triangleCount;
        StructuredBuffer<CutTriangle> faces=ResourceDescriptorHeap[
            NonUniformResourceIndex(changed?cutRaster.w:cutGeometry.x)];
        for(uint i=0u;i<length;++i){
            const CutTriangle face=faces[first+i];
            if(((face.pad0>>16u)&3u)!=2u)continue;
            if(face.a.normal.y+face.b.normal.y+face.c.normal.y<=.35f)continue;
            const float2 a=face.a.position.xz;
            const float2 e=face.b.position.xz-a,f=face.c.position.xz-a,p=origin.xz-a;
            const float det=e.x*f.y-e.y*f.x;
            if(abs(det)<8.48336316e-7f)continue;
            const float u=(p.x*f.y-p.y*f.x)/det,v=(e.x*p.y-e.y*p.x)/det;
            if(u<0.f||v<0.f||u+v>1.f)continue;
            const float y=face.a.position.y+u*(face.b.position.y-face.a.position.y)+
                v*(face.c.position.y-face.a.position.y);
            if(y<=origin.y)highest=max(highest,y);
        }
    }
    return highest>lowest?highest:NoTerrain;
}

bool GrainOverSupport(Grain g,float3 localOrigin,float support){
    if(support<=NoTerrain)return false;
    const float drop=max(0.f,localOrigin.y+g.offset.y-support);
    const float fall=sqrt(drop/max(g.gravity,0.0291262136f));
    const float age=fall*(1.f+g.drag*fall*.42f);
    const float2 drift=g.offset.xz+g.velocity.xz*age/(1.f+.29f*g.drag*age);
    return dot(drift,drift)<98.0676782f;
}

uint PackDust(float3 rgb,uint mass){
    uint3 c=(uint3)round(saturate(rgb)*255.f);
    return c.x|(c.y<<8u)|(c.z<<16u)|(mass<<24u);
}
float3 DustColor(uint packed){
    return float3(packed&255u,(packed>>8u)&255u,(packed>>16u)&255u)/255.f;
}

[numthreads(64,1,1)]
void ResetDebris(uint3 id:SV_DispatchThreadID){
    RWStructuredBuffer<uint4> events=ResourceDescriptorHeap[objectIndex];
    RWStructuredBuffer<uint4> floorMap=ResourceDescriptorHeap[passIndex];
    if(id.x==0u)events[0]=0u;
    if(id.x<DEBRIS_FLOOR_CELLS)floorMap[id.x]=0u;
}

void StampFloor(RWStructuredBuffer<uint4> floorMap,float3 local,float3 tint,
                uint kind,float landed,bool terrain){
    const int size=int(DEBRIS_FLOOR_SIZE);
    const float2 uv=local.xz/(2.f*atmosphereSphere.w)+.5f;
    const int2 cell=int2(uv*float(size));
    [unroll]for(int y=-1;y<=1;++y){
        [unroll]for(int x=-1;x<=1;++x){
            const int2 p=cell+int2(x,y);
            if(any(p<0)||any(p>=size))continue;
            const uint address=(terrain?DEBRIS_TERRAIN_BASE:1u)+uint(p.x+p.y*size);
            if(terrain){
                const uint level=asuint(local.y+atmosphereSphere.w+29.1262136f);
                uint old;
                InterlockedMax(floorMap[address].w,level,old);
            }
            const uint distance=uint(abs(x)+abs(y));
            if(kind==Projectile||kind==Crust){
                const uint mass=distance==0u?18u:(distance==1u?10u:4u);
                uint old;
                InterlockedOr(floorMap[address].x,0u,old);
                [allow_uav_condition]for(uint retry=0u;retry<12u;++retry){
                    const uint previous=old>>24u;
                    const uint value=PackDust(lerp(DustColor(old),tint,
                        float(mass)/float(previous+mass)),min(255u,previous+mass));
                    uint seen;
                    InterlockedCompareExchange(floorMap[address].x,old,value,seen);
                    if(seen==old)break;
                    old=seen;
                }
            }else{
                const uint mass=distance==0u?38u:(distance==1u?18u:6u);
                uint old;
                InterlockedOr(floorMap[address].y,0u,old);
                [allow_uav_condition]for(uint retry=0u;retry<12u;++retry){
                    const uint shift=kind==HotMetal?0u:16u;
                    const uint mask=65535u<<shift;
                    const uint value=(old&~mask)|(min(65535u,((old>>shift)&65535u)+mass)<<shift);
                    uint seen;
                    InterlockedCompareExchange(floorMap[address].y,old,value,seen);
                    if(seen==old)break;
                    old=seen;
                }
                const uint timestamp=(1u+(uint)(max(0.f,landed)*128.f))*2u+(kind==HotSoil?1u:0u);
                InterlockedMax(floorMap[address].z,timestamp);
            }
        }
    }
}

uint DepositEvent(RWStructuredBuffer<uint4> floorMap,float3 origin,float born,
                  float age,float previousAge,uint kind,uint seed,float3 tint,float support){
    const float radius=atmosphereSphere.w;
    const float3 localOrigin=origin-atmosphereSphere.xyz;
    uint settled=0u;
    const uint samples=kind==Projectile?12u:4u;
    // Sample the same trajectories as the visible grains, once at their crossing.
    for(uint n=0u;n<samples;++n){
        const uint id=kind==Projectile?20u+n*DEBRIS_DRAW_BLOCK:3u*n;
        const Grain g=MakeGrain(kind,seed,id);
        const float3 current=GrainPosition(g,localOrigin,age);
        const float3 previous=GrainPosition(g,localOrigin,previousAge);
        const bool onIsland=GrainOverSupport(g,localOrigin,support);
        if(onIsland&&current.y<=support&&(previous.y>support||previousAge==0.f)){
            float3 at=lerp(previous,current,saturate((previous.y-support)/
                max(previous.y-current.y,0.000291262136f)));
            at.y=support;
            StampFloor(floorMap,at,tint,kind,born+age,true);
            settled|=2u;
            continue;
        }
        if(onIsland&&current.y<=support)continue;
        if(sphereScene.z!=0u)continue; // no membrane deposits
        if(current.y>=0.f||dot(current,current)<radius*radius)continue;
        if(previous.y<0.f&&dot(previous,previous)>=radius*radius)continue;
        float lo=previousAge,hi=age;
        [unroll]for(uint step=0u;step<5u;++step){
            const float mid=(lo+hi)*.5f;
            const float3 p=GrainPosition(g,localOrigin,mid);
            if(p.y<0.f&&dot(p,p)>=radius*radius)hi=mid;
            else lo=mid;
        }
        const float3 at=GrainPosition(g,localOrigin,hi);
        StampFloor(floorMap,at*(radius/max(length(at),radius)),tint,kind,born+hi,false);
        settled|=1u;
    }
    return settled;
}

uint BlocksForEvent(uint kind,float age){
    if(kind==DEBRIS_KIND_BETA_FINE_DUST)return age<DEBRIS_BETA_DUST_DURATION?1u:0u;
    if(kind!=Projectile)return age<MeltDuration?1u:0u;
    if(age<1.1f)return 64u;
    if(age<3.8f)return 24u;
    return age<DustDuration?8u:0u;
}

groupshared uint detachedCells[64];

void DetachDebris(RWStructuredBuffer<uint4> events,RWStructuredBuffer<uint4> floorMap,
                  uint4 header,uint4 cache,uint lane){
    const uint cursor=header.y;
    const uint cell=cursor+lane;
    detachedCells[lane]=0u;
    const float radius=atmosphereSphere.w;
    const float size=float(DEBRIS_FLOOR_SIZE);
    if(cell<DEBRIS_MAP_CELLS){
        const uint4 pile=floorMap[DEBRIS_TERRAIN_BASE+cell];
        if((pile.x|pile.y)!=0u&&pile.w!=0u){
            const float y=atmosphereSphere.y+asfloat(pile.w)-radius-29.1262136f;
            const float2 xz=(float2(cell%DEBRIS_FLOOR_SIZE,cell/DEBRIS_FLOOR_SIZE)+.5f)
                *(2.f*radius/size)-radius+atmosphereSphere.xz;
            if(TerrainBelow(float3(xz.x,y+3.20388349f,xz.y),cache,y-3.20388349f)==NoTerrain)
                detachedCells[lane]=1u;
        }
    }
    GroupMemoryBarrierWithGroupSync();
    if(lane!=0u)return;
    uint4 ring=events[0];
    uint emitted=0u;
    for(uint i=0u;i<64u;++i){
        if(detachedCells[i]==0u)continue;
        if(emitted==4u)break;
        const uint index=cursor+i;
        const uint address=DEBRIS_TERRAIN_BASE+index;
        const uint4 pile=floorMap[address];
        const float y=atmosphereSphere.y+asfloat(pile.w)-radius-29.1262136f;
        const float2 xz=(float2(index%DEBRIS_FLOOR_SIZE,index/DEBRIS_FLOOR_SIZE)+.5f)
            *(2.f*radius/size)-radius+atmosphereSphere.xz;
        const uint target=DEBRIS_RING_BASE+(ring.x&(DEBRIS_RING_SIZE-1u))*DEBRIS_RING_STRIDE;
        const uint tint=pile.x!=0u?pile.x:PackDust(float3(.31f,.14f,.072f),0u);
        events[target]=asuint(float4(xz.x,y,xz.y,timing.z));
        events[target+1u]=uint4(Crust,tint,0u,0u);
        ++ring.x;
        ++emitted;
        floorMap[address]=0u;
    }
    if(emitted!=0u)events[0]=ring;
    // Drain a busy group over successive frames before continuing the sweep.
    if(emitted==4u)return;
    const uint targetRevision=cursor==0u?cache.y:header.w;
    const uint next=cursor+64u;
    floorMap[0]=uint4(header.x,next<DEBRIS_MAP_CELLS?next:0u,
        next<DEBRIS_MAP_CELLS?header.z:targetRevision,targetRevision);
}

groupshared uint liveEvents;
groupshared uint drawBlocks;
groupshared uint drawRanges[DEBRIS_RING_SIZE];
groupshared uint floorChanged;

[numthreads(64,1,1)]
void BuildDebris(uint lane:SV_GroupIndex){
    RWStructuredBuffer<uint4> events=ResourceDescriptorHeap[objectIndex];
    RWStructuredBuffer<uint4> floorMap=ResourceDescriptorHeap[passIndex];
    RWByteAddressBuffer args=ResourceDescriptorHeap[param0];
    const uint4 floorHeader=floorMap[0];
    if((floorHeader.x&2u)!=0u){
        StructuredBuffer<uint4> state=ResourceDescriptorHeap[cutRaster.x];
        const uint4 cache=state[0];
        if(cache.z==1u&&(floorHeader.y!=0u||floorHeader.z!=cache.y)){
            DetachDebris(events,floorMap,floorHeader,cache,lane);
            DeviceMemoryBarrierWithGroupSync();
        }
    }
    const uint4 header=events[0];
    const uint head=header.x;
    const float previous=asfloat(header.w);
    const float now=max(previous,timing.z);
    if(lane==0u){
        liveEvents=0u;
        drawBlocks=0u;
        floorChanged=0u;
        // Expired records are left in the ring. Skip them as soon as its live tail ends.
        for(uint i=0u;i<min(head,DEBRIS_RING_SIZE);++i){
            const uint slot=(head-1u-i)&(DEBRIS_RING_SIZE-1u);
            const uint address=DEBRIS_RING_BASE+slot*DEBRIS_RING_STRIDE;
            const float born=asfloat(events[address].w);
            const uint kind=events[address+1u].x;
            if(previous-born>=DustDuration)break;
            if(kind==DEBRIS_KIND_BETA_FINE_DUST&&previous-born>=DEBRIS_BETA_DUST_DURATION){
                // Still advance the index: mixed legacy events may be older.
                ++liveEvents;drawRanges[i]=drawBlocks<<7u;continue;
            }
            ++liveEvents;
            // Reserve the newest bursts first and keep the selection stable across frames.
            const uint blocks=drawBlocks<DEBRIS_MAX_DRAW_BLOCKS?
                min(BlocksForEvent(events[address+1u].x,max(0.f,now-born)),
                    DEBRIS_MAX_DRAW_BLOCKS-drawBlocks):0u;
            drawRanges[i]=(drawBlocks<<7u)|blocks;
            drawBlocks+=blocks;
        }
    }
    GroupMemoryBarrierWithGroupSync();
    if(liveEvents==0u){
        if(lane==0u)args.Store4(0u,uint4(6u,0u,0u,0u));
        return;
    }
    for(uint i=lane;i<liveEvents;i+=64u){
        const uint sequence=head-1u-i;
        const uint slot=sequence&(DEBRIS_RING_SIZE-1u);
        const uint address=DEBRIS_RING_BASE+slot*DEBRIS_RING_STRIDE;
        const float4 source=asfloat(events[address]);
        const uint4 info=events[address+1u];
        const uint kind=info.x;
        // One exact support column per burst. The broader dust skirts it.
        float support=NoTerrain;
        if(kind==DEBRIS_KIND_BETA_FINE_DUST){
            // Transient visual dust: no support-ray traversal, deposits or detach work.
            support=NoTerrain;
        }else if(info.w==0u){
            StructuredBuffer<uint4> state=ResourceDescriptorHeap[cutRaster.x];
            const float lowest=atmosphereSphere.y-atmosphereSphere.w;
            float3 probe=source.xyz;
            probe.y-=0.116504854f;
            support=TerrainBelow(probe,state[0],lowest)-atmosphereSphere.y;
            if(support<=NoTerrain)support=NoTerrain;
            events[address+1u].zw=uint2(asuint(support),1u);
        }else support=asfloat(info.z);
        const float age=max(0.f,now-source.w);
        const float previousAge=max(0.f,previous-source.w);
        const float duration=kind==DEBRIS_KIND_BETA_FINE_DUST?DEBRIS_BETA_DUST_DURATION:(kind==Projectile?DustDuration:MeltDuration);
        if(previousAge>=duration)continue;

        float3 tint;
        if(kind==Crust)tint=DustColor(info.y);
        else{
            StructuredBuffer<Surface> surfaces=ResourceDescriptorHeap[Materials];
            tint=lerp(float3(.18f,.16f,.13f),saturate(surfaces[info.y].colorRoughness.rgb),.78f);
        }
        const uint seed=DebrisHash(sequence+1u);
        if(kind!=DEBRIS_KIND_BETA_FINE_DUST&&age>previousAge){
            const uint deposits=DepositEvent(floorMap,source.xyz,source.w,
                min(age,duration),previousAge,kind,seed,tint,support);
            if(deposits!=0u)InterlockedOr(floorChanged,deposits);
        }
        const uint first=drawRanges[i]>>7u;
        const uint blocks=drawRanges[i]&127u;
        for(uint block=0u;block<blocks;++block)
            events[DEBRIS_DRAW_BASE+first+block]=uint4(slot,seed,block,PackDust(tint,0u));
    }
    GroupMemoryBarrierWithGroupSync();
    if(lane==0u){
        if(floorChanged!=0u)floorMap[0].x|=floorChanged;
        if(head!=0u)events[0].w=asuint(now);
        args.Store4(0u,uint4(6u,drawBlocks*DEBRIS_DRAW_BLOCK,0u,0u));
    }
}

struct DebrisVertex {
    float4 position:SV_Position;
    float2 uv:TEXCOORD0;
    nointerpolation float4 tint:TEXCOORD1;
};

DebrisVertex DebrisVS(uint vertex:SV_VertexID,uint instance:SV_InstanceID,uint view:SV_ViewID){
    StructuredBuffer<uint4> events=ResourceDescriptorHeap[debrisBindings.x];
    const uint4 block=events[DEBRIS_DRAW_BASE+instance/DEBRIS_DRAW_BLOCK];
    const uint address=DEBRIS_RING_BASE+block.x*DEBRIS_RING_STRIDE;
    const float4 source=asfloat(events[address]);
    const uint4 info=events[address+1u];
    const uint kind=info.x;
    const uint id=block.z*DEBRIS_DRAW_BLOCK+(instance%DEBRIS_DRAW_BLOCK);
    const Grain g=MakeGrain(kind,block.y,id);
    const float age=max(0.f,timing.z-source.w);
    const float3 p=GrainPosition(g,source.xyz,age);
    const float3 local=p-atmosphereSphere.xyz;
    const float radius=atmosphereSphere.w;
    const float distanceSquared=dot(local,local);
    DebrisVertex o=(DebrisVertex)0;
    o.position=float4(2.f,2.f,0.f,1.f);
    const bool fine=kind==DEBRIS_KIND_BETA_FINE_DUST;
    if(age>=g.period||(!fine&&sphereScene.z==0u&&distanceSquared>=radius*radius))return o;
    const float support=asfloat(info.z);
    if(!fine&&info.w!=0u&&local.y<=support&&
       GrainOverSupport(g,source.xyz-atmosphereSphere.xyz,support))return o;
    const float4 clip=mul(float4(p,1.f),vp[view]);
    if(clip.w<=0.f)return o;

    const bool hot=kind==HotMetal||kind==HotSoil;
    const float random=Random(block.y+id*7u+13u);
    const float size=fine?(.0015f+.0015f*random):kind==Crust?0.262135922f+0.466019417f*random:hot?(g.fleeting?0.189320388f:0.349514563f):
        (g.fleeting ? (0.262135922f+0.699029125f*age) : (0.116504854f+0.203883495f*random));
    const float minDimension=float(min(outputDimensions.x,outputDimensions.y));
    const float radiusPx=clamp(size*minDimension*.55f/clip.w,.65f,fine?1.5f:13.f);
    const float2 halfSize=radiusPx*2.f/float2(outputDimensions.xy);
    const float fade=saturate((g.period-age)*(hot?6.f:1.6f));
    const float edgeFade=fine||sphereScene.z!=0u?1.f:saturate((radius*radius-distanceSquared)/max(8.48336316f,radius*2.62135922f));
    const float reveal=hot?1.f:saturate(age*(block.z>=8u?9.f:35.f));
    float opacity=(fine?.34f:kind==Crust?.68f:hot?(g.fleeting?.78f:.88f):(g.fleeting?.038f:.12f))*fade*edgeFade*reveal;
    if(!hot){
        // Fade high-density blocks into the dispersing cloud before drawing fewer.
        if(block.z>=24u)opacity*=saturate((1.1f-age)*3.5f);
        else if(block.z>=8u)opacity*=saturate((3.8f-age)*1.7f);
    }
    float3 tint;
    if(hot){
        const float heat=saturate(1.f-age*(g.fleeting?2.9f:1.1f));
        tint=lerp(float3(.53f,.054f,.012f),
                  kind==HotSoil&&!g.fleeting?float3(1.f,.31f,.08f):float3(1.f,.78f,.32f),heat);
    }else if(fine){
        tint=lerp(DustColor(block.w),float3(.68f,.65f,.60f),.35f);
    }else{
        tint=g.fleeting?float3(.54f,.54f,.52f):
            lerp(DustColor(block.w)*.76f,DustColor(block.w)+.25f,random);
    }

    const uint corners[6]={0u,2u,1u,1u,2u,3u};
    const uint corner=corners[vertex];
    o.uv=float2((corner&1u)!=0u?1.f:-1.f,(corner&2u)!=0u?1.f:-1.f);
    float2 along=float2(0.f,1.f),across=float2(1.f,0.f);
    float stretch=1.f;
    if(hot){
        const float3 velocity=g.velocity-float3(0.f,2.f*g.gravity*age,0.f);
        const float4 tangent=mul(float4(velocity,0.f),vp[view]);
        const float2 direction=(tangent.xy*clip.w-clip.xy*tangent.w)*float2(outputDimensions.xy);
        along=direction*rsqrt(max(dot(direction,direction),1.e-8f));
        across=float2(along.y,-along.x);
        stretch=1.4f+min(3.f,length(velocity)*.72f);
    }
    o.position=clip;
    o.position.xy+=(across*o.uv.x+along*o.uv.y*stretch)*halfSize*clip.w;
    o.tint=float4(saturate(tint),opacity);
    return o;
}

float4 DebrisPS(DebrisVertex i):SV_Target0{
    const float soft=saturate(1.f-dot(i.uv,i.uv));
    const float alpha=i.tint.a*soft*soft;
    return float4(i.tint.rgb*alpha,alpha);
}


// CAPACITES: a block is a visual sampling of one transported mass packet.
// Each sample owns a deterministic independent velocity perturbation, radius,
// and flight phase. Analytic motion avoids a CPU body or compute state per grain.
struct SoilSprayRecord {
    float4 positionRadius,velocityAge,tintFloor;
    uint4 identityCountKind; // seed, valid samples, material | supplied bit, grain radius
};
struct SoilSprayVertex {
    float4 position:SV_Position;
    float2 uv:TEXCOORD0;
    nointerpolation float4 tint:TEXCOORD1;
    nointerpolation uint kind:TEXCOORD2;
};
SoilSprayVertex SoilSprayVS(uint vertex:SV_VertexID,uint instance:SV_InstanceID,uint view:SV_ViewID){
    StructuredBuffer<SoilSprayRecord> blocks=ResourceDescriptorHeap[objectIndex];
    const SoilSprayRecord b=blocks[instance/64u];
    const uint grainIndex=instance%64u;
    SoilSprayVertex o=(SoilSprayVertex)0;
    o.position=float4(2.f,2.f,0.f,1.f);
    if(grainIndex>=b.identityCountKind.y)return o;
    const uint seed=DebrisHash(b.identityCountKind.x+grainIndex*0x9e3779b9u);
    const uint kind=b.identityCountKind.z&3u;
    const bool supplied=(b.identityCountKind.z&4u)!=0u;
    const bool planet=(b.identityCountKind.z&8u)!=0u;
    const uint effect=planet?((b.identityCountKind.z>>4u)&15u):0u;
    // ContactSpray.h: sheet, airborne fines, stone, chips, physical clod.
    const bool sheet=effect==4u,dust=effect==5u,stone=effect==6u,chips=effect==7u;
    const bool contact=sheet||dust||stone||chips;
    float fade=1.f;
    float waveSlope=0.f;
    const bool water=planet&&kind==3u;
    const bool mist=effect==1u&&!water;
    const bool splash=effect==2u;
    const bool ring=effect==3u;
    const bool wet=kind==0u;
    const uint rgb=b.identityCountKind.z>>8;
    const float3 tint=planet?float3(rgb&255u,(rgb>>8)&255u,rgb>>16)/255.f:b.tintFloor.rgb;
    const float age=b.velocityAge.w;
    const float3 baseVelocity=b.velocityAge.xyz;
    const float speed=length(baseVelocity);
    const float3 noise=float3(Random(seed),Random(seed+1u),Random(seed+2u))*2.f-1.f;
    const float3 variation=noise*(supplied?(.06f+speed*.013f):(.12f+speed*(wet?.16f:.24f)));
    float3 velocity=baseVelocity+variation;
    // Start as a sheet near the ejecting tread, then spread with individual
    // trajectories and slight aerodynamic separation. No rigid cloud.
    float3 spread=noise*b.positionRadius.w*float3(1.8f,.7f,1.8f)
        +variation*age+float3(0.f,(Random(seed+3u)-.5f)*(supplied?.14f:1.8f)*age*age,0.f);
    const uint corners[6]={0u,2u,1u,1u,2u,3u};
    const uint corner=corners[vertex];
    const float2 quad=float2((corner&1u)!=0u?1.f:-1.f,(corner&2u)!=0u?1.f:-1.f);
    if(contact){
        // A packet is a fan, not a rigid ball. Keep a dense, short skirt
        // under sparse longer streams. Each grain falls back under gravity.
        const uint axis=uint(b.tintFloor.w);
        const float3 up=normalize(float3(axis&255u,(axis>>8u)&255u,axis>>16u)-127.5f);
        const float rise=max(.01f,dot(baseVelocity,up));
        const float3 planar=baseVelocity-up*rise;
        const float3 jitter=noise-up*dot(up,noise);
        const float t=age*b.positionRadius.w;
        if(dust){
            const float phase=Random(seed+7u)*6.283185f+age*3.4f;
            const float3 roll=jitter*cos(phase)+cross(up,jitter)*sin(phase);
            spread=jitter*(.075f+.34f*t)+roll*(.12f*t)+planar*(t/(1.f+1.8f*t))
                  +up*(.024f+t*rise*(.35f+.75f*Random(seed+3u))/(1.f+t));
            fade=(1.f-age)*(1.f-age);
        }else{
            const float power=lerp(.29f,1.f,pow(Random(seed+7u),1.55f));
            const float lift=rise*power;
            const float3 drift=planar*(.36f+.64f*power)+jitter*(.28f+.33f*rise);
            const float height=(lift-4.905f*t)*t;
            if(height<-.01f)return o;
            spread=jitter*.076f+drift*t+up*height;
            velocity=drift+up*(lift-9.81f*t);
            fade=saturate(7.f*(power-age)+.28f);
        }
    }else if(ring||splash){
        // Packet velocity stores local planetary up for these two effects.
        const float3 up=normalize(baseVelocity);
        const float3 east=normalize(cross(up,abs(up.y)<.9f?float3(0,1,0):float3(1,0,0)));
        const float3 north=cross(east,up);
        const float theta=6.2831853f*(ring?(float(grainIndex>>1u)+.5f+.5f*quad.x)/32.f:Random(seed+6u));
        const float3 radial=east*cos(theta)+north*sin(theta);
        if(ring){
            // Two strips meet at a raised crest. The trailing face carries
            // secondary crests in the pixel shader. Shore limits are packed
            // into the seed because ring vertices need no random numbers.
            const float shore=float((b.identityCountKind.x>>(2u*(grainIndex>>2u)))&3u)/3.f;
            const float front=.055f+age*(1.13f-.20f*age);
            if(front>=shore)return o;
            const float profile=float(grainIndex&1u)+.5f*(quad.y-1.f);
            const float width=min(.88f*front,.065f+.22f*age);
            const float amplitude=min(.055f,.042f*b.positionRadius.w)*(1.f-age)*(1.f-age);
            const float modulation=.88f+.12f*sin(5.f*theta+age*7.f);
            const float ridge=amplitude*modulation*(1.f-abs(profile));
            spread=radial*(b.positionRadius.w*(front+profile*width))+up*ridge;
            fade=saturate((shore-front)*9.f)*modulation*(1.f-age);
            waveSlope=(grainIndex&1u)?1.f:-1.f;
            o.uv=float2(profile,0.f);
        }else{
            const float t=age*(1.f+.62f*Random(seed+11u));
            if(t>=1.f)return o;
            const float lift=(water?1.16f:kind==2u?.78f:.56f)*(.35f+.8f*Random(seed+7u));
            const float reach=(.42f+.9f*Random(seed+8u))*(water?1.23f:1.f);
            spread=b.positionRadius.w*(radial*(.10f+reach*t)+up*(4.f*lift*t*(1.f-t)));
            velocity=radial*reach+up*(4.f*lift*(1.f-2.f*t));
        }
    }else if(effect==8u){
        spread=noise*b.positionRadius.w*.63f;
    }else if(planet){
        spread=noise*b.positionRadius.w+baseVelocity*((Random(seed+6u)-.5f)/24.f)+variation*age*.52f;
        if(mist){
            const float swirl=(age*5.f+Random(seed+7u)*6.2831853f);
            spread=(noise+float3(cos(swirl),sin(swirl),cos(swirl*1.4f))*.65f)*
                b.positionRadius.w*(.44f+age*1.32f);
        }
        if(water&&effect==1u)spread=noise*b.positionRadius.w*(.65f+age*2.1f);
    }
    const float grain=asfloat(b.identityCountKind.w)*lerp(.52f,1.38f,Random(seed+4u))*(dust?.43f+1.92f*age:mist?1.f+age:1.f);
    const float3 center=b.positionRadius.xyz+spread;
    if(!planet&&center.y+grain<b.tintFloor.w)return o;
    float4 clip;
    if(planet&&eyeLow[view].w!=0.f){
        precise float3 relative=(b.positionRadius.xyz-eye[view].xyz)+(b.tintFloor.xyz-eyeLow[view].xyz)+spread;
        clip=mul(float4(relative,0.f),vp[view]);
        clip.z+=eyeLow[view].w;
    }else clip=mul(float4(center+(planet?b.tintFloor.xyz:float3(0,0,0)),1.f),vp[view]);
    if(clip.w<=0.f)return o;
    if(ring){
        o.position=clip;o.kind=5u;
        const float3 towardEye=normalize((eye[view].xyz-b.positionRadius.xyz)
                                      +(eyeLow[view].xyz-b.tintFloor.xyz)-spread);
        const float3 up=normalize(baseVelocity);
        const float3 normal=normalize(up+waveSlope*.42f*normalize(spread));
        const float fresnel=pow(1.f-saturate(dot(normal,towardEye)),3.f);
        const float sparkle=pow(saturate(dot(reflect(-towardEye,normal),normalize(up+float3(.42,.21,.34)))),18.f);
        o.tint=float4(lerp(float3(.35,.69,.77),float3(.91,.97,1.),saturate(.23f+fresnel+sparkle)),
                      fade*(.52f+.25f*fresnel));
        return o;
    }
    o.uv=quad;
    const float4 tangent=mul(float4(velocity,0.f),vp[view]);
    const float2 direction=(tangent.xy*clip.w-clip.xy*tangent.w)*float2(outputDimensions.xy);
    const float2 along=dot(direction,direction)>1.e-8f?normalize(direction):float2(0.f,1.f);
    const float2 across=float2(along.y,-along.x);
    const float projected=grain*float(min(outputDimensions.x,outputDimensions.y))*.55f/clip.w;
    const float radiusPx=max(.42f,projected);
    const float2 halfSize=radiusPx*2.f/float2(outputDimensions.xy);
    const float stretch=dust||stone?1.f:sheet?1.f+min(2.f,length(velocity)*.115f):water?1.85f:splash?1.16f:mist?1.f:wet?1.f+min(2.8f,speed*.20f):1.f+min(.65f,speed*.05f);
    o.position=clip;
    o.position.xy+=(across*o.uv.x+along*o.uv.y*stretch)*halfSize*clip.w;
    const float coverage=saturate(projected*projected/(radiusPx*radiusPx));
    const float opacity=dust?.095f:splash?.90f*(1.f-age*age):water?.67f:mist?.19f*(1.f-age)*(1.f-age):(wet?.84f:.78f);
    o.tint=float4(tint*lerp(.72f,1.25f,Random(seed+5u)),coverage*opacity*fade);
    o.kind=dust?4u:chips||stone?1u:water?6u:mist?4u:kind;
    return o;
}
float4 SoilSprayPS(SoilSprayVertex i):SV_Target0{
    if(i.kind==5u){
        const float x=i.uv.x;
        const float train=cos((x<0.f?17.f:5.5f)*x);
        const float crest=smoothstep(.03f,.94f,train);
        const float envelope=(1.f-abs(x))*(x<0.f?1.f:saturate(1.f-1.4f*x));
        const float alpha=i.tint.a*envelope*(.34f+.66f*abs(train));
        const float3 water=lerp(float3(.025f,.115f,.155f),i.tint.rgb,crest);
        return float4(water*alpha,alpha);
    }
    const float d=dot(i.uv,i.uv);
    const float alpha=i.tint.a*(i.kind==4u?saturate(1.f-d)*saturate(1.f-d):saturate((1.f-d)*4.f));
    // Wet streaks have a tight specular core, dry grains a matte profile.
    const float highlight=i.kind==6u?.62f*pow(saturate(1.f-dot(i.uv+float2(.27f,.32f),i.uv+float2(.27f,.32f))),12.f):i.kind==0u?pow(saturate(1.f-dot(i.uv-float2(-.25f,.2f),i.uv-float2(-.25f,.2f))),7.f)*.14f:0.f;
    return float4(saturate(i.tint.rgb*(.78f+.22f*sqrt(saturate(1.f-d)))+highlight)*alpha,alpha);
}
