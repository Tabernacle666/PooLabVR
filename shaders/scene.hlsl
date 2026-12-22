#include "../src/core/MarineLight.inc"
#include "common.hlsli"
#include "smoke.hlsli"
#include "../src/core/OceanDepth.h"
#include "camera_visibility.hlsli"
#include "cut_ray.hlsli"
#include "solar_visibility.hlsli"
#include "weather.hlsli"
#include "matrix_core.hlsli"
#include "earth_soil.hlsli"
#include "../src/core/PrairieWear.h"
#ifndef OASIS_MATERIAL_MASK
#define OASIS_MATERIAL_MASK -1
#endif
#define OASIS_SHUTTLE_CRT (OASIS_MATERIAL_MASK == 32)
struct Out {
    float4 position:SV_Position;
    float3 world:POSITION0;
    float3 normal:NORMAL0;
    float2 uv:TEXCOORD0;
    float2 uv1:TEXCOORD3;
    nointerpolation uint material:TEXCOORD1;
    nointerpolation uint view:TEXCOORD2;
    nointerpolation uint receiver:TEXCOORD5;
    float3 forestTint:TEXCOORD6;
#if OASIS_SHUTTLE_CRT
    nointerpolation uint crt:TEXCOORD4;
#endif
};
float3 ShuttleDustVertex(Vertex vertex,GpuInstance instance,uint view){
    const uint packed=instance.visualData;
    const float density=float(packed>>18u)/63.f;
    const float phase=float(packed&4095u)/4096.f;
    const float speed=float((packed>>12u)&63u)/63.f;
    float3 local=vertex.position;
    local.x=(frac((local.x+20.f)/40.f-phase)-.5f)*40.f;
    const float3 center=World(local,instance);
    const float3 delta=center-eye[view].xyz;
    const float distance2=dot(delta,delta);
    const float3 axis=Rotate(float3(1,0,0),instance.rotation);
    const float3 across=cross(axis,delta);
    const float edge=saturate((20.f-abs(local.x))*.6f)*saturate((distance2-7.f)*.28f);
    const float visible=vertex.uv1.x<density?edge:0.f;
    const float3 side=across*rsqrt(max(1.e-6f,dot(across,across)));
    const float width=.006f+min(.045f,sqrt(distance2)*.00112f);
    return center+visible*(axis*(.085f+.92f*speed)*vertex.uv.x+side*width*vertex.uv.y);
}

float3 ForestInsectVertex(Vertex vertex,GpuInstance instance,uint view){
    const float units=1.f;
    const float phase=6.2831853f*frac(vertex.uv1.y+float(instance.id&65535u)*.61803399f);
    const float t=faunaFlight.z;
    const float pulse=.5f+.5f*sin(t*(1.3f+vertex.uv1.y)+phase);
    float3 local=vertex.position;
    local.x+=.25f*sin(t*2.8f+phase)+.12f*sin(t*6.1f+phase*2.f)+.07f*sin(t*.45f);
    local.z+=.27f*cos(t*2.3f+phase)+.11f*sin(t*5.7f+phase*3.f)+.05f*cos(t*.38f);
    local.y+=.20f*sin(t*(1.8f+vertex.uv1.y)+phase)+.08f*cos(t*7.f+phase);
    const float3 center=World(local,instance);
    const float3 player=float3(tileViewer.x,tileViewer.z,tileViewer.y);
    const float3 away=center-player;
    const float d=length(away)/units;
    const float3 flightCenter=center+away/max(length(away),.00001f)*units*.20f*(1.f-smoothstep(.25f,1.1f,d));
    const float3 delta=eye[view].xyz-flightCenter;
    const float3 facing=normalize(delta+float3(0,0,.000001f));
    const float3 right=normalize(cross(float3(0,1,0),facing)+float3(.000001f,0,0));
    const float3 up=cross(facing,right);
    const float gate=frac(vertex.uv1.x+float(instance.id&65535u)*.75487766f);
    const float visible=gate<forestAtmosphere.z?1.f:0.f;
    const float distance=length(delta)/units;
    const float size=lerp(.001f,.005f,vertex.uv1.y)*(.75f+.25f*pulse);
    const float radius=units*size*faunaFlight.x*visible*smoothstep(.05f,.22f,distance)*(1.f-smoothstep(12.f,22.f,distance));
    return flightCenter+radius*(right*vertex.uv.x+up*vertex.uv.y);
}

// Object-space motion is shared by both eyes and all camera passes.
// Each grain has a fixed random phase and amplitude, not a changing
// per-frame random number. The shadow proxy and instance stay untouched.
// Each tetrahedron shares its parent center and packed genealogy.
float3 GhostFragmentDirection(float seed,uint slot){
    const float k=seed*73.71f+float(slot)*2.39996323f;
    const float y=2.f*frac(seed*11.37f+float(slot)*.61803399f)-1.f;
    const float radial=sqrt(max(0.f,1.f-y*y));
    return float3(radial*cos(k),y,radial*sin(k));
}
float3 GhostDustOffset(float grainSeed,float drift,GpuInstance inst){
    const float seed=frac(grainSeed+float(inst.id&65535u)*.61803399f);
    const float phase=seed*6.2831853f;
    const float t=timing.z*(.65f+.85f*seed);
    return drift*float3(sin(t+phase),sin(t*.71f+phase*2.f),cos(t*.89f+phase));
}
float3 GhostFragmentWorld(Vertex v,GpuInstance inst){
    const uint packed=(uint)v.uv1.y;
    const uint slot=packed>>17u;
    const float seed=float(packed&4095u)/4095.f;
    const float drift=.008f+.012f*float((packed>>12u)&31u)/31.f;
    const float t=3.f*float(inst.visualData&65535u)/65535.f;
    const float3 center=float3(v.uv,v.uv1.x);
    const float3 corner=v.position-center;
    const float individual=frac(seed+float(inst.id&65535u)*.38196601f);
    const float split1=.16f+.48f*individual;
    const uint child=slot==0u?0u:slot<=4u?slot-1u:(slot-5u)/4u;
    const uint micro=slot>=5u?(slot-5u)%4u:0u;
    const float split2=split1+.64f+.40f*frac(individual+float(child)*.38196601f);
    const float first=smoothstep(split1,split1+.18f,t);
    const float second=smoothstep(split2,split2+.22f,t);
    const float parentTravel=1.f-exp(-1.8f*max(0.f,t-split1));
    const float childTravel=1.f-exp(-2.1f*max(0.f,t-split1));
    const float microTravel=1.f-exp(-2.6f*max(0.f,t-split2));
    const float3 parentDirection=GhostFragmentDirection(individual,0u);
    float3 offset=GhostDustOffset(seed,drift,inst)*(1.f-.8f*first);
    offset+=parentDirection*(.18f*parentTravel);
    float size=1.f-first;
    if(slot>0u){
        const float3 direction=GhostFragmentDirection(individual,child+1u);
        offset+=direction*(.43f*childTravel);
        size=.63f*first*(1.f-second);
        if(slot>=5u){
            const float3 fine=GhostFragmentDirection(individual+float(child)*.173f,micro+9u);
            offset+=fine*(.28f*microTravel);
            const float end=2.55f+.44f*frac(individual+float(slot)*.75487766f);
            size=.40f*second*(1.f-smoothstep(split2+.22f,end,t));
        }
    }
    // A small continuous swirl follows the expanding cloud. All vertices
    // of a grain share its translation and scale, in both stereo eyes.
    const float envelope=smoothstep(0.f,.4f,t)*(1.f-smoothstep(2.1f,3.f,t));
    offset+=envelope*.05f*float3(sin(t*2.7f+seed*19.f),sin(t*1.9f+seed*31.f),cos(t*2.2f+seed*23.f));
    offset.y+=.12f*smoothstep(.3f,3.f,t);
    return World(center+offset+corner*size,inst);
}
float3 GhostDustWorld(Vertex v,GpuInstance inst){
    if((inst.visualData&0x80000000u)!=0u)return GhostFragmentWorld(v,inst);
    return World(v.position+GhostDustOffset(v.uv1.x,v.uv1.y,inst),inst);
}
float3 CameraMeshWorld(Vertex v,GpuInstance inst,uint view,float3 restWorld){
    float3 world=WeatherLeafWorld(restWorld,inst);
#if !OASIS_SHUTTLE_CRT
    if((inst.flags&ShuttleSpeedDustFlag)!=0u)world=ShuttleDustVertex(v,inst,view);
    if((inst.flags&OASIS_INSTANCE_FOREST_INSECTS)!=0u)world=ForestInsectVertex(v,inst,view);
    if((inst.flags&OASIS_INSTANCE_GHOST_VISIBLE)!=0u)world=GhostDustWorld(v,inst);
#endif
    return world;
}

// Keep the rotated vertex local until the common eye translation has
// cancelled. All rigid mesh passes use the same order of operations.
float4 CameraClip(Vertex v,GpuInstance inst,uint view,float3 world){
    if(eyeLow[view].w==0.f)return mul(float4(world,1),vp[view]);
    precise float3 anchor=(inst.positionRadius.xyz-eye[view].xyz)+(inst.positionLow.xyz-eyeLow[view].xyz);
    precise float3 relative=anchor+Rotate(v.position*inst.scale.xyz,inst.rotation);
#if !OASIS_SHUTTLE_CRT
    if(WeatherParticleId(inst.id)||(inst.flags&(ShuttleSpeedDustFlag|OASIS_INSTANCE_FOREST_INSECTS|OASIS_INSTANCE_GHOST_VISIBLE))!=0u)
        relative=(world-eye[view].xyz)-eyeLow[view].xyz;
    else
#endif
    if((inst.flags&OASIS_INSTANCE_FOREST)!=0u)
        relative+=world-World(v.position,inst);
    precise float4 clip=mul(float4(relative,0.f),vp[view]);
    clip.z+=eyeLow[view].w;
    return clip;
}

#if !OASIS_SHUTTLE_CRT
// Only weather vertices can carry an eye-zero-relative position.
// Ordinary scene vertices never depend on the opposite eye.
float4 WeatherClip(Vertex v,GpuInstance inst,uint view,float3 world){
    if(inst.id<0x53000004u)return CameraClip(v,inst,view,world);
    if(eyeLow[view].w==0.f)return mul(float4(world+eye[0].xyz,1),vp[view]);
    precise float3 relative=world+(eye[0].xyz-eye[view].xyz)+(eyeLow[0].xyz-eyeLow[view].xyz);
    precise float4 clip=mul(float4(relative,0.f),vp[view]);
    clip.z+=eyeLow[view].w;
    return clip;
}
#endif

float4 WorldMeshletSphere(GpuInstance instance,float4 local){
    const float3 scale=abs(instance.scale.xyz);
    return float4(World(local.xyz,instance),local.w*max(scale.x,max(scale.y,scale.z))+0.00291262136f+(weatherParams.x>0.f&&(instance.flags&OASIS_INSTANCE_FOREST)!=0u&&(instance.flags&(OASIS_INSTANCE_METRIC_BARK|OASIS_INSTANCE_FOREST_INSECTS))==0u?.23f:0.f));
}
bool MeshletSphereInAnyView(float4 sphere,float3 anchor,float3 offset){
    const float radius=sphere.w;
    // The mesh output counts and triangle indices are shared by all view instances.
    [loop]for(uint eyeIndex=0;eyeIndex<ViewCount;++eyeIndex){
        const float3 eyeCenter=eyeLow[eyeIndex].w==0.f?sphere.xyz:
            ((anchor-eye[eyeIndex].xyz)-eyeLow[eyeIndex].xyz)+offset;
        const float4 center=float4(eyeCenter,1.f);
        bool inside=true;
        [unroll]for(uint plane=0;plane<6u;++plane)
            inside=inside&&(dot(center,meshletClipPlanes[eyeIndex][plane])>=-radius);
        if(inside)return true;
    }
    return false;
}
bool PagedMeshletInAnyView(GpuInstance instance,uint meshlet){
    [branch]if(!IsForestPage(instance.mesh)||(dimensions.w&VisibilityMeshletFrustumBypass)!=0u)return true;
    StructuredBuffer<float4> bounds=ResourceDescriptorHeap[DomainResource(ResourceDomainMeshes,Mg2Bounds)];
    const float4 local=bounds[meshlet];
    return MeshletSphereInAnyView(WorldMeshletSphere(instance,local),instance.positionRadius.xyz,
        Rotate(local.xyz*instance.scale.xyz,instance.rotation));
}

[outputtopology("triangle")]
[numthreads(64,1,1)]
void MeshMain(uint tid:SV_GroupIndex,uint3 group:SV_GroupID,uint view:SV_ViewID,
              out vertices Out verts[128],out indices uint3 tris[128]){
    uint4 generation=0;
    if(resourceAbi.w!=0xffffffffu){
        StructuredBuffer<uint4> state=ResourceDescriptorHeap[resourceAbi.w];
        generation=state[0];
    }
    uint vertexCount=0u,triangleCount=0u;
    GpuInstance inst=(GpuInstance)0;
    Meshlet m=(Meshlet)0;
    const uint drawOrdinal=objectIndex+group.y;
    uint instanceIndex=drawOrdinal;
    if(param2==3u)instanceIndex=OpaqueRenderIndex(drawOrdinal);
    else if(param2==4u){
        StructuredBuffer<uint> compact=ResourceDescriptorHeap[TileMarksSRV];
        instanceIndex=compact[drawOrdinal];
    }
    if(param2==3u||param2==4u)inst=LoadCameraInstance(instanceIndex);
    else inst=LoadInstance(instanceIndex);
    const bool replaced=generation.y!=0u&&
        instanceIndex>=cutSourceRange.x&&instanceIndex<cutGeometry.w&&
        (inst.id&0x80000000u)!=0u&&(inst.flags&19u)==0u;
    if(!replaced&&(inst.flags&128u)==0u){
        const MeshRange range=LoadMeshRange(inst.mesh);
        StructuredBuffer<Meshlet> meshlets=ResourceDescriptorHeap[
            NonUniformResourceIndex(MeshResource(inst.mesh,MeshMeshlets,Mg2Meshlets))];
        const uint meshlet=MeshletOrdinal(group);
        if(meshlet<range.meshletCount){
            const uint index=range.firstMeshlet+meshlet;
            if(PagedMeshletInAnyView(inst,index)){
                m=meshlets[index];
                vertexCount=m.vertexCount;
                triangleCount=m.triangleCount;
            }
        }
    }
    // DXIL mesh validation requires exactly one dominating output-count call.
    SetMeshOutputCounts(vertexCount,triangleCount);
#if !OASIS_SHUTTLE_CRT
    [branch]if(WeatherParticleId(inst.id)){
        // Weather sources have exactly three consecutive vertices per leaf,
        // flake or drop. Evaluate the field once, expand the three corners
        // and write their shared attributes without the general rigid path.
        for(uint particle=tid;particle<triangleCount;particle+=64u){
            StructuredBuffer<Vertex> vertices=ResourceDescriptorHeap[
                NonUniformResourceIndex(MeshResource(inst.mesh,MeshVertices,Mg2Vertices))];
            const uint first=particle*3u;
            const Vertex seed=vertices[MeshletVertexIndex(inst.mesh,m.vertexOffset+first)];
            const WeatherParticleFrame f=WeatherParticleBasis(seed,inst);
            [unroll]for(uint k=0;k<3u;++k){
                const float2 corner=k==0u?float2(-.8f,-1.f):k==1u?float2(.8f,-1.f):float2(0.f,1.f);
                const float3 world=WeatherParticlePosition(f,corner);
                const uint j=first+k;
                precise float4 clipPosition=WeatherClip(seed,inst,view,world);
                verts[j].position=clipPosition;
                verts[j].world=world;verts[j].normal=float3(0,1,0);
                verts[j].uv=corner;verts[j].uv1=seed.uv1;
                verts[j].material=inst.material;verts[j].view=view;verts[j].receiver=inst.id;
                verts[j].forestTint=float3(1.f,1.f,1.f);
            }
            tris[particle]=uint3(first,first+1u,first+2u);
        }
    }else
#endif
    {
    for(uint vertex=tid;vertex<vertexCount;vertex+=64u){
        StructuredBuffer<Vertex> vertices=ResourceDescriptorHeap[
            NonUniformResourceIndex(MeshResource(inst.mesh,MeshVertices,Mg2Vertices))];
        const uint index=MeshletVertexIndex(inst.mesh,m.vertexOffset+vertex);
        Vertex v=vertices[index];
        if((inst.flags&2u)!=0u){
            StructuredBuffer<Vertex> deformed=
                ResourceDescriptorHeap[DynamicVertices];
            v=deformed[index+SkinOffset(inst.mesh)];
        }
        const float3 restWorld=World(v.position,inst);
        const float3 world=CameraMeshWorld(v,inst,view,restWorld);
        // Match the depth prepass even when color also uses the rest position.
        precise float4 clipPosition=CameraClip(v,inst,view,world);
        verts[vertex].position=clipPosition;
        // On moving rigs interpolate the same local triangle that was
        // projected by CameraClip. Never interpolate absolute planet metres
        // or recover the contact from a neighbouring depth sample.
        verts[vertex].world=world;
        if(SolarRig(inst.id)&&eyeLow[view].w!=0.f){
            precise float3 anchor=(inst.positionRadius.xyz-eye[view].xyz)+(inst.positionLow.xyz-eyeLow[view].xyz);
            precise float3 relative=anchor+Rotate(v.position*inst.scale.xyz,inst.rotation);
            verts[vertex].world=relative;
        }
        verts[vertex].normal=normalize(Rotate(v.normal/
            (sign(inst.scale.xyz)*max(abs(inst.scale.xyz),.000001)),
            inst.rotation));
        verts[vertex].uv=v.uv*InstanceSurfaceUVScale(inst);verts[vertex].uv1=v.uv1;
        verts[vertex].material=inst.material;verts[vertex].view=view;verts[vertex].receiver=inst.id;
        verts[vertex].forestTint=ForestGreenFactor(inst,restWorld,v.uv1);
#if OASIS_SHUTTLE_CRT
        verts[vertex].crt=(inst.flags&ShuttleCrtFlag)!=0u?inst.visualData:0u;
#endif
    }
    for(uint t=tid;t<triangleCount;t+=64u){
        tris[t]=MeshletTriangle(inst.mesh,m.triangleOffset,t);
    }
    }
}
[outputtopology("triangle")]
[numthreads(64,1,1)]
void ShadowMain(uint tid:SV_GroupIndex,uint3 group:SV_GroupID,
                out vertices Out verts[128],out indices uint3 tris[128]){
    uint4 generation=0;
    if(resourceAbi.w!=0xffffffffu){
        StructuredBuffer<uint4> state=ResourceDescriptorHeap[resourceAbi.w];
        generation=state[0];
    }
    uint vertexCount=0u,triangleCount=0u;
    GpuInstance inst=(GpuInstance)0;
    Meshlet m=(Meshlet)0;
    inst=LoadInstanceStable(objectIndex);
    const bool replaced=generation.y!=0u&&
        objectIndex>=cutSourceRange.x&&objectIndex<cutGeometry.w&&
        (inst.id&0x80000000u)!=0u&&(inst.flags&19u)==0u;
    if(!replaced){
        StructuredBuffer<Meshlet> meshlets=ResourceDescriptorHeap[
            NonUniformResourceIndex(MeshResource(inst.mesh,MeshMeshlets,Mg2Meshlets))];
        const MeshRange range=LoadMeshRange(inst.mesh);
        const uint meshlet=MeshletOrdinal(group);
        if(meshlet<range.meshletCount){
            m=meshlets[range.firstMeshlet+meshlet];
            vertexCount=m.vertexCount;
            triangleCount=m.triangleCount;
        }
    }
    // One call dominates every possible mesh output store.
    SetMeshOutputCounts(vertexCount,triangleCount);
    for(uint vertex=tid;vertex<vertexCount;vertex+=64u){
        StructuredBuffer<Vertex> vertices=ResourceDescriptorHeap[
            NonUniformResourceIndex(MeshResource(inst.mesh,MeshVertices,Mg2Vertices))];
        const uint index=MeshletVertexIndex(inst.mesh,m.vertexOffset+vertex);
        Vertex v=vertices[index];
        float3 world=WeatherLeafWorld(World(v.position,inst),inst);
        verts[vertex].position=mul(float4(world,1),shadowVP[passIndex]);
        verts[vertex].world=world;
        verts[vertex].normal=Rotate(v.normal,inst.rotation);
        verts[vertex].uv=v.uv*InstanceSurfaceUVScale(inst);verts[vertex].uv1=v.uv1;
        verts[vertex].material=inst.material;verts[vertex].view=0;verts[vertex].receiver=inst.id;
        verts[vertex].forestTint=float3(1.f,1.f,1.f);
    }
    for(uint t=tid;t<triangleCount;t+=64u){
        tris[t]=MeshletTriangle(inst.mesh,m.triangleOffset,t);
    }
}


// Dedicated step-4d raster path. Each indirect command supplies a stable
// block ID and its triangle count. Unselected owners emit no geometry.
[outputtopology("triangle")]
[numthreads(64,1,1)]
void CutMeshMain(uint tid:SV_GroupIndex,uint3 group:SV_GroupID,uint view:SV_ViewID,
                 out vertices Out verts[64],out indices uint3 tris[124]){
    uint local=(group.x+group.y*65535u)*21u;
    StructuredBuffer<uint4> cacheState=ResourceDescriptorHeap[cutRaster.x];
    uint blockDescriptor=cacheState[0].x==0u?cutRaster.y:cutRaster.z;
    StructuredBuffer<CutRasterBlock> blocks=
        ResourceDescriptorHeap[NonUniformResourceIndex(blockDescriptor)];
    CutRasterBlock block=blocks[objectIndex];
    const uint faceCount=cacheState[0].y!=0u&&local<param0?min(21u,param0-local):0u;
    SetMeshOutputCounts(faceCount*3u,faceCount);
    uint descriptor=block.geometryState==0u?cutGeometry.x:cutRaster.w;
    uint start=(block.geometryState==0u?block.firstTriangle:block.activeFirst)+local;
    if(tid<faceCount*3u){
        StructuredBuffer<CutTriangle> source=
            ResourceDescriptorHeap[NonUniformResourceIndex(descriptor)];
        CutTriangle cutFace=source[start+tid/3u];
        const bool retiredLamp=cacheState[0].w!=0u&&(cutFace.pad0&0x00040000u)!=0u;
        Vertex v=cutFace.a;
        if(tid%3u==1u)v=cutFace.b;
        else if(tid%3u==2u)v=cutFace.c;
        precise float4 clipPosition=retiredLamp?float4(0.f,0.f,0.f,1.f):mul(float4(v.position,1),vp[view]);
        verts[tid].position=clipPosition;
        verts[tid].world=v.position;
        verts[tid].normal=normalize(v.normal);
        verts[tid].uv=v.uv;
        verts[tid].uv1=v.uv1;
        verts[tid].material=cutFace.material;
        verts[tid].receiver=cutFace.instanceId;
        verts[tid].forestTint=float3(1.f,1.f,1.f);
        verts[tid].view=view;
    }
    if(tid<faceCount)
        tris[tid]=uint3(tid*3u,tid*3u+1u,tid*3u+2u);
}

[outputtopology("triangle")]
[numthreads(64,1,1)]
void CutShadowMain(uint tid:SV_GroupIndex,uint3 group:SV_GroupID,
                   out vertices Out verts[64],out indices uint3 tris[124]){
    uint local=(group.x+group.y*65535u)*21u;
    StructuredBuffer<uint4> cacheState=ResourceDescriptorHeap[cutRaster.x];
    uint faceCount=cacheState[0].y!=0u&&local<param0?min(21u,param0-local):0u;
    SetMeshOutputCounts(faceCount*3u,faceCount);
    uint blockDescriptor=cacheState[0].x==0u?cutRaster.y:cutRaster.z;
    StructuredBuffer<CutRasterBlock> blocks=
        ResourceDescriptorHeap[NonUniformResourceIndex(blockDescriptor)];
    CutRasterBlock block=blocks[objectIndex];
    uint descriptor=block.geometryState==0u?cutGeometry.x:cutRaster.w;
    uint start=(block.geometryState==0u?block.firstTriangle:block.activeFirst)+local;
    if(tid<faceCount*3u){
        StructuredBuffer<CutTriangle> source=
            ResourceDescriptorHeap[NonUniformResourceIndex(descriptor)];
        CutTriangle cutFace=source[start+tid/3u];
        const bool retiredLamp=cacheState[0].w!=0u&&(cutFace.pad0&0x00040000u)!=0u;
        Vertex v=cutFace.a;
        if(tid%3u==1u)v=cutFace.b;
        else if(tid%3u==2u)v=cutFace.c;
        verts[tid].position=retiredLamp?float4(0.f,0.f,0.f,1.f):mul(float4(v.position,1),shadowVP[passIndex]);
        verts[tid].world=v.position;
        verts[tid].normal=normalize(v.normal);
        verts[tid].uv=v.uv;
        verts[tid].uv1=v.uv1;
        verts[tid].material=cutFace.material;
        verts[tid].receiver=cutFace.instanceId;
        verts[tid].forestTint=float3(1.f,1.f,1.f);
        verts[tid].view=0u;
    }
    if(tid<faceCount){
        StructuredBuffer<CutTriangle> source=
            ResourceDescriptorHeap[NonUniformResourceIndex(descriptor)];
        tris[tid]=(source[start+tid].pad0&4u)!=0u?
            uint3(0u,0u,0u):uint3(3u*tid,3u*tid+1u,3u*tid+2u);
    }
}

// Depth carries only coverage inputs. Keep the legacy shadow shader ABI intact.
// The seed depth is built from the exact selected meshes for both eyes.
bool DepthMeshletVisible(GpuInstance inst,uint index){
    const bool paged=IsForestPage(inst.mesh);
    // The initial seed and published meshes must not read an incomplete Hi-Z.
    // Dynamic/deformed/dust bounds are not the immutable meshlet bounds.
    if(passIndex!=9u||(inst.flags&(2u|ShuttleSpeedDustFlag|OASIS_INSTANCE_GHOST_VISIBLE))!=0u)
        return PagedMeshletInAnyView(inst,index);
    const uint descriptor=DomainResource(ResourceDomainMeshes,
        paged?Mg2Bounds:MeshNativeBounds);
    if(descriptor==0xffffffffu)return true;
    StructuredBuffer<float4> bounds=ResourceDescriptorHeap[NonUniformResourceIndex(descriptor)];
    uint count,stride;bounds.GetDimensions(count,stride);
    if(index>=count)return true;
    const float4 local=bounds[index];
    if(!all(isfinite(local))||local.w<0.f)return true;
    // Both tests used to transform the same immutable MG2 bound separately.
    const float4 sphere=WorldMeshletSphere(inst,local);
    if(paged&&(dimensions.w&VisibilityMeshletFrustumBypass)!=0u)return true;
    if(paged&&!MeshletSphereInAnyView(sphere,inst.positionRadius.xyz,Rotate(local.xyz*inst.scale.xyz,inst.rotation)))return false;
    [loop]for(uint eyeIndex=0;eyeIndex<ViewCount;++eyeIndex){
        const float3 delta=sphere.xyz-eye[eyeIndex].xyz;
        const float reach=sphere.w+.28f;
        if(dot(delta,delta)<=reach*reach)return true;
        float2 lo,hi;float nearest;
        bool inside;
        if(RigidEyeBounds(inst,eyeIndex))inside=RigidFrustum(inst,local,eyeIndex,lo,hi,nearest);
        else inside=Frustum(sphere,eyeIndex,lo,hi,nearest);
        if(inside&&
           ((dimensions.w&VisibilityMeshletHiZBypass)!=0u||!Occluded(lo,hi,nearest,eyeIndex)))
            return true;
    }
    return false;
}
struct DepthOut {
    precise float4 position:SV_Position;
    float2 uv:TEXCOORD0;
    float2 uv1:TEXCOORD3;
    nointerpolation uint material:TEXCOORD1;
#if OASIS_MATERIAL_MASK == 64
    float3 normal:NORMAL0;
    nointerpolation uint receiver:TEXCOORD5;
#endif
};
[outputtopology("triangle")]
[numthreads(64,1,1)]
void DepthMeshMain(uint tid:SV_GroupIndex,uint3 group:SV_GroupID,uint view:SV_ViewID,
              out vertices DepthOut verts[128],out indices uint3 tris[128]){
    uint4 generation=0;
    if(resourceAbi.w!=0xffffffffu){
        StructuredBuffer<uint4> state=ResourceDescriptorHeap[resourceAbi.w];
        generation=state[0];
    }
    uint vertexCount=0u,triangleCount=0u;
    GpuInstance inst=(GpuInstance)0;
    Meshlet m=(Meshlet)0;
    const uint drawOrdinal=objectIndex+group.y;
    const uint instanceIndex=param2==3u?OpaqueRenderIndex(drawOrdinal):drawOrdinal;
    inst=LoadCameraInstance(instanceIndex);
    const bool replaced=generation.y!=0u&&
        instanceIndex>=cutSourceRange.x&&instanceIndex<cutGeometry.w&&
        (inst.id&0x80000000u)!=0u&&(inst.flags&19u)==0u;
    if(!replaced&&(inst.flags&128u)==0u){
        const MeshRange range=LoadMeshRange(inst.mesh);
        StructuredBuffer<Meshlet> meshlets=ResourceDescriptorHeap[
            NonUniformResourceIndex(MeshResource(inst.mesh,MeshMeshlets,Mg2Meshlets))];
        const uint meshlet=MeshletOrdinal(group);
        if(meshlet<range.meshletCount){
            const uint index=range.firstMeshlet+meshlet;
            if(DepthMeshletVisible(inst,index)){
                m=meshlets[index];
                vertexCount=m.vertexCount;
                triangleCount=m.triangleCount;
            }
        }
    }
    // DXIL mesh validation requires exactly one dominating output-count call.
    SetMeshOutputCounts(vertexCount,triangleCount);
    for(uint vertex=tid;vertex<vertexCount;vertex+=64u){
        StructuredBuffer<Vertex> vertices=ResourceDescriptorHeap[
            NonUniformResourceIndex(MeshResource(inst.mesh,MeshVertices,Mg2Vertices))];
        const uint index=MeshletVertexIndex(inst.mesh,m.vertexOffset+vertex);
        Vertex v=vertices[index];
        if((inst.flags&2u)!=0u){
            StructuredBuffer<Vertex> deformed=
                ResourceDescriptorHeap[DynamicVertices];
            v=deformed[index+SkinOffset(inst.mesh)];
        }
        float3 world=CameraMeshWorld(v,inst,view,World(v.position,inst));
#if !OASIS_SHUTTLE_CRT
        if(WeatherParticleId(inst.id))
            verts[vertex].position=WeatherClip(v,inst,view,WeatherParticleVertex(v,inst));
        else
#endif
            verts[vertex].position=CameraClip(v,inst,view,world);
        verts[vertex].uv=v.uv*InstanceSurfaceUVScale(inst);verts[vertex].uv1=v.uv1;
        verts[vertex].material=inst.material;
#if OASIS_MATERIAL_MASK == 64
        verts[vertex].normal=normalize(Rotate(v.normal/
            (sign(inst.scale.xyz)*max(abs(inst.scale.xyz),.000001)),inst.rotation));
        verts[vertex].receiver=inst.id;
#endif
    }
    for(uint t=tid;t<triangleCount;t+=64u){
        tris[t]=MeshletTriangle(inst.mesh,m.triangleOffset,t);
    }
}
// The seed classifier admits only alphaMode==opaque. No PS is needed.
#if OASIS_MATERIAL_MASK == 64
#define DepthSeedOut DepthOut
#else
struct DepthSeedOut {precise float4 position:SV_Position;};
#endif
[outputtopology("triangle")]
[numthreads(64,1,1)]
void DepthSeedMain(uint tid:SV_GroupIndex,uint3 group:SV_GroupID,uint view:SV_ViewID,
              out vertices DepthSeedOut verts[128],out indices uint3 tris[128]){
    uint4 generation=0;
    if(resourceAbi.w!=0xffffffffu){
        StructuredBuffer<uint4> state=ResourceDescriptorHeap[resourceAbi.w];
        generation=state[0];
    }
    uint vertexCount=0u,triangleCount=0u;
    GpuInstance inst=(GpuInstance)0;
    Meshlet m=(Meshlet)0;
    const uint drawOrdinal=objectIndex+group.y;
    const uint instanceIndex=param2==3u?OpaqueRenderIndex(drawOrdinal):drawOrdinal;
    inst=LoadCameraInstance(instanceIndex);
    const bool replaced=generation.y!=0u&&
        instanceIndex>=cutSourceRange.x&&instanceIndex<cutGeometry.w&&
        (inst.id&0x80000000u)!=0u&&(inst.flags&19u)==0u;
    if(!replaced&&(inst.flags&128u)==0u){
        const MeshRange range=LoadMeshRange(inst.mesh);
        StructuredBuffer<Meshlet> meshlets=ResourceDescriptorHeap[
            NonUniformResourceIndex(MeshResource(inst.mesh,MeshMeshlets,Mg2Meshlets))];
        const uint meshlet=MeshletOrdinal(group);
        if(meshlet<range.meshletCount){
            const uint index=range.firstMeshlet+meshlet;
            if(PagedMeshletInAnyView(inst,index)){
                m=meshlets[index];
                vertexCount=m.vertexCount;
                triangleCount=m.triangleCount;
            }
        }
    }
    // DXIL mesh validation requires exactly one dominating output-count call.
    SetMeshOutputCounts(vertexCount,triangleCount);
    for(uint vertex=tid;vertex<vertexCount;vertex+=64u){
        StructuredBuffer<Vertex> vertices=ResourceDescriptorHeap[
            NonUniformResourceIndex(MeshResource(inst.mesh,MeshVertices,Mg2Vertices))];
        const uint index=MeshletVertexIndex(inst.mesh,m.vertexOffset+vertex);
        Vertex v=vertices[index];
        if((inst.flags&2u)!=0u){
            StructuredBuffer<Vertex> deformed=
                ResourceDescriptorHeap[DynamicVertices];
            v=deformed[index+SkinOffset(inst.mesh)];
        }
        float3 world=CameraMeshWorld(v,inst,view,World(v.position,inst));
#if !OASIS_SHUTTLE_CRT
        if(WeatherParticleId(inst.id))
            verts[vertex].position=WeatherClip(v,inst,view,WeatherParticleVertex(v,inst));
        else
#endif
            verts[vertex].position=CameraClip(v,inst,view,world);
#if OASIS_MATERIAL_MASK == 64
        verts[vertex].uv=v.uv*InstanceSurfaceUVScale(inst);verts[vertex].uv1=v.uv1;
        verts[vertex].material=inst.material;
        verts[vertex].normal=normalize(Rotate(v.normal/
            (sign(inst.scale.xyz)*max(abs(inst.scale.xyz),.000001)),inst.rotation));
        verts[vertex].receiver=inst.id;
#endif
    }
    for(uint t=tid;t<triangleCount;t+=64u){
        tris[t]=MeshletTriangle(inst.mesh,m.triangleOffset,t);
    }
}
[outputtopology("triangle")]
[numthreads(64,1,1)]
void CutDepthMeshMain(uint tid:SV_GroupIndex,uint3 group:SV_GroupID,uint view:SV_ViewID,
                 out vertices DepthOut verts[64],out indices uint3 tris[124]){
    uint local=(group.x+group.y*65535u)*21u;
    StructuredBuffer<uint4> cacheState=ResourceDescriptorHeap[cutRaster.x];
    uint blockDescriptor=cacheState[0].x==0u?cutRaster.y:cutRaster.z;
    StructuredBuffer<CutRasterBlock> blocks=
        ResourceDescriptorHeap[NonUniformResourceIndex(blockDescriptor)];
    CutRasterBlock block=blocks[objectIndex];
    const uint faceCount=cacheState[0].y!=0u&&local<param0?min(21u,param0-local):0u;
    SetMeshOutputCounts(faceCount*3u,faceCount);
    uint descriptor=block.geometryState==0u?cutGeometry.x:cutRaster.w;
    uint start=(block.geometryState==0u?block.firstTriangle:block.activeFirst)+local;
    if(tid<faceCount*3u){
        StructuredBuffer<CutTriangle> source=
            ResourceDescriptorHeap[NonUniformResourceIndex(descriptor)];
        CutTriangle cutFace=source[start+tid/3u];
        const bool retiredLamp=cacheState[0].w!=0u&&(cutFace.pad0&0x00040000u)!=0u;
        Vertex v=cutFace.a;
        if(tid%3u==1u)v=cutFace.b;
        else if(tid%3u==2u)v=cutFace.c;
        verts[tid].position=retiredLamp?float4(0.f,0.f,0.f,1.f):mul(float4(v.position,1),vp[view]);
        verts[tid].uv=v.uv;
        verts[tid].uv1=v.uv1;
        verts[tid].material=cutFace.material;
#if OASIS_MATERIAL_MASK == 64
        verts[tid].normal=v.normal;verts[tid].receiver=0xffffffffu;
#endif
    }
    if(tid<faceCount)
        tris[tid]=uint3(tid*3u,tid*3u+1u,tid*3u+2u);
}

// Camera coverage uses the undisplaced surface UVs in every raster pass.
// The hardware OMM remains the mip-zero ray-intersection representation.
float CameraCoverageAlpha(Surface surface,float2 uv,float2 uv1){
    float alpha=surface.opacity.x;
    if(surface.albedo!=0xffffffffu)alpha*=SampleMaterial(surface.albedo,surface,0,uv,uv1).a;
    return alpha;
}
#if OASIS_MATERIAL_MASK == 64
uint2 SolarPublishReceiver(DepthOut i,bool front,Surface surface,bool opaqueSeed){
    // Moving vehicle parts cast into the common TLAS as usual. Resolve
    // their own light once, in the colour pass with the actual triangle.
    if(SolarRig(i.receiver))return uint2(1u,0u);
    // H1 keeps solar visibility in the geometric-normal domain. Opaque
    // PBR architecture can now use the same result even with normal maps
    // and procedural relief; the actual BRDF remains in the color shader.
    // Modified-normal cutouts retain the original fragment fallback.
    const uint kind=surface.extra.w;
    const bool geometricReceiver=opaqueSeed||surface.extra.y==0u||solarCacheInfo.w==4u||
        (surface.normal==0xffffffffu&&surface.procedural.y<=0.f);
    const bool materialAdmitsSun=kind!=1u&&kind!=7u&&kind!=9u&&
        (solarCacheInfo.w==4u||(kind!=3u&&kind!=4u&&kind!=5u&&kind!=6u&&
            kind!=8u&&kind!=10u&&kind!=11u));
    // Marker 1 distinguishes a visible excluded material from empty depth.
    if(!geometricReceiver||!materialAdmitsSun||(!opaqueSeed&&surface.extra.y==2u))return uint2(1u,0u);
    float3 n=normalize(i.normal);
    if(surface.extra.z&&!front)n=-n;
    if(!all(isfinite(n))||dot(n,n)<.5f)return uint2(1u,0u);
    // Bit 30 is spare in the packed 2x15-bit normal. Thin foliage can receive
    // sunlight on either side; the compute pass orients the ray to the light.
    const uint thin=(surface.extra.z!=0u&&surface.opticalLayers.w>0.f)?0x40000000u:0u;
    return uint2(SolarPackReceiverNormal(n)|thin,i.receiver);
}
uint2 CameraSolarDepthPixel(DepthOut i,bool front:SV_IsFrontFace):SV_Target0{
    StructuredBuffer<Surface> materials=ResourceDescriptorHeap[Materials];
    const Surface surface=materials[i.material];
    if(surface.extra.y)clip(CameraCoverageAlpha(surface,i.uv,i.uv1)-surface.opacity.y);
    return SolarPublishReceiver(i,front,surface,false);
}
// The seed list contains only opaque geometry. No alpha texture access.
[earlydepthstencil]
uint2 CameraSolarSeedPixel(DepthOut i,bool front:SV_IsFrontFace):SV_Target0{
    StructuredBuffer<Surface> materials=ResourceDescriptorHeap[Materials];
    return SolarPublishReceiver(i,front,materials[i.material],true);
}
#endif
void CameraDepthPixel(DepthOut i){StructuredBuffer<Surface> materials=ResourceDescriptorHeap[Materials];Surface surface=materials[i.material];if(surface.extra.y)clip(CameraCoverageAlpha(surface,i.uv,i.uv1)-surface.opacity.y);}
void DepthPixel(Out i){StructuredBuffer<Surface> materials=ResourceDescriptorHeap[Materials];Surface surface=materials[i.material];if(surface.extra.y)clip(CameraCoverageAlpha(surface,i.uv,i.uv1)-surface.opacity.y);}
float StaticShadow(float3 p,Light light,uint slot) {
    float3 d=p-light.positionRadius.xyz;float3 ad=abs(d);uint face=ad.x>=ad.y&&ad.x>=ad.z?(d.x>=0?0:1):ad.y>=ad.z?(d.y>=0?2:3):(d.z>=0?4:5);
    float4 clip=mul(float4(p,1),shadowVP[slot*6+face]);if(clip.w<=0)return 1;float3 ndc=clip.xyz/clip.w;if(ndc.z<0||ndc.z>1)return 1;
    float2 uv=ndc.xy*float2(.5,-.5)+.5,tile=float2((slot%2)*3+face%3,(slot/2)*2+face/3);float result=0;
    Texture2D<float> atlas=ResourceDescriptorHeap[ShadowAtlas];SamplerComparisonState comparison=SamplerDescriptorHeap[1];
    [unroll]for(int y=-1;y<=1;y++)[unroll]for(int x=-1;x<=1;x++){float2 q=clamp(uv+float2(x,y)/512,.5/512,1-.5/512);result+=atlas.SampleCmpLevelZero(comparison,(q+tile)/float2(6,4),ndc.z+.0006);}return result/9;
}
float Visibility(float3 p,float3 tracePoint,float3 lightDelta,float3 n,Light light,uint index,uint opticalSample=OpticalNoSample,
                 uint receiver=0xffffffffu,uint receiverMaterial=0xffffffffu,float3 receiverNormal=float3(0,0,0),float footprint=0.f,
                  float2 screen=float2(0,0),uint view=0xffffffffu,bool opaqueReceiver=false,float receiverDepth=0.f) {
    // Derivatives are evaluated by the caller; helpers have no color output.
    if(IsHelperLane())return 1.f;
    if(!((uint)light.parameters.z&1)){
        // Room lamps deliberately have no static shadow atlas. Only a room
        // touched by a human proxy receives this cheap, opaque-only query.
        if(((uint)light.parameters.z&OASIS_LIGHT_GHOST_OCCLUSION)==0u||RayInstanceCount==0u)return 1.f;
        RayDesc ghostRay;ghostRay.Origin=p+n*.012f;
        const float3 delta=light.positionRadius.xyz-ghostRay.Origin;
        const float reach=length(delta);
        if(reach<=.03f)return 1.f;
        ghostRay.Direction=delta/reach;ghostRay.TMin=.012f;ghostRay.TMax=reach-.012f;
        RaytracingAccelerationStructure ghostScene=ResourceDescriptorHeap[TLAS];
        RayQuery<RAY_FLAG_ACCEPT_FIRST_HIT_AND_END_SEARCH|RAY_FLAG_SKIP_PROCEDURAL_PRIMITIVES> ghostQuery;
        RayDesc localTrace=ghostRay;localTrace.Origin=tracePoint+n*.012f;
        ghostQuery.TraceRayInline(ghostScene,RAY_FLAG_NONE,OASIS_RAY_GHOST_PROXY,localTrace);
        while(ghostQuery.Proceed()){}
        return ghostQuery.CommittedStatus()==COMMITTED_TRIANGLE_HIT?.22f:1.f;
    }
    bool directional=((uint)light.parameters.z&2)!=0;float3 direction=lightDelta;float distance=directional?timing.y:length(direction);
    int slot=(int)light.parameters.y;
    const bool sun=HasGlobalSun&&index==LightCount&&slot<0;
    // The BRDF is evaluated with the mapped shading normal in ShadeLight.
    // Global solar visibility belongs to the actual raster surface instead.
    const bool geometricSun=sun&&opaqueReceiver&&view<ViewCount&&
        all(isfinite(receiverNormal))&&dot(receiverNormal,receiverNormal)>.5f;
    const float3 visibilityNormal=geometricSun?receiverNormal:n;
    // A fully blocked static shadow cannot be made visible by a dynamic ray.
    // Evaluate the atlas once, before any BVH traversal; the product is unchanged.
    const float staticVisibility=slot>=0?StaticShadow(p+n*0.0582524271f,light,(uint)slot):1.f;
    if(staticVisibility<=0.f)return 0.f;
    if((Quality==0&&index>=4)||RayInstanceCount==0)return staticVisibility;
    const float bias=geometricSun?SolarBias(receiver,footprint):.0582524271f;
    RaytracingAccelerationStructure scene=ResourceDescriptorHeap[TLAS];RayDesc ray;ray.Origin=p+visibilityNormal*bias;ray.Direction=normalize(direction);ray.TMin=bias;ray.TMax=max(0.0873786407f,distance-0.291262136f);
    if(solarSun.w>0.f&&sphereScene.z==0u){
        // Only the active body's geometry occupies this canonical space.
        const float3 local=ray.Origin-atmosphereSphere.xyz;
        const float along=dot(local,ray.Direction);
        const float disc=along*along+atmosphereSphere.w*atmosphereSphere.w-dot(local,local);
        ray.TMax=clamp(-along+sqrt(max(0.f,disc))+0.0873786407f,0.0873786407f,ray.TMax);
    }
    const uint rayMask=slot>=0?2u:3u;
    if(geometricSun)ray.TMax=SolarTraceLimit(ray.Origin,ray.Direction);
    // Solar visibility reuses a small neighborhood of receiver samples.
    // Keep exact cut tracing over that neighborhood, not the whole forest.
    const float cutMargin=geometricSun?max(.10f,8.f*max(0.f,footprint)):0.f;
    const bool useCut=CutRayRelevant(ray,CutRayActive(),cutMargin);
    if(sun)OpticalCount(opticalSample,0u);
    // 0: adaptive two-anchor visibility, 1: original exact per-fragment DXR,
    // 2: diagnostic bypass only; 3: LOW 4x4 surface-validated prepass.
    // Local lights and their atlas are independent of solar quality.
    if(sun&&reflectionSettings.w==2.f){
        OpticalCount(opticalSample,20u);
        return 1.f;
    }
    if(sun&&(reflectionSettings.w==0.f||reflectionSettings.w==3.f)&&!useCut&&opaqueReceiver&&view<ViewCount){
        if(SolarRig(receiver)){
            ray.Origin=tracePoint+visibilityNormal*bias;
            return AdaptiveSolarVisibility(ray,receiver,receiverMaterial,visibilityNormal,footprint,screen,view,opticalSample);
        }
        float sampled;
        if(SolarResolvedVisibility(screen,view,receiverDepth,visibilityNormal,receiver,opticalSample,sampled))
            return sampled;
        OpticalCount(opticalSample,27u);
        if(DomainResource(ResourceDomainLighting,LightingSolarVisibility)!=0xffffffffu)
            OpticalCount(opticalSample,31u);
        // A missing receiver is handled by the pre-existing material wave
        // sharing path. Exact mode and live cut tracing remain untouched.
        ray.Origin=tracePoint+visibilityNormal*bias;
        return AdaptiveSolarVisibility(ray,receiver,receiverMaterial,visibilityNormal,
            footprint,screen,view,opticalSample);
    }
    if(sun)OpticalCount(opticalSample,2u);
    RayQuery<RAY_FLAG_ACCEPT_FIRST_HIT_AND_END_SEARCH> q;
    RayDesc localTrace=ray;localTrace.Origin=tracePoint+visibilityNormal*bias;
    q.TraceRayInline(scene,RAY_FLAG_NONE,HardwareRayMask(rayMask,useCut)|OASIS_RAY_GHOST_PROXY,localTrace);
    float transmission=1.f;
    while(q.Proceed()){
        if(q.CandidateType()!=CANDIDATE_NON_OPAQUE_TRIANGLE)continue;
        const uint rayIndex=q.CandidateInstanceID();
        if(useCut&&RayUsesCutReplacement(rayIndex))continue;
        if(sun)OpticalCount(opticalSample,23u);
        const float2 opacity=RayOpacity(rayIndex,q.CandidatePrimitiveIndex(),q.CandidateGeometryIndex(),q.CandidateTriangleBarycentrics());
        if(opacity.y==2)transmission*=1.f-opacity.x;
        else if(opacity.x>0.f)q.CommitNonOpaqueTriangleHit();
    }
    if(q.CommittedStatus()==COMMITTED_TRIANGLE_HIT)return 0.f;
    if(useCut&&slot<0&&TraceCutRay(ray,rayMask,true).descriptor!=0xffffffffu)return 0.f;
    return transmission*staticVisibility;
}
float BarkSpecularScale(Surface s){return s.extra.w==15u?saturate(float(forestFogBinding.y)*.01f):1.f;}
float3 BRDF(float3 base,float roughness,float metal,float3 n,float3 v,float3 l,float3 irradiance,float dielectricF0,float specularScale){float3 h=normalize(v+l);float nl=saturate(dot(n,l)),nv=saturate(dot(n,v)),nh=saturate(dot(n,h)),vh=saturate(dot(v,h));float a=max(.045,roughness*roughness),a2=a*a;float denominator=nh*nh*(a2-1)+1;float d=a2/max(Pi*denominator*denominator,.0001);float k=(roughness+1)*(roughness+1)/8;float g=(nv/(nv*(1-k)+k))*(nl/(nl*(1-k)+k));float3 fresnel=lerp(dielectricF0.xxx,base,metal)+(1-lerp(dielectricF0.xxx,base,metal))*pow(1-vh,5);return ((1-fresnel)*(1-metal)*base/Pi+specularScale*fresnel*d*g/max(4*nv*nl,.001))*irradiance*nl;}
// Energy-partitioned thin diffuse sheet. The existing dielectric specular
// lobe stays on the illuminated face; diffuse transmission is not emission
// and does not change the geometric/OMM alpha coverage.
float3 ThinSurfaceBRDF(float3 base,float roughness,float metal,float3 n,float3 v,
                       float3 l,float3 irradiance,float dielectricF0,float diffuseTransmission,float specularScale){
    [branch]if(diffuseTransmission<=0.f)
        return BRDF(base,roughness,metal,n,v,l,irradiance,dielectricF0,specularScale);
    const float nl=dot(n,l);
    if(nl>0.f)
        return BRDF(base*(1.f-diffuseTransmission),roughness,metal,n,v,l,irradiance,dielectricF0,specularScale);
    return base*irradiance*((1.f-dielectricF0)*(1.f-metal)*diffuseTransmission*
                            saturate(-nl)/Pi);
}
float MicroVisibility(float3 p,float3 geometricNormal,Light source,float3 l,float distance,uint sampleIndex){
    if(source.parameters.w<=0.f||RayInstanceCount==0u)return 1.f;
    // Millimetric bias, not the luminaire's 5.8 cm / 29.1 cm offsets.
    const float3 side=dot(geometricNormal,l)>=0.f?geometricNormal:-geometricNormal;
    RayDesc ray;ray.Origin=p+side*.0005f;
    const float3 delta=source.positionRadius.xyz-ray.Origin;
    const float lengthToSource=length(delta);
    ray.Direction=delta/max(lengthToSource,1.e-6f);
    ray.TMin=.0005f;ray.TMax=lengthToSource-source.parameters.y;
    if(ray.TMax<=ray.TMin)return 1.f;
    const bool useCut=CutRayRelevant(ray,CutRayActive());
    RaytracingAccelerationStructure scene=ResourceDescriptorHeap[TLAS];
    RayQuery<RAY_FLAG_ACCEPT_FIRST_HIT_AND_END_SEARCH|RAY_FLAG_SKIP_PROCEDURAL_PRIMITIVES> q;
    OpticalCount(sampleIndex,39u);
    RayDesc localTrace=ray;localTrace.Origin-=traceBase.xyz;
    q.TraceRayInline(scene,RAY_FLAG_NONE,HardwareRayMask(3u,useCut)|OASIS_RAY_GHOST_PROXY,localTrace);
    float transmission=1.f;
    while(q.Proceed()){
        if(q.CandidateType()!=CANDIDATE_NON_OPAQUE_TRIANGLE)continue;
        OpticalCount(sampleIndex,40u);
        const uint instance=q.CandidateInstanceID();
        if(useCut&&RayUsesCutReplacement(instance))continue;
        const float2 opacity=RayOpacity(instance,q.CandidatePrimitiveIndex(),q.CandidateGeometryIndex(),q.CandidateTriangleBarycentrics());
        if(opacity.y==2.f)transmission*=1.f-opacity.x;
        else if(opacity.x>0.f)q.CommitNonOpaqueTriangleHit();
    }
    if(q.CommittedStatus()==COMMITTED_TRIANGLE_HIT){OpticalCount(sampleIndex,41u);return 0.f;}
    if(useCut&&TraceCutRay(ray,3u,true).descriptor!=0xffffffffu){OpticalCount(sampleIndex,41u);return 0.f;}
    return transmission;
}
float3 ShadeMicroLights(float3 p,float3 base,float roughness,float metal,float3 n,float3 v,float3 geometricNormal,float dielectricF0,float diffuseTransmission,float specularScale,uint sampleIndex,bool bark){
    [branch]if(microInfo.x==0u||any(p<microLow.xyz)||any(p>microHigh.xyz))return 0.f;
    float3 result=0.f;
    [loop]for(uint j=0;j<microInfo.x;++j){
        float3 l;float distance;
        const float3 irradiance=MicroIrradiance(microLights[j],p,l,distance)*(bark&&microLights[j].parameters.z==0.f?microTuning.y:1.f);
        if(all(irradiance<=0.f))continue;
        const float3 contribution=ThinSurfaceBRDF(base,roughness,metal,n,v,l,irradiance,dielectricF0,diffuseTransmission,specularScale);
        if(all(contribution<=0.f))continue;
        OpticalCount(sampleIndex,38u);
        result+=contribution*MicroVisibility(p,geometricNormal,microLights[j],l,distance,sampleIndex);
    }
    return result;
}
float3 ShadeLight(float3 fromEye,uint eyeIndex,float3 p,float3 base,float roughness,float metal,float3 n,float3 v,Light light,uint index,bool indoors,float dielectricF0,inout float4 roomRadiance,float diffuseTransmission=0.f,float specularScale=1.f,uint opticalSample=OpticalNoSample,
                  uint receiver=0xffffffffu,uint receiverMaterial=0xffffffffu,float3 receiverNormal=float3(0,0,0),float footprint=0.f,
                  float2 screen=float2(0,0),uint view=0xffffffffu,bool opaqueReceiver=false,float receiverDepth=0.f,float2 coat=float2(0,1)){


    if(light.colorPower.w<=0||all(light.colorPower.rgb==0))return 0;
    const bool room=IsRoomLight(light);
    if((indoors&&!room)||(room&&!RoomLightReaches(light,p)))return 0;
    float3 bounce=0.f;
    if(room){
        // Reuse the already evaluated low-frequency room lighting. No second
        // BVH or probe traversal is required to approximate a broad reflection.
        const float3 irradiance=RoomDiffuseBounce(light,index,p,n,1.f.xxx,0.f);
        bounce=base*(1.f-metal)*irradiance;
        roomRadiance+=float4(irradiance,1.f);
    }
    bool directional=((uint)light.parameters.z&2)!=0;
    precise float3 delta=directional?-light.directionOuter.xyz:light.positionRadius.xyz-p;
    if(index==mobileLamps.x||index==mobileLamps.y){
        const float3 partOffset=shuttleLamp[index==mobileLamps.x?0u:1u].xyz;
        delta=((shuttleOrigin.xyz-eye[eyeIndex].xyz)-eyeLow[eyeIndex].xyz)+(partOffset-fromEye);
    }else if(index==mobileLamps.z){
        delta=((roadOrigin.xyz-eye[eyeIndex].xyz)-eyeLow[eyeIndex].xyz)+(roadLamp.xyz-fromEye);
    }
    if(diffuseTransmission<=0.f&&dot(n,delta)<=0.f)return bounce;


    float distanceSquared=dot(delta,delta);
    if(!directional&&distanceSquared>=light.positionRadius.w*light.positionRadius.w)return bounce;
    float distance=sqrt(distanceSquared);
    float3 direction=delta/max(distance,0.0291262136f);
    float falloff=1;
    if(!directional){


        float ratio=distance/light.positionRadius.w;
        float ratioSquared=ratio*ratio;
        float fade=saturate(1-ratioSquared*ratioSquared);
        falloff=fade*fade/max(16.9667263f,distanceSquared);
        if(!room&&light.directionOuter.w<-1.5f)falloff*=ShuttleRoadMask(-delta,float3(0,0,0),light.directionOuter.xyz)*lerp(.4f,1.f,smoothstep(10.f,45.f,distance));
        else if(!room&&light.directionOuter.w>-1)
            falloff*=saturate((dot(-direction,light.directionOuter.xyz)-light.directionOuter.w)/max(.00001,light.parameters.x-light.directionOuter.w));
        if(falloff<=0)return bounce;
    }
    const float3 incident=light.colorPower.rgb*light.colorPower.w*falloff;
    float3 unshadowed=ThinSurfaceBRDF(base,roughness,metal,n,v,direction,incident,dielectricF0,diffuseTransmission,specularScale);
    // Share the sun visibility test with the underlying paint.
    [branch]if(coat.x>0.f){
        const float fc=.04f+.96f*pow(1.f-saturate(dot(v,normalize(v+direction))),5.f);
        unshadowed=unshadowed*(1.f-coat.x*fc)+coat.x*BRDF(0.f.xxx,coat.y,0.f,n,v,direction,incident,.04f,1.f);
    }
    if(all(unshadowed<=0.f))return bounce;
    const float3 lightSideNormal=diffuseTransmission>0.f&&dot(n,direction)<0.f?-n:n;
    float shadow=Visibility(p,TracePoint(fromEye,eyeIndex),delta,lightSideNormal,light,index,opticalSample,receiver,receiverMaterial,receiverNormal,footprint,screen,view,opaqueReceiver,receiverDepth);
    [branch]if(index==LightCount&&smokeSun[3].w>0.f&&shadow>0.f)
        shadow*=SmokeSolar(fromEye,eyeIndex);
    return bounce+unshadowed*shadow;
}


// Rigid street meshes use the camera material pass, not the botanical ray PSO.
// Evaluate metric height in both eyes with a common fade and per-eye view ray.
float2 PoleSpomUV(Surface s,float2 uv,float3 world,float3 n,float3 view){
    const float3 center=ViewCount>1u?.5*(eye[0].xyz+eye[1].xyz):eye[0].xyz;
    const float facing=abs(dot(n,view));
    float weight=(1.-smoothstep(2.,6.,distance(world,center)))*smoothstep(.06,.22,facing);
    float3 dp1=ddx(world),dp2=ddy(world);
    float2 du=ddx(uv),dv=ddy(uv);
    const float3 area=cross(dp1,dp2);
    const float area2=dot(area,area);
    [branch]if(forestGreen.y<=.5||weight<=0.||area2<1e-22||s.metalRough==0xffffffffu)return uv;
    float3 facet=area*rsqrt(area2);
    if(dot(facet,n)<0.)facet=-facet;
    // Rotate the UV differential onto the smooth cylinder normal.
    float3 k=cross(n,facet);
    float3 ray=view+cross(k,view)+cross(k,cross(k,view))/(1.+saturate(dot(n,facet)));
    float2 shift=-(du*dot(cross(dp2,area),ray)+dv*dot(cross(area,dp1),ray))*
                 (weight*s.parameters.y/(area2*max(.12,facing)));
    Texture2D<float4> height=ResourceDescriptorHeap[NonUniformResourceIndex(s.metalRough)];
    SamplerState smp=SamplerDescriptorHeap[NonUniformResourceIndex((uint)s.mapping[2].rotationSet.w)];
    float prev=height.SampleGrad(smp,uv,du,dv).r-1.;
    [loop]for(uint j=1u;j<=24u;++j){
        float depth=float(j)/24.;
        float error=depth+height.SampleGrad(smp,uv+depth*shift,du,dv).r-1.;
        if(error>=0.)return uv+shift*(depth-saturate(error/max(error-prev,1.e-6))/24.);
        prev=error;
    }
    return uv+shift;
}
float2 UrbanHeightUV(Surface s,float2 uv,float3 world,float3 n,float3 view){
    if(s.extra.w!=2||s.parameters.y<=0||s.metalRough==0xffffffffu)
        return uv;
    float3 dpdx=ddx(world),dpdy=ddy(world);
    float2 duvdx=ddx(uv),duvdy=ddy(uv);
    float det=duvdx.x*duvdy.y-duvdx.y*duvdy.x;
    float facing=abs(dot(view,n));
    if(abs(det)<1.e-7||facing<.09||facing>.985)
        return uv;
    float orientation=det<0?-1:1;
    float3 t=normalize((dpdx*duvdy.y-dpdy*duvdx.y)*orientation);
    float3 b=normalize((dpdy*duvdx.x-dpdx*duvdy.x)*orientation);
    float2 shift=float2(dot(view,t),dot(view,b))*
        s.parameters.yz/max(.12,facing);
    float steps=ceil(lerp(6.,14.,1.-facing));
    float2 delta=shift/steps;
    Texture2D<float4> orm=ResourceDescriptorHeap[NonUniformResourceIndex(s.metalRough)];
    SamplerState sampler=SamplerDescriptorHeap[NonUniformResourceIndex((uint)s.mapping[2].rotationSet.w)];
    float2 current=uv;
    float depth=0,stepDepth=1./steps;
    [loop]for(int index=0;index<14;index++){
        float height=orm.SampleGrad(sampler,MaterialUV(s,2,current,current),duvdx,duvdy).a;
        if(index>=int(steps)||depth>=1.-height)break;
        current-=delta;
        depth+=stepDepth;
    }
    return current;
}
float UrbanMacro(float3 p){
    return .62*sin(dot(p,float3(0.00387966667f,0.00127033333f,0.00295266667f)))*
               sin(dot(p,float3(-0.001648f,0.00312433334f,0.00209433334f)))+
           .38*sin(dot(p,float3(0.00995666668f,0.00260933334f,-0.00755333334f)));
}
struct ColorOut{float4 direct:SV_Target0;float4 reflection:SV_Target1;};
#if OASIS_SHUTTLE_CRT
#include "shuttle_crt.hlsli"
#include "gt94_map.hlsli"
[earlydepthstencil]
ColorOut PixelMain(Out i){
    StructuredBuffer<Surface> materials=ResourceDescriptorHeap[Materials];
    ColorOut screen;
    if(solarCacheInfo.w==5u){screen.direct=float4(.5f,.5f,.5f,1.f);screen.reflection=0.f;return screen;}
    [branch]if(i.crt==0x47543940u||i.crt==0x47543948u)
        screen.direct=float4(Gt94Map(float2(i.uv.x,1.f-i.uv.y),i.crt==0x47543948u),1.f);
    else screen.direct=float4(ShuttleCrt(materials[i.material],i.uv,i.uv1,i.crt),1.f);
    screen.reflection=0.f;
    return screen;
}
#else
float3 MappedSurfaceNormal(Surface s,float3 n,float3 world,float2 uv0,float2 uv1){
    float2 xy=(SampleMaterial(s.normal,s,1,uv0,uv1).xy*2-1)*s.parameters.x;
    float3 dp1=ddx(world),dp2=ddy(world);
    float2 uv=MaterialUV(s,1,uv0,uv1),duv1=ddx(uv),duv2=ddy(uv);
    float determinant=duv1.x*duv2.y-duv1.y*duv2.x;
    if(abs(determinant)<=.0000001f)return n;
    float direction=determinant<0?-1:1;
    float3 tangent=(dp1*duv2.y-dp2*duv1.y)*direction;
    float3 bitangent=(dp2*duv1.x-dp1*duv2.x)*direction;
    if(dot(tangent,tangent)<1.e-20f||dot(bitangent,bitangent)<1.e-20f)return n;
    tangent=normalize(tangent);bitangent=normalize(bitangent);
    return normalize(tangent*xy.x+bitangent*xy.y+n*sqrt(saturate(1-dot(xy,xy))));
}
#include "reflection_hit.hlsli"

// LEAN III-D.1: classify interior-floor reflection context with the existing camera-only
// building envelopes. Both eyes must be outside every expanded envelope.
// Missing or empty bounds, a boundary, or an interior eye retain full detail.
bool InteriorFloorCameraCertainlyOutside(){
    const uint descriptor=DomainResource(ResourceDomainVisibility,VisibilityBuildingBoxes);
    if(descriptor==0xffffffffu||ViewCount==0u||ViewCount>MaxViews)return false;
    StructuredBuffer<BuildingOcclusionBox> boxes=ResourceDescriptorHeap[descriptor];
    uint count,stride;boxes.GetDimensions(count,stride);
    if(count==0u)return false;
    const float margin=.5f; // Native scene coordinates are metres.
    [loop]for(uint b=0u;b<count;++b){
        const BuildingOcclusionBox box=boxes[b];
        [loop]for(uint view=0u;view<ViewCount;++view){
            const float3 p=eye[view].xyz;
            if(all(p>=box.lo.xyz-margin)&&all(p<=box.hi.xyz+margin))return false;
        }
    }
    return true;
}
// Surface-local canopy cycle: four impacts, a dark blade and a wet bubble wake.
void ApplyShuttleCanopyRain(Out i,inout float3 rgb,inout float alpha){
    [branch]if(i.receiver<0x50032000u||i.receiver>=0x50032100u)return;
    // One bounded world-space film shared by both eyes; no particle draws or additional lights.
    const uint dropCount=min(24u,uint(max(0.f,shuttleRainCycle.y)));
    [branch]if(dropCount>0u){
        float wetFilm=0.f,glint=0.f;
        [loop]for(uint d=0u;d<dropCount;++d){
            const float4 drop=shuttleCondensation[d],tail=shuttleCondensationTail[d];
            const float3 trail=tail.xyz-drop.xyz,q=i.world-drop.xyz;
            const float r=max(tail.w,1.e-5f);
            const float t=saturate(dot(q,trail)/max(1.e-10f,dot(trail,trail)));
            const float dist=length(q),trailDist=length(q-trail*t);
            const float body=1.f-smoothstep(.45f*r,r,dist);
            const float rim=1.f-smoothstep(.16f*r,.34f*r,abs(dist-.68f*r));
            const float streak=(1.f-smoothstep(.12f*r,.42f*r,trailDist))*(1.f-t)*.44f;
            wetFilm=max(wetFilm,drop.w*max(body,streak));
            glint=max(glint,drop.w*rim);
        }
        const float illumination=.14f+.86f*saturate(nativeSky.w+shuttleLamp[0].w+shuttleLamp[1].w);
        rgb=lerp(rgb,rgb*float3(.67f,.82f,.88f)+float3(.06f,.10f,.13f)*illumination,wetFilm*.5f);
        rgb+=float3(.48f,.75f,.90f)*glint*illumination*.35f;
        alpha=max(alpha,wetFilm*.26f+glint*.15f);
    }
    [branch]if(weatherParams.z<=0.f)return;
    const float2 uv=i.uv;
    const float phase=shuttleRainCycle.x;
    const float sweep=saturate(phase-4.f);
    const float bladeX=lerp(-.035f,1.035f,phase<5.f?sweep:saturate(6.f-phase));
    // Actual canopy drop events now drive the four-impact wiper trigger.
    const float2 q=uv*float2(160.f,90.f);
    const float2 cell=floor(q);
    const float seed=frac(sin(dot(cell,float2(12.9898f,78.233f)))*43758.5453f);
    const float ring=1.f-smoothstep(.025f,.075f,abs(length(frac(q)-.5f)-(.12f+.15f*seed)));
    const float bubbleAge=phase-4.f-saturate((uv.x+.035f)/1.07f);
    const float bubbles=step(0.f,bubbleAge)*(1.f-smoothstep(0.f,1.8f,bubbleAge))*step(.72f,seed)*ring;
    const float light=.35f+.65f*saturate(nativeSky.w+shuttleLamp[0].w+shuttleLamp[1].w);
    const float water=saturate(.35f*bubbles);
    rgb+=float3(.65f,.82f,1.f)*water*light;
    alpha=max(alpha,.38f*water);
    const float blade=step(4.f,phase)*(1.f-step(6.f,phase))*(1.f-smoothstep(.006f,.011f,abs(uv.x-bladeX)))*smoothstep(.02f,.05f,uv.y)*(1.f-smoothstep(.95f,.98f,uv.y));
    rgb=lerp(rgb,float3(.025f,.028f,.030f)*light,blade);
    alpha=max(alpha,.94f*blade);
}
// PATCH-026, cylindrical projection in mm. A rounded, sheared block fits
// each of the five rows. Only the closest row and one period are evaluated.
float FourTraxDepression(float2 localUV,float footprint){
    const float band=round(-localUV.x);
    if(band>512.f){
        const float family=floor((band-256.f)/256.f);
        const float tag=band-256.f*(1.f+family);
        const bool rear=tag>64.f;
        const float inset=(tag-(rear?64.f:0.f))*.25f;
        const float lateral=abs(localUV.y-round(localUV.y))*1000.f;
        // The rear bus contact spans both casings, with a clear centre gap.
        const bool coach=family==3.f,bike=family==1.f;
        const float x=coach&&rear?abs(lateral-140.f):lateral;
        const float halfWidth=coach?(rear?116.f:131.f):bike?(rear?65.f:55.f):87.5f;
        const float pitch=coach?61.f:bike?82.f:32.f;
        const float phase=(localUV.x+band)*1000.f/pitch+x*(bike?.009f:.005f);
        const float aa=1.f+footprint*450.f;
        const float notch=abs(phase-round(phase))*pitch;
        const float channels=abs(frac(x/(coach?48.f:32.f))-.5f)*(coach?48.f:32.f);
        const float shoulder=1.f-smoothstep(halfWidth-aa,halfWidth+aa,x);
        const float bars=smoothstep(-aa,aa,notch-(bike?11.f:coach?4.f:2.f));
        const float ribs=smoothstep(-aa,aa,channels-(bike?4.f:2.5f));
        return .001f*shoulder*inset*bars*ribs;
    }
    // Municipal R4 bars. Match the two staggered sweeps of the GLB tyre,
    // including the overlapping tips and the falloff at the shoulder.
    if(band>384.f){
        const bool large=band>448.f;
        const float width=large?497.f:320.f;
        const float repeatLength=large?199.9195f:166.5044f;
        const float lateral=(localUV.y-round(localUV.y))*1000.f;
        const float rolling=(localUV.x+band)*1000.f/repeatLength;
        const float inset=(band-(large?448.f:384.f))*.25f;
        const float aa=2.5f+footprint*500.f;
        float relief=0.f;
        [unroll]for(int i=0;i<2;++i){
            const float s=i?1.f:-1.f;
            const float u=(.46f-s*lateral/width)/.51f;
            const float phase=rolling-.24f*s-.56f*saturate(u);
            const float endDistance=max(-u,u-1.f)*.51f*width;
            const float barDistance=(abs(phase-round(phase))-.186f)*repeatLength;
            const float shoulder=1.f-saturate(u);
            const float press=max(0.f,inset-17.f*shoulder*shoulder*shoulder);
            relief=max(relief,press*(1.f-smoothstep(-aa,aa,max(barDistance,endDistance))));
        }
        return relief*.001f;
    }
    const bool rear=band>320.f;
    const float depth=(band-(rear?320.f:256.f))*.25f;
    const float side=(localUV.y-round(localUV.y))*1000.f;
    const float arc=(localUV.x+band)*1000.f;
    const float spacing=rear?43.44f:38.61f;
    const float pitch=rear?76.6046f:61.1773f;
    const float row=clamp(round(side/spacing),-2.f,2.f);
    const bool outer=abs(row)>1.5f;
    const bool middle=abs(row)<.5f;
    const float across=side-row*spacing;
    const float offset=rear?(middle?-37.76f:(row<0.f?(outer?-30.45f:4.17f):(outer?36.53f:-5.46f))):
        (middle?0.f:(row<0.f?(outer?5.92f:-27.74f):(outer?-1.82f:25.69f)));
    const float shear=middle?-.18f:-sign(row)*(rear?1.0f:.44f);
    const float u=arc-offset-shear*across;
    const float along=u-pitch*round(u/pitch);
    const float2 extent=rear?float2(middle?17.f:15.6f,outer?16.5f:23.4f):
                              float2(middle?15.f:13.9f,outer?12.7f:14.3f);
    const float2 q=abs(float2(across,along))-extent+5.f;
    const float dist=length(max(q,0.f))+min(max(q.x,q.y),0.f)-5.f;
    const float pressed=max(depth-(outer?6.f:0.f),0.f);
    const float edge=3.f+footprint*500.f;
    return pressed*(1.f-smoothstep(-edge,edge,dist))*.001f;
}
void ShadeFourTrax(float2 localUV,float3 fromEye,float footprint,inout float3 base,inout float3 n){
    const float d=FourTraxDepression(localUV,footprint);
    const float fade=1.f-smoothstep(.003f,.018f,footprint);
    // Surface gradient of negative height. Normal perturbation is local to
    // the hit, with no change to silhouettes, support, or shadow geometry.
    const float3 r1=cross(ddy(fromEye),n),r2=cross(n,ddx(fromEye));
    const float det=dot(ddx(fromEye),r1);
    const float3 grad=ddx(d)*r1+ddy(d)*r2;
    const float scale=sign(det)/max(abs(det),1.e-12f);
    n=normalize(n+grad*(scale*.45f*fade));
    base*=1.f-.23f*saturate(d*75.f)*fade;
}

// The prepass writes depth. Color passes only read it, including alpha-masked surfaces.
[earlydepthstencil]
ColorOut PixelMain(Out i,bool front:SV_IsFrontFace){
    
    StructuredBuffer<Surface> materials=ResourceDescriptorHeap[Materials];Surface s=materials[i.material];float3 base=s.colorRoughness.rgb,emission=s.emissionMetallic.rgb;float roughness=s.colorRoughness.a,metal=s.emissionMetallic.a,alpha=s.opacity.x;float3 n=normalize(i.normal);if(s.extra.z&&!front)n=-n;
    const bool localRig=SolarRig(i.receiver)&&eyeLow[i.view].w!=0.f;
    const float3 fromEye=localRig?i.world:(eyeLow[i.view].w!=0.f?
        EyeVector(i.position.xy/float2(Width,Height),i.position.z,i.view):i.world-eye[i.view].xyz);
    if(localRig)i.world=eye[i.view].xyz+(eyeLow[i.view].xyz+fromEye);
    float3 v=normalize(-fromEye);
    const uint prism=solarCacheInfo.w;
    // Thin instrument and vehicle glazing. The bulb and bowl are real
    // opaque geometry behind this pass. No secondary sun/reflection rays.
    [branch]if(s.extra.w==21u&&prism==0u){
        const float edge=1.f-saturate(abs(dot(n,v)));
        const float fresnel=.041f+.959f*edge*edge*edge*edge*edge;
        const float3 reflected=reflect(-v,n);
        const float sky=smoothstep(-.32f,.54f,SkyVertical(reflected));
        float3 env=lerp(float3(.097f,.069f,.046f),float3(.38f,.55f,.73f),sky)*SkyAmbient();
        const float sun=saturate(dot(reflected,SolarDirection(i.world)));
        if(HasGlobalSun)env+=globalSun.colorPower.rgb*(1.7f*pow(sun,128.f)*SkyAmbient());
        const float opacity=alpha+(1.f-alpha)*fresnel;
        ColorOut cover;
        cover.direct=float4((env*fresnel+base*(opacity-fresnel)*SkyAmbient())/max(opacity,.001f),opacity);
        cover.reflection=float4(0,0,0,opacity);
        return cover;
    }
    // The particle material is already unlit and untextured. Preserve its
    // exact existing color/alpha/reflection output without derivatives,
    // material optics, light-list traversal or PBR work.
    [branch]if(WeatherParticleId(i.receiver)&&prism==0u){
        if(i.receiver>=0x53000004u){
            alpha*=weatherParams.y*saturate(1.f-abs(i.uv.y)*.85f);
            base*=max(.04f,SkyAmbient());
        }
        ColorOut weather;weather.direct=float4(base+emission,saturate(alpha));
        weather.reflection=float4(0.f,0.f,0.f,saturate(alpha));return weather;
    }
    [branch]if(prism==5u){
        if(s.extra.y==1u){
            clip(CameraCoverageAlpha(s,i.uv,i.uv1)-s.opacity.y);
        }
        ColorOut minimal;minimal.direct=float4(.5f,.5f,.5f,s.extra.y==2u?saturate(alpha):1.f);
        minimal.reflection=0.f;return minimal;
    }
    // Derivatives before divergent material/ray branches, in the actual per-eye render space.
    const float3 groundDx=ddx(fromEye),groundDy=ddy(fromEye);
    const float2 worldDerivatives=float2(length(groundDx),length(groundDy));
    const float pixelWidth=max(worldDerivatives.x,worldDerivatives.y);
    [branch]if(s.extra.w==16u){
        // UV gradients recover the moving fragment's tangent frame. Both
        // virtual layers follow the same world-space depth in stereo.
        const float3 px=ddx(fromEye),py=ddy(fromEye);
        const float2 ux=ddx(i.uv),uy=ddy(i.uv);
        const float det=dot(px,cross(py,n));
        float2 parallax=0.f;
        if(abs(det)>1.e-12f){
            const float3 gu=(cross(py,n)*ux.x+cross(n,px)*uy.x)/det;
            const float3 gv=(cross(py,n)*ux.y+cross(n,px)*uy.y)/det;
            parallax=clamp(float2(dot(v,gu),dot(v,gv))*.009f/max(.22f,abs(dot(n,v))),-.018f,.018f);
        }
        const float detail=1.f-saturate(max(length(ux),length(uy))/.004f);
        ColorOut core;core.direct=float4(MatrixCoreColor(i.uv,parallax,timing.z,detail),1.f);
        core.reflection=0.f;return core;
    }
    // Hydro map is immutable and shared by both eyes; no camera-relative biome.
    const bool earthSoil=s.extra.w==19u;
    // Only dry, detailed triangles can carry a tread contact. Restore
    // their authored coast and biome before evaluating the normal ground path.
    const float2 printUV=i.uv1;
    const bool printed=earthSoil&&printUV.y>.5f&&printUV.x< -256.5f&&printUV.x> -1279.5f;
    if(printed)i.uv1=float2(-100.f,round(printUV.y));
    // Only suppress the static hydrographic interface inside the live
    // control volume. There is always a real, depth-writing bed below it.
    float riverMud=-1.f;
    const bool riverSheet=earthSoil&&i.uv1.y>17.125f&&i.uv1.y<17.375f;
    [branch]if(earthSoil&&!riverSheet&&riverBounds.w>0.f){
        const float3 p=riverEye[i.view].xyz+RiverVector(fromEye);
        const bool approach=abs(p.x)<3.f&&p.z<=-riverAxes[2].w&&p.z> -7.25f;
        if(((abs(p.x)<riverAxes[0].w&&abs(p.z)<riverAxes[2].w)||approach)&&abs(p.y)<16.f){
            i.uv1.x=-100.f;
            if(round(i.uv1.y)==17.f)i.uv1.y=21.f;
            if(abs(p.z)<riverBounds.z+(riverAxes[0].w>8.f?2.8f:.45f)&&round(i.uv1.y)!=19.f&&round(i.uv1.y)!=20.f&&round(i.uv1.y)!=22.f){
                i.uv1.y=21.f;
                riverMud=float(RiverCode(int2(RiverGrid(p.xz)))>>28)/15.f;
            }
        }
    }
    const bool barren=earthSoil&&EarthBarren(i.uv1.y);
    const bool hydro=s.extra.w==17u||earthSoil;
    float2 hydroSample=0.f;
    float soilRoughness=.97f;
    const bool clayBed=earthSoil&&(EarthPaint(i.uv1.y)>>24)==Earth_BoueFatale;
    if(hydro){
        // Exterior soil carries signed coast in metres. Do not stretch
        // the campus texture's outermost texels across the planet.
        if(earthSoil||i.uv1.y>.5f){
            float coast=i.uv1.x;
            float wet=saturate(.5f+coast/max(fwidth(coast),.001f));
            // In the marine composite these triangles carry the submerged bed.
            // Freshwater still uses the regular water pass.
            if(earthSoil&&riverBounds.w<0.f&&coast>=100.f&&round(i.uv1.y)!=17.f)wet=0.f;
            hydroSample=float2(wet,wet*(OceanDepth(coast)/12.f));
        }else if(s.emissive!=0xffffffffu){
            hydroSample=SampleMaterial(s.emissive,s,3,i.uv,i.uv1).rg;
        }
        // Dry land uses the recipe carried by this triangle.
        s.extra.w=14u;s.emissive=0xffffffffu;s.opticalPolicy.x=0.f;
    }
    const float solarFootprint=max(worldDerivatives.x,worldDerivatives.y);
    const float diffuseTransmission=s.extra.z!=0u?saturate(s.opticalLayers.w):0.f;
    const float3 solarNormal=diffuseTransmission>0.f&&HasGlobalSun&&dot(n,SolarDirection(i.world))<0.f?-n:n;
    const float pixelAngle=max(length(ddx(v)),length(ddy(v)));
    if(s.extra.w==20u)emission*=forestGreen.z;
    float2 surfaceUV=i.uv;
    float occlusion=1.f;
    // PRISM E: retain alpha coverage and normal lighting, skip material detail.
    [branch]if(prism==4u){
        if(s.extra.y==1u){
            clip(CameraCoverageAlpha(s,i.uv,i.uv1)-s.opacity.y);
        }
        if(s.extra.y!=2u)alpha=1.f;
        roughness=max(s.opticalPolicy.z,roughness);
        metal=min(s.opticalPolicy.w,saturate(metal+s.metallicBias));
    }else{
    if(s.extra.w==8u){
        const float t=timing.z;
        const float2 uv=i.uv;
        const float a=sin(uv.y*71.f-3.1f*t+uv.x*4.7f);
        const float b=sin(uv.y*29.f-1.8f*t-uv.x*12.f);
        const float detail=1.f-saturate(max(fwidth(uv.x)*5.f,fwidth(uv.y)*35.f));
        const float shore=1.f-smoothstep(.018f,.16f,min(uv.x,1.f-uv.x));
        const float3 rippled=normalize(n+float3(a,.0f,b)*.16f*detail);
        const float angle=1.f-saturate(abs(dot(rippled,v)));
        const float sheen=.07f+.32f*angle*angle;
        const float3 sulfur=lerp(float3(.29f,.148f,.009f),float3(.96f,.70f,.038f),
            saturate(.56f+(.15f*a+.12f*b)*detail-.17f*shore));
        const float3 foam=float3(.86f,.74f,.29f)*shore*smoothstep(.48f,.92f,a*.5f+b*.34f)*detail;
        ColorOut river;
        river.direct=float4(sulfur*(.92f-sheen)+float3(.32f,.38f,.42f)*sheen+foam,1.f);
        river.reflection=0.f;
        return river;
    }
    // MG2 workstation CRT-era ambient screensaver. Original procedural
    // visual, exclusively on monitor screen material (not the plastic bezel).
    if(s.extra.w==10u){
        const float2 uv=saturate(i.uv);
        const float t=timing.z;
        const float2 centered=uv*2.f-1.f;
        const float angle=t*.19f;
        const float2 axis=float2(cos(angle),sin(angle));
        const float2 rotated=float2(dot(centered,axis),
            dot(centered,float2(-axis.y,axis.x)));
        const float2 boundary=abs(rotated)-float2(.39f,.27f);
        const float outline=min(abs(boundary.x),abs(boundary.y));
        const float other=max(boundary.x,boundary.y);
        const float frame=(1.f-smoothstep(.005f,.029f,outline))*
            (1.f-smoothstep(-.02f,.06f,other));
        const float horizontal=saturate(1.f-abs(centered.y*.53f-
            sin(centered.x*7.f+t*.43f)*.11f)*28.f)*.14f;
        const float stars=pow(saturate(sin(uv.x*132.7f+uv.y*237.1f)*
            sin(uv.y*193.3f-uv.x*113.5f)),46.f);
        const float scan=.92f+.08f*sin(uv.y*630.f);
        const float3 night=float3(.014f,.022f,.042f);
        const float3 neon=float3(.09f,.64f,.56f)*frame+
                          float3(.10f,.18f,.65f)*horizontal+
                          stars*float3(.12f,.29f,.34f);
        ColorOut monitor;
        monitor.direct=float4((night+neon)*scan,1.f);
        monitor.reflection=0.f;
        return monitor;
    }

    // Rackmount status lights blink at independent, stable pseudo-random
    // phases based on physical LED location, without per-LED CPU updates.
    if(s.extra.w==11u){
        const float3 grid=floor(i.world*0.274666667f);
        const float phase=frac(sin(dot(grid,float3(12.9898,78.233,37.719)))*43758.5453);
        const float frequency=1.1+phase*3.7;
        const float beat=frac(timing.z*frequency+phase);
        const float luminance=beat<.19f?.12f:beat<.37f?2.5f:.65f;
        ColorOut led;
        led.direct=float4(s.colorRoughness.xyz*luminance,1.f);
        led.reflection=0.f;
        return led;
    }
#if OASIS_MATERIAL_MASK < 0
    if(s.extra.w==5u){
        const float fresnel=.04f+.96f*pow(1.f-saturate(abs(dot(n,v))),5.f);
        const float3 mirror=reflect(-v,n);
        const float spread=.25f+.75f*saturate(AuthorRoughness(s,roughness,i.uv,false));
        const float sky=smoothstep(-spread,spread,mirror.y);
        const float3 tint=AuthorColor(s,base);
        const float3 environment=lerp(float3(.047f,.079f,.087f),float3(.19f,.28f,.36f),sky)*SkyAmbient();
        const float opacity=saturate(fresnel+alpha*(1.f-fresnel)*.55f);
        ColorOut pane;
        const float4 glass=float4((environment*fresnel+tint*(opacity-fresnel)*SkyAmbient())/max(opacity,.001f),opacity);
        // Genuine transparent PBR glazing: the geometry rasterized behind
        // the pane supplies the interior. Neither streaming nor distance
        // may substitute a painted room, silhouette or opaque proxy.
        pane.direct=glass;
        ApplyShuttleCanopyRain(i,pane.direct.rgb,pane.direct.a);
        pane.reflection=float4(0,0,0,pane.direct.a);
        return pane;
    }
    if(s.extra.w==3u||s.extra.w==4u){
        const bool crtGlass=s.extra.w==4u;
        if(s.normal!=0xffffffffu)n=MappedSurfaceNormal(s,n,fromEye,i.uv,i.uv1);
        const float sharpness=exp2(-2.f*(AuthorRoughness(s,roughness,i.uv,false)-roughness));
        float4 glassTexture=1.f;
        if(s.albedo!=0xffffffffu)glassTexture=SampleMaterial(s.albedo,s,0,i.uv,i.uv1);
        if(s.emissive!=0xffffffffu)emission*=SampleMaterial(s.emissive,s,3,i.uv,i.uv1).rgb;
        const float facing=saturate(abs(dot(n,v)));
        const float edge=pow(1.f-facing,5.f);
        const float3 reflected=reflect(-v,n);
        const float sky=smoothstep(-.40f,.70f,reflected.y);
        const float3 sun=normalize(solarSun.xyz-i.world+float3(.0001f,.0002f,0.f));
        const float sunGlint=pow(saturate(dot(reflected,sun)),27.f*sharpness)*(nativeSky.z>0.f&&solarSun.w<=0.f?0.f:SkyAmbient());
        const float panelGlint=pow(saturate(dot(reflected,normalize(float3(-.19f,.87f,.46f)))),13.f*sharpness);
        const float horizon=1.f-smoothstep(.03f,.52f,abs(reflected.y-.09f));
        const float3 cool=float3(.15f,.24f,.34f)*(.32f+.68f*sky);
        const float3 amber=float3(.42f,.24f,.085f);
        const float3 sheen=crtGlass?cool*.54f*SkyAmbient()+amber*panelGlint*.50f:
            (cool+float3(.14f,.18f,.23f)*horizon)*SkyAmbient()+amber*sunGlint;
        ColorOut glass;
        glass.direct=float4(AuthorColor(s,sheen*glassTexture.rgb)*(.40f+.60f*edge)*(1.f+.4f*s.metallicBias)+emission,
            saturate(glassTexture.a*s.opacity.w*(crtGlass?.073f+.36f*edge+.12f*panelGlint:.085f+.53f*edge+.18f*sunGlint)));
        if(!crtGlass)ApplyShuttleCanopyRain(i,glass.direct.rgb,glass.direct.a);
        glass.reflection=float4(0,0,0,glass.direct.a);
        return glass;
    }
#endif

    if(s.extra.w==6u){
        ColorOut fitting;
        fitting.direct=float4(base*.12f*SkyAmbient()+emission,1.f);
        fitting.reflection=0;
        return fitting;
    }

    if(s.extra.w==2u&&s.extra.y==2u&&s.colorRoughness.w<.12)
        surfaceUV+=float2(-.031,.012)*timing.z;
#if OASIS_MATERIAL_MASK < 0 || (OASIS_MATERIAL_MASK & 4)
    [branch]if(s.extra.w==21u){
        // A single chart per pole, phase locked to the 40.2336 m stations.
        float phase=frac(dot(floor(i.world.xz/40.2336),float2(.381966,.618034)));
        surfaceUV.x+=phase;
        base*=lerp(float3(.71,.60,.50),float3(1.11,1.09,1.06),phase);
        surfaceUV=PoleSpomUV(s,surfaceUV,i.world,n,v);
    }else surfaceUV=UrbanHeightUV(s,surfaceUV,i.world,n,v);
#endif
#if OASIS_MATERIAL_MASK < 0
    if(!barren&&s.albedo!=0xffffffff){float4 color=SampleMaterial(s.albedo,s,0,surfaceUV,i.uv1);base*=color.rgb;alpha*=color.a;}
#elif (OASIS_MATERIAL_MASK & 1)
    if(!barren){float4 color=SampleMaterial(s.albedo,s,0,surfaceUV,i.uv1);base*=color.rgb;alpha*=color.a;}
#endif
    base=ApplyForestTint(AuthorColor(s,base),i.forestTint);
    if(barren)base=EarthBarrenColor(i.uv1.y,i.uv,soilRoughness);
    else if(earthSoil)base=EarthSoilColor(base,i.uv1.y,pixelWidth);
    // The visible native page and a freshly admitted edited leaf sample
    // the same root history. Keep the soil's grain and actual hoof relief.
    float churn=0.f;
    [branch]if(earthSoil&&prairieAlong.w>0.f&&(round(i.uv1.y)==42.f||round(i.uv1.y)==21.f)){
        const float4 origin=prairieEye[i.view];
        const float2 q=origin.xy+origin.z*float2(dot(fromEye,prairieAlong.xyz),dot(fromEye,prairieAcross.xyz));
        const PrairieState history=PrairieAt(q.x,q.y,prairieAcross.w,prairieAlong.w);
        churn=history.bare;
        if(round(i.uv1.y)==21.f&&history.folded>0.f)churn=max(churn,history.folded);
        const float wet=1.f-PrairieDry(q.x,q.y);
        const float3 mud=EarthTint(EarthPaint(26.f))*lerp(.85f,.46f,wet);
        const float grain=clamp(dot(base,float3(.299f,.587f,.114f))*3.f,.63f,1.22f);
        base=lerp(base*(1.f-.26f*history.folded),mud*grain,churn);
        churn*=wet;
    }
    if(earthSoil&&pixelWidth<.20f){
        // World-locked, filtered grain. No geometric displacement, extra
        // texture allocations or high-frequency specular sparkles.
        const float3 phase=(frac(eye[i.view].xyz/256.f)*256.f)+eyeLow[i.view].xyz+fromEye;
        const float3 axis=abs(radialAir.xyz);
        const float2 p=axis.y>=axis.x&&axis.y>=axis.z?phase.xz:axis.x>=axis.z?phase.yz:phase.xy;
        const float footprint=max(worldDerivatives.x,worldDerivatives.y);
        const bool snow=(EarthPaint(i.uv1.y)>>24)==Earth_Neige;
        const float med=EarthPeriodicPigment(p*4.f,1023);
        const float fine=EarthPeriodicPigment(p*32.f,8191);
        const float mediumWeight=1.f-smoothstep(.035f,.20f,footprint);
        const float fineWeight=1.f-smoothstep(.008f,.028f,footprint);
        if(clayBed&&hydroSample.x<=.001f){
            const float clods=(med-.5f)*mediumWeight;
            const float grain=(fine-.5f)*fineWeight;
            base*=1.f+.46f*clods+.26f*grain;
            soilRoughness=clamp(soilRoughness+.20f*clods+.12f*grain,.48f,.84f);
            // Filter the two existing scales by footprint. Perturb shading
            // only, leaving the solar receiver on the geometric surface.
            float3 tangentNoise=float3(clods,grain,grain-clods);
            n=normalize(n+.19f*(tangentNoise-n*dot(tangentNoise,n)));
        }
        base*=1.f+(med-.5f)*mediumWeight*(snow?.10f:.19f)+(fine-.5f)*fineWeight*(snow?.07f:.12f);
    }
    if(s.extra.y==1u){
        // POM modifies material appearance, not the depth silhouette.
        // Ordinary foliage and other cutouts reuse the existing albedo sample.
        if(s.extra.w==2u&&s.parameters.y>0.f&&s.metalRough!=0xffffffffu)
            alpha=CameraCoverageAlpha(s,i.uv,i.uv1);
        clip(alpha-s.opacity.y);
    }
    if(s.extra.y!=2u)alpha=1.f;
#if OASIS_MATERIAL_MASK < 0
    if(!barren&&s.normal!=0xffffffff)n=MappedSurfaceNormal(s,n,fromEye,surfaceUV,i.uv1);
#elif (OASIS_MATERIAL_MASK & 2)
    if(!barren)n=MappedSurfaceNormal(s,n,fromEye,surfaceUV,i.uv1);
#endif
    if(!barren&&s.procedural.y>0){
        float3 q=(localRig?float3(i.uv,i.uv1.x):i.world)*s.procedural.y*6.2831853;float footprint=max(length(ddx(q)),length(ddy(q)));float filtered=exp(-footprint*footprint*.08);
        float3 gradient=float3(cos(q.x)*sin(q.z*.79),cos(q.y*.83)*sin(q.x*.71),cos(q.z*.79)*sin(q.y*.83));
        n=normalize(n+(gradient-n*dot(gradient,n))*s.procedural.x*filtered);
        base*=1+.035*filtered*sin(q.x)*sin(q.y*.83)*sin(q.z*.79);


        float edge=min(min(i.uv.x,1-i.uv.x),min(i.uv.y,1-i.uv.y));float aa=max(fwidth(edge),.0001);
        float seam=1-smoothstep(s.procedural.z-aa,s.procedural.z+aa,edge);base*=1-seam*s.procedural.w;
        roughness=clamp(roughness+seam*.08,.04,1);
    }
    float surfaceAo=1.;
#if OASIS_MATERIAL_MASK < 0
    if(!barren&&s.metalRough!=0xffffffff){
#elif (OASIS_MATERIAL_MASK & 4)
    if(!barren){
#endif
#if OASIS_MATERIAL_MASK < 0 || (OASIS_MATERIAL_MASK & 4)
        float4 sample=SampleMaterial(s.metalRough,s,2,surfaceUV,i.uv1);
        roughness*=sample.g;metal*=sample.b;
        if(s.extra.w==2)surfaceAo=lerp(1.,sample.r,.82);
    }
#endif
    if(!barren&&s.parameters.w>0){
        float variation=UrbanMacro(localRig?float3(i.uv,i.uv1.x):i.world)*s.parameters.w;
        base*=1.+variation;
        roughness=saturate(roughness*(1.-variation*.45));
    }
#if OASIS_MATERIAL_MASK < 0
    if(s.emissive!=0xffffffff)emission*=SampleMaterial(s.emissive,s,3,i.uv,i.uv1).rgb;
#elif (OASIS_MATERIAL_MASK & 8)
    if(!hydro)emission*=SampleMaterial(s.emissive,s,3,i.uv,i.uv1).rgb;
#endif
    roughness=max(s.opticalPolicy.z,AuthorRoughness(s,roughness,surfaceUV,false));
    [branch]if(s.extra.w==20u){
        // Rest metres, attached to the pressed sheet even when it moves.
        const float height=i.uv1.x;
        const float2 panel=i.uv+float2(.57f,-.83f)*height;
        const float mottle=EarthPigment(panel*6.5f);
        const float grain=(EarthPigment(panel*72.f)-.5f)*(1.f-smoothstep(.003f,.016f,pixelWidth));
        const float dirt=1.f-smoothstep(.47f,1.11f,height+.16f*(mottle-.5f)+.06f*grain);
        base*=lerp(1.f.xxx,float3(.67f,.54f,.40f),dirt*(.42f+.42f*mottle));
        roughness=clamp(roughness+.18f*dirt+.045f*grain+.055f*(mottle-.5f),.22f,.68f);
    }
    // Morning moisture changes the existing material response.
    [branch]if(forestAtmosphere.y>0.f&&(s.extra.w==12u||s.extra.w==13u||s.extra.w==14u||s.extra.w==15u)){
        const float3 p=i.world;
        const float patch=.65f+.35f*sin(p.x*1.17f+p.z*.83f)*sin(p.z*1.43f-p.x*.37f);
        const float wet=forestAtmosphere.y*patch;
        base*=1.f-wet*(s.extra.w==12u?.12f:.30f);
        roughness=lerp(roughness,s.extra.w==12u?.26f:.43f,wet);
        s.opticalPolicy.y=lerp(s.opticalPolicy.y,.04f,wet);
    }
    [branch]if(printed&&soilRoughness>.5f&&pixelWidth<.018f)ShadeFourTrax(printUV,fromEye,pixelWidth,base,n);
    // PBR plaster must not reflect like varnished metal even when a scanned
    // roughness map contains local dark texels.
    if(s.extra.w==9u)roughness=max(roughness,.82f);
    if(s.extra.w==14u)roughness=max(roughness,.80f);
    if(riverMud>=0.f){
        base*=lerp(float3(1.24f,1.14f,.99f),float3(.35f,.33f,.29f),riverMud);
        roughness=lerp(.91f,.28f,riverMud);
    }
    [branch]if(hydro&&hydroSample.x>.001f){
        const float wet=saturate(hydroSample.x);
        const float opticalDepth=round(i.uv1.y)==67.f?.025f:round(i.uv1.y)==66.f?.72f:i.uv1.x>100.f?i.uv1.x-100.f:
            i.uv1.x>=0.f&&i.uv1.x<=40.f?i.uv1.x*.28f:EarthFilmDepth();
        const float depth=earthSoil?opticalDepth:12.f*hydroSample.y/wet;
        // Water surface normals in world metres, with phase/footprint shared
        // between both eyes. Keep long-wave structure and filter tiny ripples.
        const float2 p=i.uv*2.1f;
        const float t=timing.z;
        const float f0=exp(-pixelWidth*pixelWidth*.05f);
        const float f1=exp(-pixelWidth*pixelWidth*2.f);
        const float f2=exp(-pixelWidth*pixelWidth*45.f);
        float2 slope=.025f*f0*float2(.89f,.45f)*cos(dot(p,float2(.58f,.29f))-t*.72f);
        slope+=.035f*f1*float2(-.32f,.95f)*cos(dot(p,float2(-1.8f,5.4f))-t*1.9f);
        slope+=.026f*f2*float2(.71f,-.71f)*cos(dot(p,float2(20.f,-20.f))-t*4.2f);
        slope+=.018f*f2*float2(.94f,.34f)*cos(dot(p,float2(36.f,13.f))+t*5.1f);
        const float3 up=normalize(i.normal);
        float3 ripple=float3(slope.x,0.f,slope.y);
        if(i.uv1.y>.5f){
            // Rotate the slope from campus up to the local radial normal.
            float signY=up.y>-.999999f?1.f:-1.f;
            float k=dot(up.xz,slope)/(1.f+signY*up.y);
            ripple-=float3(up.x,up.y+signY,up.z)*k;
        }
        // The same water BRDF on both sides of each mouth. Current streaks
        // travel downstream in surveyed metres and fade on a ponded reach.
        float froth=0.f;
        [branch]if(riverSheet&&riverBounds.w>0.f){
            const float3 q=riverEye[i.view].xyz+RiverVector(fromEye);
            const float pitch=dot(up,riverAxes[0].xyz);
            const float run=smoothstep(.003f,.043f,pitch)*smoothstep(.01f,.13f,depth);
            const float crossWave=q.z*3.8f+.81f*sin(q.x*.79f+1.3f*q.z);
            const float riffle=sin(4.f*q.x-6.f*riverEye[i.view].w+1.2f*sin(crossWave));
            const float crest=sin(9.f*q.x-13.f*riverEye[i.view].w+crossWave);
            ripple+=run*f1*(riverAxes[0].xyz*(.059f*riffle+.029f*crest)+
                              riverAxes[2].xyz*.036f*cos(crossWave));
            froth=run*f1*smoothstep(.55f,1.f,riffle)*smoothstep(.32f,1.f,crest)*
                (.17f+.5f*smoothstep(.06f,.22f,pitch)+.22f*(1.f-smoothstep(.12f,.38f,depth)));
        }
        const float3 waterNormal=normalize(up+ripple);
        const float3 transmit=exp(-float3(1.55f,.78f,.52f)*depth/max(.35f,abs(dot(up,v))));
        const float3 deep=float3(.009f,.025f,.038f);
        // The submerged collision floor has no visible material. Keep the
        // same tint and waves over every contact, including edited triangles.
        const float3 waterBase=earthSoil?EarthWaterTint(i.uv1.y,i.uv1.x)*(1.f+.18f*transmit):
            deep+base*transmit*.35f;
        base=lerp(base,lerp(waterBase,float3(.59f,.66f,.63f),froth),wet);
        n=normalize(lerp(n,waterNormal,wet));
        roughness=lerp(roughness,lerp(.105f,.22f,saturate(pixelWidth*.4f)),wet);
        metal=lerp(metal,0.f,wet);
        s.opticalPolicy.y=lerp(s.opticalPolicy.y,.02037f,wet);
        // Only actual wet pixels enter the existing reflection path.
        s.opticalPolicy.x=wet>.55f?1.f:0.f;
        s.extra.w=wet>.55f?17u:14u;
    }
    metal=min(s.opticalPolicy.w,saturate(metal+s.metallicBias));
    if(atmosphereSphere.w>0&&atmosphereLight.w>0&&any(emission>0)){
        float3 delta=atmosphereLight.xyz-i.world;
        float3 incoming=delta*rsqrt(max(dot(delta,delta),.000001));
        float3 boundary=dot(n,incoming)>=0?n:-n;
        float3 refracted=refract(-incoming,boundary,1.0/1.45);
        float alignment=saturate(dot(-refracted,v));
        emission*=atmosphereParams.y*(.9+.1*alignment);
    }
#if OASIS_MATERIAL_MASK < 0
    occlusion=(barren||s.extra.x==0xffffffff?1:
        lerp(1,SampleMaterial(s.extra.x,s,4,surfaceUV,i.uv1).r,s.opacity.z))*surfaceAo;
#elif (OASIS_MATERIAL_MASK & 16)
    occlusion=barren?1.f:lerp(1,SampleMaterial(s.extra.x,s,4,surfaceUV,i.uv1).r,s.opacity.z)*surfaceAo;
#else
    occlusion=surfaceAo;
#endif
    if(barren&&hydroSample.x<=.001f){roughness=soilRoughness;metal=0.f;occlusion=1.f;}
    if(churn>0.f)roughness=lerp(roughness,.41f,churn);
    } // Full material path.
    // Last implicit-LOD material sample and all derivatives are above.
    // Helpers have no render-target contribution: no light-list traversal,
    // room probes, BRDF evaluation, optical bookkeeping or environment work.
    [branch]if(IsHelperLane()){
        ColorOut helper;helper.direct=0.f;helper.reflection=0.f;return helper;
    }
    // Same view-relative metre frame as the river and both XR controllers.
    // Evaluate the torch against the surface BRDF before any water absorption.
    float3 torchLight=0.f;
    float natural=1.f;
    [branch]if(riverBounds.w<0.f){
        float3 localHit=riverEye[i.view].xyz+RiverVector(fromEye);
        natural=smoothstep(-OASIS_BLACK_DEPTH,-OASIS_LIT_DEPTH,localHit.y);
        float4 torch=asfloat(riverCells[11u+i.view]);
        [branch]if(torch.w>0.f){
            float3 delta=fromEye-torch.xyz;
            float radius=max(.001f,length(delta));
            float cone=MarineCone(delta,asfloat(riverCells[5]).xyz,radius);
            // A little light spills onto the fingers and the front rim.
            float spill=.035f*(1.f-smoothstep(.06f,.68f,radius));
            float energy=(cone+spill)*(1.f-smoothstep(12.f,torch.w,radius))/(1.f+.067f*radius*radius);
            [branch]if(energy>.00001f){
                float3 l=-delta/radius;
                float3 tint=float3(1.f,.96f,.87f)*exp(-radius*float3(.038f,.031f,.026f));
                torchLight=tint*energy*(base*.8f+BRDF(base,max(.11f,roughness),metal,
                    dot(n,v)<0.f?-n:n,v,l,float3(34.f,34.f,34.f),.044f,1.f));
            }
            if(radius<.065f)torchLight+=emission;
        }
        // Skip sun, ambient, distant DXR shadows and sky reflections at depth.
        if(natural<=0.f){
            ColorOut dark;
            dark.direct=float4(torchLight,saturate(alpha));dark.reflection=0.f;
            return dark;
        }
    }
    const uint finish=s.extra.w;
    const bool vehicle=finish>=32u&&finish<=45u;
    float2 coat=float2(0.f,1.f);
    [branch]if(vehicle){
        if(finish==32u||finish==33u||finish==36u){
            coat=float2(vehicleFinish.x*s.opticalLayers.x,s.opticalLayers.y);
            // Painted steel rims retain their enamel under the wheel gloss.
            if(finish==36u)roughness=lerp(roughness,min(roughness,.23f),vehicleFinish.z);
            if(finish==32u){
                // Candy flake base shifts to forest green below the shoulder.
                const float skyFacing=smoothstep(-.45f,.85f,SkyVertical(n));
                base*=lerp(1.f.xxx,lerp(float3(.26f,.54f,.72f),float3(1.52f,1.43f,1.f),skyFacing),coat.x);
                metal=lerp(metal,.32f,coat.x);
                roughness=lerp(roughness,.32f,coat.x);
            }
        }else if(finish==34u||finish==35u){
            roughness=lerp(roughness,min(roughness,finish==34u?.145f:.26f),vehicleFinish.z);
        }else if(finish>=40u){
            const float warmth=finish==40u?vehicleTyres.x:finish==41u?vehicleTyres.y:
                finish==42u?vehicleWeather.z:finish==43u?vehicleTyres.z:finish==44u?vehicleTyres.w:vehicleWeather.x;
            const float sheen=vehicleFinish.w*warmth;
            roughness=lerp(roughness,.37f,sheen);
            base*=1.f-.19f*sheen;
        }
    }
    float3 color=base*(.026+.018*saturate(SkyVertical(n)))*occlusion*SkyAmbient()+emission;
    if(barren){
        const bool snow=(EarthPaint(i.uv1.y)>>24)==Earth_Neige;
        color+=base*(snow?float3(.045f,.065f,.105f):float3(.048f,.038f,.034f))*SkyAmbient();
    }
    // Low-frequency interior ambient fill for plaster and ceiling surfaces.
    if(s.extra.w==9u)color+=base*(.075f+.035f*saturate(SkyVertical(n)))*occlusion*SkyAmbient();
    if((sphereScene.y!=0u||sphereScene.z!=0u)&&s.extra.w!=7u&&s.extra.w!=9u)color+=base*(.095f*occlusion)*SkyAmbient();


    if(s.extra.w==2){


        float hemisphere=.27+.49*saturate(SkyVertical(n));
        color+=base*occlusion*hemisphere*float3(.32,.39,.52)*SkyAmbient();
    }
    const float specularScale=BarkSpecularScale(s)*(clayBed&&hydroSample.x<=.001f?.43f:1.f);
    const uint opticalSample=OpticalSampleIndex(i.position.xy,i.view);
    float4 roomRadiance=0.f;
    StructuredBuffer<Light> lights=ResourceDescriptorHeap[Lights];
    if(s.extra.w==1)color=base+emission;
    else if(prism==3u){} // PRISM D: skip local light/probe shading, preserve global sun.
    else if(LightCount<=4){[loop]for(uint index=0;index<LightCount;index++)color+=ShadeLight(fromEye,i.view,i.world,base,roughness,metal,n,v,lights[index],index,(s.extra.w==7u||s.extra.w==9u),s.opticalPolicy.y,roomRadiance,diffuseTransmission,specularScale);}
    else{
        StructuredBuffer<uint> directionalCount=ResourceDescriptorHeap[DirectionalCount];
        StructuredBuffer<uint> directional=ResourceDescriptorHeap[DirectionalIndices];
        [loop]for(uint j=0;j<directionalCount[0];++j){
            uint index=directional[j];
            color+=ShadeLight(fromEye,i.view,i.world,base,roughness,metal,n,v,lights[index],index,(s.extra.w==7u||s.extra.w==9u),s.opticalPolicy.y,roomRadiance,diffuseTransmission,specularScale);
        }
        StructuredBuffer<uint2> clusters=ResourceDescriptorHeap[Clusters];
        StructuredBuffer<uint> indices=ResourceDescriptorHeap[ClusterIndices];
        uint2 span=clusters[ClusterIndex(uint2(i.position.xy),i.position.z,i.view)];
        if(span.y==ClusterOverflow){


            uint cursor=1u;
            [loop]while(true){
                uint index=LightBvhNextLight(cursor,LightBvhLeafCount,
                                            i.world,0.0f);
                if(index==0xffffffffu)break;
                if(((uint)lights[index].parameters.z&2u)==0u)
                    color+=ShadeLight(fromEye,i.view,i.world,base,roughness,metal,n,v,
                                      lights[index],index,(s.extra.w==7u||s.extra.w==9u),s.opticalPolicy.y,roomRadiance,diffuseTransmission,specularScale);
            }
        }else{
            [loop]for(uint j=0;j<span.y;++j){
                uint index=indices[span.x+j];
                color+=ShadeLight(fromEye,i.view,i.world,base,roughness,metal,n,v,
                                  lights[index],index,(s.extra.w==7u||s.extra.w==9u),s.opticalPolicy.y,roomRadiance,diffuseTransmission,specularScale);
            }
        }
    }


    if(s.extra.w!=1u&&prism!=3u)color+=ShadeMicroLights(i.world,base,roughness,metal,n,v,normalize(i.normal),s.opticalPolicy.y,diffuseTransmission,specularScale,opticalSample,s.extra.w==15u);
    if(HasGlobalSun&&s.extra.w!=1u)
        color+=ShadeLight(fromEye,i.view,i.world,base,roughness,metal,n,v,globalSun,LightCount,
                          s.extra.w==7u||s.extra.w==9u,s.opticalPolicy.y,roomRadiance,diffuseTransmission,specularScale,opticalSample,
                          i.receiver,i.material,solarNormal,solarFootprint,i.position.xy,i.view,s.extra.y!=2u,i.position.z,coat);

    // Admission and reflected detail are separate. Diffuse materials never
    // request a scene image. Broad finishes use the existing low-frequency
    // illumination; a structured finish may still be too weak or too blurred
    // to justify a ray at this particular pixel.
    bool reflective=false;
    float3 reflection=0.f;
    if(s.opticalPolicy.x>0.f&&s.extra.w!=1u&&max(emission.x,max(emission.y,emission.z))<1.f){
        const float3 f0=lerp(s.opticalPolicy.y.xxx,saturate(base),metal);
        const float3 weight=(f0+(1.f-f0)*pow(1.f-saturate(dot(n,v)),5.f))*(1.f-saturate(roughness));
        const float peak=max(weight.x,max(weight.y,weight.z));
        const float3 mirrorDirection=reflect(-v,n);
        const float coneSpread=roughness*roughness*smoothstep(.05f,.09f,roughness);
        const float coneAngle=pixelAngle+coneSpread;
        const float footprintPixels=coneSpread/max(pixelAngle,1.e-5f);
        const float sharp=1.f-smoothstep(.055f,.12f,roughness);
        const float resolvedDetail=1.f-smoothstep(2.f,12.f,footprintPixels);
        // Weak, spread-out dielectric detail is not worth tracing. True mirrors,
        // strong metal reflections and meaningful grazing reflections survive.
        const float strong=smoothstep(.05f,.16f,peak);
        float detail=max(sharp,max(resolvedDetail,strong));
        detail*=smoothstep(.004f,.012f,detail*peak);
        // Water uses the existing reflection resolver, with broad sky at
        // long footprints instead of a full-resolution continent ray pass.
        if(s.extra.w==17u)detail*=1.f-smoothstep(.65f,4.f,pixelWidth);
        const bool traceEligible=topology.z!=0&&s.opticalPolicy.x>.5f&&
            roughness<reflectionSettings.x&&reflectionSettings.y>0.f&&RayInstanceCount!=0;
        if(s.opticalPolicy.x>.5f)OpticalCount(opticalSample,4u);
        if(!traceEligible)detail=0.f;
        // Interior ceramic floor finishes retain the exact BRDF, direct specular and
        // reflection path. Outside, use the existing broad environment only.
        [branch]if(traceEligible&&detail>0.f&&s.opticalPolicy.x>1.5f){
            if(InteriorFloorCameraCertainlyOutside())detail=0.f;
        }
        const bool indoors=s.extra.w==7u||s.extra.w==9u||roomRadiance.w>0.f;
        const float3 environment=indoors?roomRadiance.rgb:
            lerp(float3(.018f,.021f,.025f),float3(.035f,.049f,.075f),
                 smoothstep(-.55f,.55f,mirrorDirection.y))*SkyAmbient();
        const float3 opticalEnvironment=s.extra.w==17u?
            lerp(float3(.020f,.034f,.046f),float3(.16f,.23f,.34f),
                 smoothstep(-.1f,.8f,mirrorDirection.y))*SkyAmbient():environment;
        [branch]if(vehicle&&!indoors&&nativeSky.z>0.f){
            [branch]if(vehicleFinish.y>0.f){
                const float fc=coat.x*(.04f+.96f*pow(1.f-saturate(dot(n,v)),5.f));
                const float3 sky=GarageEnvironment(mirrorDirection,lerp(roughness,coat.y,coat.x));
                color+=sky*(weight*(1.f-fc)+fc)*vehicleFinish.y*occlusion;
            }
        }else color+=opticalEnvironment*weight*(1.f-detail);
        [branch]if(detail>0.f){
            reflective=true;
            RayDesc ray;
            ray.Origin=i.world+n*0.0873786407f;ray.Direction=mirrorDirection;
            ray.TMin=0.0873786407f;ray.TMax=reflectionSettings.y;
            // Keep the cut query in world space. The hardware ray needs
            // its bias after rebasing, while centimetres are representable.
            precise float3 localOrigin=TracePoint(fromEye,i.view)+n*0.0873786407f;
            const float4 incident=SharedReflectionIncident(ray,localOrigin,CutRayActive(),i.receiver,i.material,i.view,
                i.position.xy,n,roughness,pixelWidth,coneAngle,coneSpread,footprintPixels,
                s.extra.y==0u,opticalSample);
            reflection=incident.w>0.f?incident.rgb:opticalEnvironment;
            reflection*=weight*detail;
        }
    }
    color=color*natural+torchLight;
    reflection*=natural;
    ApplyShuttleCanopyRain(i,color,alpha);
    ColorOut output;output.direct=float4(color,saturate(alpha));output.reflection=float4(reflection,s.extra.y==2?saturate(alpha):(reflective?1:0));return output;
}
#endif
