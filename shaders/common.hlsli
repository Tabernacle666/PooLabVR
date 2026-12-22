#define MaxViews 4
#include "../src/core/GpuInstanceVisual.h"

static const uint ResourceDomainMeshes=0;
static const uint ResourceDomainFrame=1;
static const uint ResourceDomainLighting=2;
static const uint ResourceDomainHistory=3;
static const uint ResourceDomainAnimation=4;
static const uint ResourceDomainVisibility=5;
static const uint ResourceDomainRayTracing=6;

static const uint MeshVertices=0;
static const uint MeshMeshlets=1;
static const uint MeshRemap=2;
static const uint MeshTriangles=3;
static const uint MeshRanges=4;
static const uint MeshMaterials=5;
static const uint MeshIndices=6;
static const uint MeshNativeBounds=7;
static const uint MeshTriangleSolids=14;
static const uint Mg2Routes=15,Mg2Ranges=16,Mg2Meshlets=17,Mg2Vertices=18,
    Mg2Triangles=19,Mg2Indices=20,Mg2Addresses=21,Mg2Remap=22,Mg2Bounds=23,
    Mg2CameraBoxes=24,MeshCameraBoxes=25;
static const uint Mg2MeshBit=0x80000000u;

static const uint FrameInstances=0;

static const uint FrameInstanceUAV=3;
static const uint FramePublishedInstances=18;
static const uint FrameInstanceRanges=19;
static const uint FrameCpuDepthArguments=8;
static const uint FrameCpuDepthCounter=9;
static const uint FramePublishedDepthArguments=10;
static const uint FramePublishedDepthCounter=11;
static const uint FrameCpuCullArguments=12;
static const uint FrameCpuCullCounter=13;
static const uint FramePublishedCullArguments=14;
static const uint FramePublishedCullCounter=15;
static const uint FrameCpuShadowArguments=16;
static const uint FrameCpuShadowCounter=17;
static const uint FrameOpaqueOrder=1;
static const uint FrameCpuBatchVisibilityUAV=20;
static const uint FrameCpuBatchVisibilitySRV=21;
static const uint FrameCpuBatchArgumentsUAV=22;
static const uint FrameCpuBatchCountUAV=23;
static const uint FrameTileMarksUAV=24,FrameTileMarksSRV=25;
static const uint FrameTilePrefixesUAV=26,FrameTilePrefixesSRV=27;
static const uint FrameTileTotalsUAV=28,FrameTileTotalsSRV=29;
static const uint FrameTileOffsetsUAV=30,FrameTileOffsetsSRV=31;

static const uint LightingLights=0;
static const uint LightingClusters=1;
static const uint LightingClusterUAV=2;
static const uint LightingShadowAtlas=3;
static const uint LightingClusterIndices=4;
static const uint LightingClusterIndicesUAV=5;
static const uint LightingClusterGroupCounts=6;
static const uint LightingClusterGroupCountsUAV=7;
static const uint LightingClusterGroupOffsets=8;
static const uint LightingClusterGroupOffsetsUAV=9;
static const uint LightingDirectionalIndices=10;
static const uint LightingDirectionalIndicesUAV=11;
static const uint LightingDirectionalCount=12;
static const uint LightingDirectionalCountUAV=13;
static const uint LightingClusterBounds=14;
static const uint LightingClusterBoundsUAV=15;
static const uint LightingBvhNodes=16,LightingBvhNodesUAV=17;
static const uint LightingBvhPairs=18,LightingBvhPairsUAV=19;
static const uint LightingBvhBounds=20,LightingBvhBoundsUAV=21;
static const uint LightingRoomProbes=22,LightingRoomProbesUAV=23;
static const uint LightingSolarVisibility=24,LightingSolarVisibilityUAV=25,LightingOpticalStatsUAV=26;
static const uint LightingReflectionIncidents=27,LightingReflectionIncidentsUAV=28;
static const uint LightingSolarSpatialUAV=29,LightingSolarPrevious=30,LightingSolarReceivers=31;

static const uint HistoryHierarchy=0;
static const uint HistoryDepthMS=1;
static const uint HistoryColorResolved=2;
static const uint HistoryReflectionResolved=3;
static const uint HistoryPrevious=4;
static const uint HistoryDepthPrevious=5;
static const uint HistoryOutput=6;
static const uint HistoryDepthOutput=7;
static const uint HistoryCurrent=8;
static const uint HistoryDepthResolved=9;
static const uint HistoryHiZMipBase=10;

static const uint AnimationDynamicVertices=0;
static const uint AnimationDynamicVerticesUAV=1;
static const uint AnimationDeformations=2;
static const uint AnimationMotions=3;
static const uint AnimationBones=4;
static const uint AnimationWeights=5;
static const uint AnimationSkin=6;
static const uint AnimationMorphs=7;
static const uint AnimationDeformedBounds=8;
static const uint AnimationDeformedBoundsUAV=9;

static const uint VisibilityHotBounds=0;
static const uint VisibilityHotBoundsUAV=1;
static const uint VisibilityHotMeshes=2;
static const uint VisibilityHotMeshesUAV=3;
static const uint VisibilityDepthStatsUAV=4;
static const uint VisibilityBuildingBoxes=5;

static const uint RayTLAS=0;
static const uint RayDescriptorsSlot=1;
static const uint RayBlasAddresses=2;
static const uint RayInstanceMapSlot=3;


static const uint ShuttleCrtFlag=OASIS_INSTANCE_COCKPIT_DISPLAY;
static const uint ShuttleSpeedDustFlag=OASIS_INSTANCE_SPEED_DUST;
struct GpuInstance {float4 positionRadius;float4 rotation;float3 scale;uint visualData;uint mesh;uint material;uint id;uint flags;float4 positionLow;};
struct Vertex {float3 position;float3 normal;float2 uv;float2 uv1;};
struct Meshlet {uint vertexOffset;uint triangleOffset;uint vertexCount;uint triangleCount;};
struct MeshRange {uint firstMeshlet;uint meshletCount;uint firstVertex;uint vertexCount;uint firstIndex;uint indexCount;float4 bounds;};
struct TextureMapping {float4 offsetScale;float4 rotationSet;};
struct Surface {float4 colorRoughness;float4 emissionMetallic;uint albedo;uint normal;uint metalRough;uint emissive;float4 parameters;uint4 extra;float4 opacity;TextureMapping mapping[5];float4 procedural;
    float4 tintGamma;uint roughnessOverride;float roughnessBias;float metallicBias;float overrideUv;
    float4 opticalPolicy;float4 opticalLayers;
};
struct Light {float4 positionRadius;float4 colorPower;float4 directionOuter;float4 parameters;};

bool IsRoomLight(Light light){return ((uint)light.parameters.z&OASIS_LIGHT_BUILDING)!=0;}
static const float RoomLightMargin=.002f;
// For building lights only, parameters.x encodes the room's horizontal yaw.
float3 RoomLightLocal(Light light,float3 delta){
    const float yaw=light.parameters.x;
    if(yaw==0.f)return delta;
    float s,c;sincos(yaw,s,c);
    return float3(c*delta.x-s*delta.z,delta.y,s*delta.x+c*delta.z);
}
bool RoomLightReaches(Light light,float3 position){
    const float3 offset=RoomLightLocal(light,position-light.positionRadius.xyz);
    // Room walls and ceilings sit exactly on these planes. Give rasterized
    // positions a two millimetre margin in OASIS scene units.
    return abs(offset.x)<=light.directionOuter.x+RoomLightMargin&&
        abs(offset.z)<=light.directionOuter.z+RoomLightMargin&&
        offset.y>=-light.directionOuter.y-RoomLightMargin&&offset.y<=light.directionOuter.w+RoomLightMargin;
}

// One diffuse bounce from the floor and walls of the light's room volume.
float3 RoomBounceFallback(Light light,float3 position,float3 normal,float3 albedo,float metallic){
    const float3 delta=position-light.positionRadius.xyz;
    const float3 roomExtent=max(light.directionOuter.xyz,0.0291262136f);
    const float3 local=RoomLightLocal(light,delta)/roomExtent;
    const float transfer=rcp(1.f+dot(local,local));
    const float floorWeight=.5f-.25f*normal.y;
    const float3 roomReflectance=lerp(float3(.54f,.51f,.47f),float3(.34f,.31f,.28f),floorWeight);
    return albedo*(1.f-metallic)*light.colorPower.rgb*light.colorPower.w*
        roomReflectance*(transfer/max(16.9667263f,dot(roomExtent,roomExtent)));
}


struct RoomProbe {
    float4 radianceDistance[6];
    float4 secondMoment[2];
    uint cutVersion;
    uint3 reserved;
};

float3 RoomProbeOrigin(Light light){
    return light.positionRadius.xyz-float3(0.f,.42f*light.directionOuter.y,0.f);
}

float3 RoomProbeAxis(uint lobe){
    const float sign=(lobe&1u)!=0u?-1.f:1.f;
    return lobe<2u?float3(sign,0,0):lobe<4u?float3(0,sign,0):float3(0,0,sign);
}

struct LightBvhNode {
    float3 low;uint lightIndex;
    float3 high;uint reserved;
};
struct Deformation {float4 axisAmplitude;float2 frequencyPhase;uint outputOffset;uint sourcePlusOne;};
static const uint SolarPlanetCount=9u;
cbuffer Frame:register(b0){
    row_major float4x4 vp[MaxViews];
    row_major float4x4 inverseVP[MaxViews];
    row_major float4x4 previousVP[MaxViews];
    row_major float4x4 shadowVP[24];
    float4 eye[MaxViews];
    uint4 resourceAbi;
    uint4 dimensions;
    uint4 outputDimensions;
    uint4 counts;
    uint4 topology;
    float4 timing;
    float4 tileViewer;
    uint4 lightBvhLayout;
    float4 hud;
    float4 atmosphereSphere;
    float4 atmosphereColor;
    float4 atmosphereLight;
    float4 atmosphereEmission;
    float4 atmosphereParams;
    uint4 cutGeometry;
    uint4 cutRaster; // cacheState, blockTable0, blockTable1, trianglePool
    uint4 cutSourceRange; // inclusive first, exclusive end of immutable cut instances
    uint4 membraneField;
    float4 membraneAnimation;
    float4 membraneOptics;
    float4 membraneHandPulses[4];
    float4 membraneStrokeStart[2];
    float4 membraneStrokeEnd[2];
    float4 membranePassagePulses[4];
    uint4 debrisBindings;
    uint4 projectileOverlay;
    float4 nativeSky; // moon, alpha sky blend, beta mode, ambient sky factor
    float4 membraneTint;
    uint4 spherePair;
    uint4 sphereScene;
    float4 solarSun,solarOrientation;
    float4 solarBodyShift[SolarPlanetCount],solarBodyRotation[SolarPlanetCount];
    uint4 solarObjectOffsets[(SolarPlanetCount+4u)/4u];
    Light globalSun;
    float4 reflectionSettings;
    uint4 solarCacheInfo; // compact solar work UAV, SRV, Prism camera category mask, Prism profile
    uint4 reflectionCacheInfo; // global dependency signature (lo,hi), stamp, flags
    row_major float4x4 solarPreviousVP[MaxViews],solarPreviousInverseVP[MaxViews];
    uint4 solarHistoryInfo; // previous width, height, valid, frame stamp
    float4 meshletClipPlanes[MaxViews][6];
    float4 targetOrigin,targetFov[MaxViews];
    float4 forestAtmosphere; // fog, dew, insects, terrain height
    float4 forestFogBounds,forestFogStyle;
    uint4 forestFogBinding; // atlas, bark specular percent, fog altitude cm, glowing firefly count
    float4 forestFogExtension; // center XZ, ground Y, circle radius (+) or square half-side (-)
    float4 weatherPlayer,weatherParams,weatherDrift;
    float4 weatherCenters[5],weatherHalves[5];
    float4 faunaOptics,faunaFlight;
    float4 forestGreen;
    float4 fireflies[24],fireflyScreenBounds[MaxViews];
    uint4 microInfo;
    float4 microLow,microHigh,microTuning;
    Light microLights[32];
    float4 shuttleLamp[2],shuttleLampAxis[2],shuttleWash[4],shuttleWashAxis;
    float4 shuttleRainCycle;
    float4 shuttleCondensation[24],shuttleCondensationTail[24];
    float4 organicPortal,organicParams,organicOptics;
    row_major float4x4 organicPortalToTube;
    float4 organicFilmAnimation,organicFilmOptics,organicFilmTint;
    float4 organicHandPulses[4],organicStrokeStart[2],organicStrokeEnd[2];
    float4 aviationBeacons[5];
    float4 lightbeamOptics,lightbeamAim,shuttleLampRange,shuttleBeamTuning;
    uint4 lightbeamHeat[32];
    uint4 pauseMeta,pauseTitle,pauseDetail;
    uint4 pauseRows[8],pauseValues[8];
    float4 pauseOrigin,pauseRight,pauseUp,pauseNormal;
    float4 eyeLow[MaxViews],traceBase,shuttleOrigin,roadOrigin,radialAir;
    row_major float4x4 eyeInverse[MaxViews];
    uint4 mobileLamps;float4 roadLamp;
    float4 orbitalSky; // x = altitude above reference sphere, y = Earth sky enabled
    float4 riverEye[MaxViews],riverAxes[3],riverBounds;
    uint4 riverCells[640];
    float4 prairieEye[MaxViews],prairieAlong,prairieAcross;
    float4 vehicleFinish;  // coat, reflected sky, bright metal, warm tyre sheen
    float4 vehicleTyres;   // TRX, XL, Big Red, GT94
    float4 vehicleWeather; // F190 heat, optional cloud coverage, municipal heat, reserved
    uint4 gt94Map[16];
    float4 smokeEye[MaxViews],smokeAxes[3],flameSources[8];
    float4 smokeBounds[MaxViews],flameBounds[MaxViews],smokeSun[5];
    uint4 smokeInfo,smokeLayout,smokeJobs;
    float4 trenchEye[MaxViews],trenchAxes[3],trenchRipples[8];
#ifdef OASIS_DLSS_FRAME
    row_major float4x4 prevDlssVP[2];
    float4 dlssJitter;
    uint4 dlssOutput;
#endif
};
// Local river positions in downstream / up / cross-stream order.
// Eye-relative metres. The same aperture illuminates the BRDF, suspended
// sediment and the column of water between eye and first surface.
float MarineCone(float3 relative,float3 axis,float radius){
    float cosine=dot(relative,axis)/max(radius,.001f);
    return .21f*smoothstep(.68f,.93f,cosine)+.79f*smoothstep(.88f,.984f,cosine);
}
float3 RiverVector(float3 d){
    return float3(dot(d,riverAxes[0].xyz),dot(d,riverAxes[1].xyz),dot(d,riverAxes[2].xyz));
}
uint RiverCode(int2 p){
    int2 k=clamp(p,0,int2(63,39));
    return riverCells[k.y*16+k.x/4][k.x%4];
}
float2 RiverGrid(float2 p){return (p+float2(riverAxes[0].w,riverAxes[2].w))/float2(riverAxes[0].w/32.f,riverBounds.w);}
cbuffer Draw:register(b1){uint objectIndex;uint passIndex;uint param0;uint param1;uint param2;};
// Same finite emitter and inverse-square attenuation for surfaces and fog.
float3 MicroIrradiance(Light source,float3 p,out float3 l,out float d){
    const float3 delta=source.positionRadius.xyz-p;
    const float d2=dot(delta,delta),range=source.positionRadius.w;
    d=sqrt(d2);l=delta/max(d,1.e-6f);
    if(d>=range||d<1.e-6f)return 0.f;
    const float t=d/range;const float fade=saturate(1.f-t*t*t*t);
    float cone=1.f;
    if(source.directionOuter.w>-1.f)cone=saturate((dot(-l,source.directionOuter.xyz)-source.directionOuter.w)/max(.001f,source.parameters.x-source.directionOuter.w));
    const float boost=source.parameters.z==1.f?lerp(1.f,microTuning.x,1.f-smoothstep(.05f,.60f,d)):1.f;
    return source.colorPower.rgb*(source.colorPower.w*fade*fade*cone*boost/max(source.parameters.y*source.parameters.y,d2));
}

uint DomainTableDescriptor(uint domain){StructuredBuffer<uint4> directory=ResourceDescriptorHeap[resourceAbi.x];return directory[domain].x;}
uint DomainResource(uint domain,uint slot){StructuredBuffer<uint2> table=ResourceDescriptorHeap[NonUniformResourceIndex(DomainTableDescriptor(domain))];return table[slot].x;}


uint GpuDomainResource(uint tableDescriptor,uint slot){StructuredBuffer<uint2> table=ResourceDescriptorHeap[NonUniformResourceIndex(tableDescriptor)];return table[slot].x;}


uint GpuFrameResourceDescriptor(uint descriptorIndex){return descriptorIndex;}

#define WorldInstances DomainResource(ResourceDomainFrame,FrameInstances)
#define PublishedInstances DomainResource(ResourceDomainFrame,FramePublishedInstances)
#define InstanceRanges DomainResource(ResourceDomainFrame,FrameInstanceRanges)
#define Vertices DomainResource(ResourceDomainMeshes,MeshVertices)
#define TriangleSolids DomainResource(ResourceDomainMeshes,MeshTriangleSolids)
#define Meshlets DomainResource(ResourceDomainMeshes,MeshMeshlets)
#define Remap DomainResource(ResourceDomainMeshes,MeshRemap)
#define Triangles DomainResource(ResourceDomainMeshes,MeshTriangles)
#define Ranges DomainResource(ResourceDomainMeshes,MeshRanges)
#define Materials DomainResource(ResourceDomainMeshes,MeshMaterials)
#define Indices DomainResource(ResourceDomainMeshes,MeshIndices)

bool IsForestPage(uint mesh){return (mesh&Mg2MeshBit)!=0;}
uint MeshResource(uint mesh,uint ordinary,uint paged){
    return DomainResource(ResourceDomainMeshes,IsForestPage(mesh)?paged:ordinary);
}
MeshRange LoadMeshRange(uint mesh){
    StructuredBuffer<MeshRange> ranges=ResourceDescriptorHeap[
        NonUniformResourceIndex(MeshResource(mesh,MeshRanges,Mg2Ranges))];
    return ranges[mesh&~Mg2MeshBit];
}
// Large meshlet ranges fill Z, leaving Y for instanced opaque draws.
static const uint MeshletDispatchPage=32768u;
uint4 MeshletDispatch(uint ordinal,uint count,uint instances){
    if(count<=65535u)return uint4(ordinal,count,instances,1u);
    return uint4(ordinal,MeshletDispatchPage,instances,
                 (count+MeshletDispatchPage-1u)/MeshletDispatchPage);
}
uint MeshletOrdinal(uint3 group){return group.x+group.z*MeshletDispatchPage;}
uint MeshletVertexIndex(uint mesh,uint offset){
    if(IsForestPage(mesh))return offset;
    StructuredBuffer<uint> remap=ResourceDescriptorHeap[
        NonUniformResourceIndex(MeshResource(mesh,MeshRemap,Mg2Remap))];
    return remap[offset];
}
uint3 MeshletTriangle(uint mesh,uint offset,uint primitiveIndex){
    if(IsForestPage(mesh)){
        StructuredBuffer<uint> indices=ResourceDescriptorHeap[
            NonUniformResourceIndex(DomainResource(ResourceDomainMeshes,Mg2Triangles))];
        const uint first=offset+primitiveIndex*3u;
        return uint3(indices[first],indices[first+1u],indices[first+2u]);
    }
    StructuredBuffer<uint3> triangles=ResourceDescriptorHeap[
        NonUniformResourceIndex(DomainResource(ResourceDomainMeshes,MeshTriangles))];
    return triangles[offset+primitiveIndex];
}
uint ForestPageMesh(uint mesh,uint2 identity,uint routeKeyBits){
    if(IsForestPage(mesh))return mesh;
    const uint descriptor=DomainResource(ResourceDomainMeshes,Mg2Routes);
    if(descriptor==0xffffffffu)return mesh;
    StructuredBuffer<uint4> routes=ResourceDescriptorHeap[descriptor];
    const uint2 header=routes[0].xy;
    const uint taggedMesh=mesh|routeKeyBits;
    uint h=identity.x*0x9e3779b1u^identity.y*0x85ebca6bu^taggedMesh*0xc2b2ae35u;
    h^=h>>16u;h*=0x7feb352du;h^=h>>15u;
    uint index=h&header.x;
    [loop]for(uint probe=0u;probe<header.y;++probe){
        const uint4 route=routes[index+1u];
        if(route.z==0xffffffffu)return mesh;
        if(all(route.xyz==uint3(identity,taggedMesh)))return route.w;
        index=(index+1u)&header.x;
    }
    return mesh;
}
uint RigidPageMesh(uint mesh,uint flags,uint2 identity,uint routeKeyBits){
    // Raster and DXR resolve the same immutable instance variant.
    return (flags&(2u|16u))!=0u?mesh:ForestPageMesh(mesh,identity,routeKeyBits);
}
#define InstanceUAV DomainResource(ResourceDomainFrame,FrameInstanceUAV)
#define CpuDepthArguments DomainResource(ResourceDomainFrame,FrameCpuDepthArguments)
#define CpuDepthCounter DomainResource(ResourceDomainFrame,FrameCpuDepthCounter)
#define PublishedDepthArguments DomainResource(ResourceDomainFrame,FramePublishedDepthArguments)
#define PublishedDepthCounter DomainResource(ResourceDomainFrame,FramePublishedDepthCounter)
#define CpuCullArguments DomainResource(ResourceDomainFrame,FrameCpuCullArguments)
#define CpuCullCounter DomainResource(ResourceDomainFrame,FrameCpuCullCounter)
#define PublishedCullArguments DomainResource(ResourceDomainFrame,FramePublishedCullArguments)
#define PublishedCullCounter DomainResource(ResourceDomainFrame,FramePublishedCullCounter)
#define CpuShadowArguments DomainResource(ResourceDomainFrame,FrameCpuShadowArguments)
#define CpuShadowCounter DomainResource(ResourceDomainFrame,FrameCpuShadowCounter)
#define CpuBatchVisibilityUAV DomainResource(ResourceDomainFrame,FrameCpuBatchVisibilityUAV)
#define CpuBatchVisibilitySRV DomainResource(ResourceDomainFrame,FrameCpuBatchVisibilitySRV)
#define CpuBatchArgumentsUAV DomainResource(ResourceDomainFrame,FrameCpuBatchArgumentsUAV)
#define CpuBatchCountUAV DomainResource(ResourceDomainFrame,FrameCpuBatchCountUAV)
#define TileMarksUAV DomainResource(ResourceDomainFrame,FrameTileMarksUAV)
#define TileMarksSRV DomainResource(ResourceDomainFrame,FrameTileMarksSRV)
#define TilePrefixesUAV DomainResource(ResourceDomainFrame,FrameTilePrefixesUAV)
#define TilePrefixesSRV DomainResource(ResourceDomainFrame,FrameTilePrefixesSRV)
#define TileTotalsUAV DomainResource(ResourceDomainFrame,FrameTileTotalsUAV)
#define TileTotalsSRV DomainResource(ResourceDomainFrame,FrameTileTotalsSRV)
#define TileOffsetsUAV DomainResource(ResourceDomainFrame,FrameTileOffsetsUAV)
#define TileOffsetsSRV DomainResource(ResourceDomainFrame,FrameTileOffsetsSRV)
uint OpaqueRenderIndex(uint ordinal){
    StructuredBuffer<uint> order=ResourceDescriptorHeap[DomainResource(ResourceDomainFrame,FrameOpaqueOrder)];
    return order[ordinal];
}

#define Lights DomainResource(ResourceDomainLighting,LightingLights)
#define Clusters DomainResource(ResourceDomainLighting,LightingClusters)
#define ClusterUAV DomainResource(ResourceDomainLighting,LightingClusterUAV)
#define ShadowAtlas DomainResource(ResourceDomainLighting,LightingShadowAtlas)
#define ClusterIndices DomainResource(ResourceDomainLighting,LightingClusterIndices)
#define ClusterIndicesUAV DomainResource(ResourceDomainLighting,LightingClusterIndicesUAV)
#define ClusterGroupCounts DomainResource(ResourceDomainLighting,LightingClusterGroupCounts)
#define ClusterGroupCountsUAV DomainResource(ResourceDomainLighting,LightingClusterGroupCountsUAV)
#define ClusterGroupOffsets DomainResource(ResourceDomainLighting,LightingClusterGroupOffsets)
#define ClusterGroupOffsetsUAV DomainResource(ResourceDomainLighting,LightingClusterGroupOffsetsUAV)
#define DirectionalIndices DomainResource(ResourceDomainLighting,LightingDirectionalIndices)
#define DirectionalIndicesUAV DomainResource(ResourceDomainLighting,LightingDirectionalIndicesUAV)
#define DirectionalCount DomainResource(ResourceDomainLighting,LightingDirectionalCount)
#define DirectionalCountUAV DomainResource(ResourceDomainLighting,LightingDirectionalCountUAV)
#define ClusterBounds DomainResource(ResourceDomainLighting,LightingClusterBounds)
#define ClusterBoundsUAV DomainResource(ResourceDomainLighting,LightingClusterBoundsUAV)
#define LightBvhNodes DomainResource(ResourceDomainLighting,LightingBvhNodes)
#define LightBvhNodesUAV DomainResource(ResourceDomainLighting,LightingBvhNodesUAV)
#define LightBvhPairs DomainResource(ResourceDomainLighting,LightingBvhPairs)
#define LightBvhPairsUAV DomainResource(ResourceDomainLighting,LightingBvhPairsUAV)
#define LightBvhBounds DomainResource(ResourceDomainLighting,LightingBvhBounds)
#define LightBvhBoundsUAV DomainResource(ResourceDomainLighting,LightingBvhBoundsUAV)

#define Hierarchy DomainResource(ResourceDomainHistory,HistoryHierarchy)
#define DepthMS DomainResource(ResourceDomainHistory,HistoryDepthMS)
#define ColorResolved DomainResource(ResourceDomainHistory,HistoryColorResolved)
#define ReflectionResolved DomainResource(ResourceDomainHistory,HistoryReflectionResolved)
#define HistoryPrevious DomainResource(ResourceDomainHistory,HistoryPrevious)
#define HistoryDepthPrevious DomainResource(ResourceDomainHistory,HistoryDepthPrevious)
#define HistoryOutput DomainResource(ResourceDomainHistory,HistoryOutput)
#define HistoryDepthOutput DomainResource(ResourceDomainHistory,HistoryDepthOutput)
#define HistoryCurrent DomainResource(ResourceDomainHistory,HistoryCurrent)
#define DepthResolved DomainResource(ResourceDomainHistory,HistoryDepthResolved)
uint HiZUAV(uint mip){return DomainResource(ResourceDomainHistory,HistoryHiZMipBase+mip);}

#define DynamicVertices DomainResource(ResourceDomainAnimation,AnimationDynamicVertices)
#define DynamicVerticesUAV DomainResource(ResourceDomainAnimation,AnimationDynamicVerticesUAV)
#define Deformations DomainResource(ResourceDomainAnimation,AnimationDeformations)
#define Motions DomainResource(ResourceDomainAnimation,AnimationMotions)
#define Bones DomainResource(ResourceDomainAnimation,AnimationBones)
#define Weights DomainResource(ResourceDomainAnimation,AnimationWeights)
#define Skin DomainResource(ResourceDomainAnimation,AnimationSkin)
#define Morphs DomainResource(ResourceDomainAnimation,AnimationMorphs)
#define DeformedBounds DomainResource(ResourceDomainAnimation,AnimationDeformedBounds)
#define DeformedBoundsUAV DomainResource(ResourceDomainAnimation,AnimationDeformedBoundsUAV)

#define HotBounds DomainResource(ResourceDomainVisibility,VisibilityHotBounds)
#define HotBoundsUAV DomainResource(ResourceDomainVisibility,VisibilityHotBoundsUAV)
#define HotMeshes DomainResource(ResourceDomainVisibility,VisibilityHotMeshes)
#define HotMeshesUAV DomainResource(ResourceDomainVisibility,VisibilityHotMeshesUAV)

#define TLAS DomainResource(ResourceDomainRayTracing,RayTLAS)
#define RayDescriptors DomainResource(ResourceDomainRayTracing,RayDescriptorsSlot)
#define BlasAddresses DomainResource(ResourceDomainRayTracing,RayBlasAddresses)
#define RayInstanceMapDescriptor DomainResource(ResourceDomainRayTracing,RayInstanceMapSlot)
uint RenderInstanceForRay(uint compactIndex){
    StructuredBuffer<uint> map=ResourceDescriptorHeap[RayInstanceMapDescriptor];
    return map[compactIndex];
}

#define HiZMips dimensions.z
#define Width dimensions.x
#define Height dimensions.y
#define OutputWidth outputDimensions.x
#define OutputHeight outputDimensions.y
#define InstanceCount counts.x
#define RayInstanceCount topology.w
#define AdditionalCount counts.y
#define LightCount counts.z
#define HasGlobalSun (lightBvhLayout.w!=0u)
float SkyAmbient(){return nativeSky.z>0.f?nativeSky.w:1.f;}
float SkyVertical(float3 v){return dot(radialAir.xyz,radialAir.xyz)>.5f?dot(v,radialAir.xyz):v.y;}
// Both eyes and reflective surfaces use the same sun and local horizon.
float3 DaySkyRadiance(float3 ray,float3 sd){
    const float h=max(0.f,SkyVertical(ray));
    const float horizon=exp(-h*5.f);
    const float light=smoothstep(-.309f,.06f,SkyVertical(sd));
    const float day=smoothstep(-.10f,.18f,SkyVertical(sd));
    const float dusk=light*(1.f-day);
    const float3 blue=lerp(float3(.48f,.67f,.83f),float3(.10f,.34f,.70f),1.f-horizon);
    const float forward=pow(saturate(dot(ray,sd)),8.f);
    const float3 warm=lerp(float3(.055f,.09f,.19f),float3(.65f,.23f,.055f),horizon*(.35f+.65f*forward));
    return day*(blue+float3(.12f,.10f,.07f)*horizon*forward)+dusk*warm+
        nativeSky.x*float3(.001f,.002f,.005f);
}

float4 GarageCloudHash(float2 cell){
    float4 x=cell.x+float4(0,1,0,1);
    float4 y=cell.y+float4(0,0,1,1);
    x=frac(x*.1031f);y=frac(y*.11369f);
    float4 h=x*(y+33.33f)+y*(x+17.71f);
    return frac((x+h)*(y+h));
}
float GarageCloudNoise(float2 p){
    float2 t=frac(p);t=t*t*(3.f-2.f*t);
    float4 h=GarageCloudHash(floor(p));
    float2 a=lerp(h.xz,h.yw,t.x);
    return lerp(a.x,a.y,t.y);
}
// Optional angular sky layer at infinity. No pass, render target, sampler,
// time update or eye-dependent parallax. Both callers bypass it when off.
float3 GarageCloudLayer(float3 sky,float3 ray,float3 sd,float blur){
    const float elevation=SkyVertical(ray);
    [branch]if(elevation<=.015f)return sky;
    const float3 up=dot(radialAir.xyz,radialAir.xyz)>.5f?radialAir.xyz:float3(0,1,0);
    const float3 east=normalize(cross(abs(up.y)<.96f?float3(0,1,0):float3(0,0,1),up));
    float2 p=float2(dot(ray,east),dot(ray,cross(up,east)))*float2(4.f,6.f)/(elevation+.30f);
    p+=float2(12.8f,3.9f);
    float field=.58f*GarageCloudNoise(p);
    p=float2(p.x-p.y,p.x+p.y)*1.55f;
    field+=.29f*GarageCloudNoise(p+5.6f)+.13f*GarageCloudNoise(2.17f*p);
    const float edge=.89f-.78f*vehicleWeather.y;
    const float spread=.075f+.24f*blur;
    float opacity=smoothstep(edge-spread,edge+spread,field)*smoothstep(.015f,.17f,elevation);
    if(orbitalSky.y>.5f)opacity*=1.f-smoothstep(10000.f,100000.f,orbitalSky.x);
    const float noon=smoothstep(-.09f,.24f,SkyVertical(sd));
    const float rim=pow(saturate(dot(ray,sd)),6.f);
    float3 lit=lerp(float3(.47f,.54f,.62f),float3(1.18f,1.14f,1.07f),saturate(1.25f-field+.28f*rim));
    const float3 dusk=float3(.76f,.27f,.105f)*(.35f+.65f*rim)*smoothstep(-.27f,.02f,SkyVertical(sd));
    return lerp(sky,lerp(dusk+nativeSky.x*.007f,lit,noon),opacity*.94f);
}

float3 GarageEnvironment(float3 ray,float rough){
    const float3 sd=normalize(solarSun.xyz-eye[0].xyz+float3(0.f,.0001f,0.f));
    const float h=SkyVertical(ray);
    float3 sky=DaySkyRadiance(ray,sd);
    if(orbitalSky.y>.5f)sky*=1.f-smoothstep(10000.f,100000.f,orbitalSky.x);
    [branch]if(vehicleWeather.y>0.f)sky=GarageCloudLayer(sky,ray,sd,rough);
    const float3 ground=lerp(float3(.024f,.029f,.023f),float3(.092f,.088f,.074f),saturate(-h))*SkyAmbient();
    const float spread=.035f+.52f*rough*rough;
    return lerp(ground,sky,smoothstep(-spread,spread,h));
}
// Analytic local rotor column, shared by precipitation and the fog composite.
float3 ShuttleWashAt(float3 p){
    float3 flow=0.f;
    [branch]if(shuttleWashAxis.w<=0.f||!all(isfinite(shuttleWashAxis)))return flow;
    [unroll]for(uint k=0u;k<4u;++k){
        const float4 fan=shuttleWash[k];
        // Zero RPM is not a numerical guard: 0 * NaN is still NaN.
        if(fan.w<=0.f||!all(isfinite(fan)))continue;
        const float3 d=p-fan.xyz;
        const float h=dot(d,shuttleWashAxis.xyz);const float3 radial=d-h*shuttleWashAxis.xyz;
        const float radius=.48f+.12f*max(0.f,h);
        const float gate=fan.w*saturate(1.f-dot(radial,radial)/(radius*radius))*smoothstep(-.2f,.2f,h)*(1.f-smoothstep(2.f,4.f,h));
        flow+=gate*(shuttleWashAxis.xyz*1.6f+cross(shuttleWashAxis.xyz,radial)*sin(weatherParams.w*7.f+h*3.f+float(k))*1.4f);
    }
    return flow;
}
// Individual physical emitters. Road optics are elliptical (16:9) and
// SEEK is circular. Both use the same gradual radial optical falloff.
void ShuttleBeamBasis(float3 axis,bool road,float outerCos,out float3 right,out float3 up,out float2 slope,out float apex){
    if(road)right=lightbeamAim.xyz-axis*dot(lightbeamAim.xyz,axis);
    else right=cross(abs(axis.y)<.95f?float3(0,1,0):float3(0,0,1),axis);
    if(dot(right,right)<1.e-8f)right=cross(abs(axis.y)<.95f?float3(0,1,0):float3(0,0,1),axis);
    right=normalize(right);up=normalize(cross(right,axis));
    const float cosine=clamp(outerCos,.0001f,.99999994f);
    const float width=road?tan(radians(.5f*clamp(lightbeamAim.w,1.f,150.f))):
        sqrt(max(1.e-8f,1.f-cosine*cosine))/cosine;
    slope=max(.0001f,width)*float2(1.f,road?9.f/16.f:1.f);
    // Finite 7 cm-wide optical aperture, continuous with the widening beam.
    apex=.035f/slope.x;
}
float3 ShuttleBeamCoordinates(float3 d,float3 axis,float3 right,float3 up,float2 slope){
    return float3(dot(d,right)/slope.x,dot(d,up)/slope.y,dot(d,axis));
}
float ShuttleBeamProfile(float3 q,float apex){
    if(q.z<=0.f)return 0.f;
    const float r2=dot(q.xy,q.xy)/max(1.e-8f,(q.z+apex)*(q.z+apex));
    if(r2>=1.f)return 0.f;
    const float softness=clamp(shuttleBeamTuning.x,.05f,.80f);
    return exp(-1.7f*r2)*(1.f-smoothstep(1.f-softness,1.f,sqrt(r2)));
}
float ShuttleRoadMask(float3 p,float3 origin,float3 axis){
    float3 right,up;float2 slope;float apex;
    ShuttleBeamBasis(axis,true,0.f,right,up,slope,apex);
    return ShuttleBeamProfile(ShuttleBeamCoordinates(p-origin,axis,right,up,slope),apex);
}

static const uint ClusterOverflow=0xffffffffu;

#define LightBvhLeafCount lightBvhLayout.x


uint LightBvhAfter(uint node){
    while(node>1u&&(node&1u)!=0u)node>>=1u;
    return node==1u?0u:node+1u;
}
bool LightBvhTouches(LightBvhNode bounds,float3 center,float radius){

    if(any(bounds.low>bounds.high))return false;
    float3 delta=max(max(bounds.low-center,center-bounds.high),0.0f);
    return dot(delta,delta)<=radius*radius;
}
uint LightBvhNextLight(inout uint cursor,uint leaves,float3 center,float radius){
    if(LightCount==0u||leaves==0u){
        cursor=0u;
        return 0xffffffffu;
    }
    StructuredBuffer<LightBvhNode> nodes=ResourceDescriptorHeap[LightBvhNodes];
    [loop]while(cursor!=0u){
        uint nodeIndex=cursor;
        LightBvhNode node=nodes[nodeIndex];
        if(!LightBvhTouches(node,center,radius)){
            cursor=LightBvhAfter(nodeIndex);
            continue;
        }
        if(nodeIndex<leaves){
            cursor=nodeIndex*2u;
            continue;
        }
        cursor=LightBvhAfter(nodeIndex);
        if(node.lightIndex<LightCount)return node.lightIndex;
    }
    return 0xffffffffu;
}


#define HistoryValid counts.w
#define ViewCount topology.x
static const float Pi=3.14159265358979323846;
float3 Rotate(float3 v,float4 q){return v+2*cross(q.xyz,cross(q.xyz,v)+q.w*v);}
float3 World(float3 p,GpuInstance i){
    precise float3 pos=i.positionRadius.xyz+(i.positionLow.xyz+Rotate(p*i.scale.xyz,i.rotation));
    return pos;
}
// Tree bark instances are uniformly scaled. UV0 is local metres; preserve
// physical texel density without changing any material sampling path.
float InstanceSurfaceUVScale(GpuInstance i){
    return (i.flags&OASIS_INSTANCE_METRIC_BARK)!=0u?abs(i.scale.x):1.f;
}
float4 SolarQuat(float4 a,float4 b){
    return float4(a.w*b.xyz+b.w*a.xyz+cross(a.xyz,b.xyz),
                  a.w*b.w-dot(a.xyz,b.xyz));
}
GpuInstance NativeSolarInstance(GpuInstance instance){
    if(sphereScene.y==0u||(instance.id&0x80000000u)==0u)return instance;
    const uint objectId=instance.id&0x7fffffffu;
    if(objectId>=solarObjectOffsets[SolarPlanetCount/4u][SolarPlanetCount%4u])
        return instance;
    uint owner=0u;
    [unroll]for(uint i=1u;i<SolarPlanetCount;++i)
        owner+=uint(objectId>=solarObjectOffsets[i/4u][i%4u]);
    const float4 q=solarBodyRotation[owner];
    instance.positionRadius.xyz=Rotate(instance.positionRadius.xyz,q)+solarBodyShift[owner].xyz;
    instance.positionLow.xyz=Rotate(instance.positionLow.xyz,q);
    instance.rotation=SolarQuat(q,instance.rotation);
    return instance;
}

float3 TracePoint(float3 fromEye,uint view){
    precise float3 local=(eye[view].xyz-traceBase.xyz)+(eyeLow[view].xyz+fromEye);
    return local;
}
float3 EyeVector(float2 uv,float depth,uint view){
    float4 p=mul(float4(uv*float2(2,-2)+float2(-1,1),depth,1),eyeInverse[view]);
    return p.xyz/p.w-(eyeLow[view].w==0.f?eye[view].xyz:float3(0,0,0));
}
float3 Unproject(float2 uv,float depth,uint view){float4 p=mul(float4(uv*float2(2,-2)+float2(-1,1),depth,1),inverseVP[view]);return p.xyz/p.w;}
float DepthAt(float z){return (timing.x*timing.y/z-timing.x)/(timing.y-timing.x);}
float LinearDepth(float d){return timing.x*timing.y/(timing.x+d*(timing.y-timing.x));}
uint ClusterIndex(uint2 pixel,float depth,uint view){uint x=(Width+63)/64,y=(Height+63)/64;uint z=min(23u,(uint)(saturate(log(max(LinearDepth(depth),timing.x)/timing.x)/log(timing.y/timing.x))*24));return (((view*24+z)*y+min(pixel.y/64,y-1))*x+min(pixel.x/64,x-1));}

#define Quality ((uint)timing.w)


struct InstanceSourceRange {uint first;uint count;uint descriptor;uint reserved;};
struct ResidentTileInstance {
    GpuInstance instance;
    float4 sector;
    uint padding0,padding1,enabled,routeKeyBits;
};
InstanceSourceRange ResolveInstanceRoute(uint globalIndex){
    StructuredBuffer<InstanceSourceRange> routes=ResourceDescriptorHeap[InstanceRanges];
    uint routeCount=routes[0].reserved;
    InstanceSourceRange route=routes[0];
    if(globalIndex>=route.count){
        uint lo=1,hi=routeCount;
        while(lo<hi){
            uint mid=(lo+hi)>>1;
            if(routes[mid].first<=globalIndex)lo=mid+1;
            else hi=mid;
        }
        route=routes[lo-1];
    }
    // Empty ranges are not descriptors; a stale/out-of-range ordinal must
    // never turn into a bindless read beyond the selected instance buffer.
    if(globalIndex<route.first||globalIndex-route.first>=route.count)
        route.descriptor=0xffffffffu;
    return route;
}


GpuInstance LoadInstanceStable(uint globalIndex){
    InstanceSourceRange route=ResolveInstanceRoute(globalIndex);
    if(route.descriptor==0xffffffffu){
        GpuInstance inactive=(GpuInstance)0;
        inactive.flags=4u|32u|128u;
        return inactive;
    }
    uint local=globalIndex-route.first;
    if((route.reserved&0x80000000u)==0u){
        StructuredBuffer<GpuInstance> instances=
            ResourceDescriptorHeap[NonUniformResourceIndex(route.descriptor)];
        GpuInstance instance=instances[local];
        instance.mesh=RigidPageMesh(instance.mesh,instance.flags,uint2(globalIndex,instance.id),0u);
        return NativeSolarInstance(instance);
    }
    StructuredBuffer<ResidentTileInstance> instances=
        ResourceDescriptorHeap[NonUniformResourceIndex(route.descriptor)];
    ResidentTileInstance tile=instances[(route.reserved&0x7fffffffu)+local];
    GpuInstance instance=tile.instance;
    if(tile.enabled==0)instance.flags|=4u|32u|128u;
    else instance.mesh=RigidPageMesh(instance.mesh,instance.flags,uint2(tile.padding0,tile.padding1),
        tile.routeKeyBits==0u?Mg2MeshBit:tile.routeKeyBits);
    return instance;
}

GpuInstance LoadInstanceImpl(uint globalIndex,bool selected,uint selectedMesh){
    InstanceSourceRange route=ResolveInstanceRoute(globalIndex);
    if(route.descriptor==0xffffffffu){
        GpuInstance inactive=(GpuInstance)0;
        inactive.flags=4u|32u|128u;
        return inactive;
    }
    uint local=globalIndex-route.first;
    if((route.reserved&0x80000000u)==0u){
        StructuredBuffer<GpuInstance> instances=
            ResourceDescriptorHeap[NonUniformResourceIndex(route.descriptor)];
        GpuInstance instance=instances[local];
        [branch]if(selected)instance.mesh=selectedMesh;
        else instance.mesh=RigidPageMesh(instance.mesh,instance.flags,uint2(globalIndex,instance.id),0u);
        return NativeSolarInstance(instance);
    }
    StructuredBuffer<ResidentTileInstance> instances=
        ResourceDescriptorHeap[NonUniformResourceIndex(route.descriptor)];
    ResidentTileInstance tile=instances[(route.reserved&0x7fffffffu)+local];
    GpuInstance instance=tile.instance;
    // Visibility is determined by the real view frustum and hardware
    // occlusion, never a home-built distance cutoff.
    if(tile.enabled==0){
        instance.flags|=4u|32u|128u;return instance;
    }
    // All surviving instances use their original mesh unless MG2 has
    // published a compatible cluster cut. Never switch to a handmade
    // distance mesh or mask an asset because of an arbitrary radius.
    [branch]if(selected)instance.mesh=selectedMesh;
    else instance.mesh=RigidPageMesh(instance.mesh,instance.flags,uint2(tile.padding0,tile.padding1),
        tile.routeKeyBits==0u?Mg2MeshBit:tile.routeKeyBits);
    return instance;
}

GpuInstance LoadInstance(uint globalIndex){
    return LoadInstanceImpl(globalIndex,false,0u);
}
// HotDataMain resolved the immutable MG2 selection for this frame already.
// Camera indirect commands must consume that same selected range.
GpuInstance LoadCameraInstance(uint globalIndex){
    StructuredBuffer<uint> selectedMeshes=ResourceDescriptorHeap[HotMeshes];
    GpuInstance instance=LoadInstanceImpl(globalIndex,true,selectedMeshes[globalIndex]);
    if((instance.flags&OASIS_INSTANCE_GHOST_PROXY)!=0u)instance.flags|=64u;
    return instance;
}

struct SkinVertex {uint4 joints;uint4 joints1;float4 weights;float4 weights1;};
struct MorphVertex {float3 position;float3 normal;};
struct Motion {row_major float4x4 transform;row_major float4x4 normalTransform;uint4 binding;uint4 morph;};
struct Bone {row_major float4x4 transform;row_major float4x4 normalTransform;};
// Seed from the planted world origin, not the render ID, mesh, LOD or page.
// Smooth within-crown differences are independent of the neighbouring crown.
// Apply in linear material space; never modify coverage, normals or roughness.
uint ForestGreenHash(uint x){
    x^=x>>16u;x*=0x7feb352du;x^=x>>15u;x*=0x846ca68bu;return x^(x>>16u);
}
float ForestGreenUnit(uint x){return float(ForestGreenHash(x)&0xffffffu)/16777216.f;}
float3 ForestGreenFactor(GpuInstance inst,float3 p,float2 pigment=float2(0.f,0.f)){
    // A negative value encodes an albedo overlay for the TERRITORY review.
    // It uses the same vertex payload as the ordinary multiplicative tint.
    if((inst.flags&OASIS_INSTANCE_TERRITORY_COLOR)!=0u){
        const float3 colors[8]={OASIS_TERRITORY_PALETTE};
        return -colors[(inst.flags>>OASIS_TERRITORY_COLOR_SHIFT)&7u];
    }
    const uint excluded=OASIS_INSTANCE_METRIC_BARK|OASIS_INSTANCE_FOREST_INSECTS|OASIS_INSTANCE_LOD_VEGETATION;
    [branch]if(forestGreen.x<=0.f||(inst.flags&OASIS_INSTANCE_FOREST)==0u||(inst.flags&excluded)!=0u)
        return float3(1.f,1.f,1.f);
    if((inst.flags&OASIS_INSTANCE_TERRITORY_CROWN)!=0u){
        const float value=.24f*pigment.x,hue=.15f*pigment.y;
        return max(.5f.xxx,1.f.xxx+forestGreen.x*float3(value+hue,value+.025f*pigment.y,value-hue*.8f));
    }
    const uint3 origin=asuint(inst.positionRadius.xyz);
    const uint seed=ForestGreenHash(origin.x^ForestGreenHash(origin.z^0xa511e9b3u)^ForestGreenHash(origin.y));
    const float brightness=2.f*ForestGreenUnit(seed^0x94d049bbu)-1.f;
    const float warmth=2.f*ForestGreenUnit(seed^0x85ebca6bu)-1.f;
    const float spread=.055f+.12f*ForestGreenUnit(seed^0xc2b2ae35u);
    const float3 q=(p-inst.positionRadius.xyz)/max(.01f,abs(inst.scale.x));
    // Independent phases, two nonparallel aperiodic-in-world directions.
    // Smooth branch-scale variation survives changing mesh recipes.
    const float phase1=6.2831853f*ForestGreenUnit(seed^0x27d4eb2fu);
    const float phase2=6.2831853f*ForestGreenUnit(seed^0x165667b1u);
    const float local=.62f*sin(dot(q,float3(.89f,1.17f,.71f))+phase1)+
                      .38f*sin(dot(q,float3(-1.81f,.63f,1.39f))+phase2);
    const float value=.24f*brightness+spread*local;
    const float hue=.15f*warmth+.065f*local;
    return max(.5f.xxx,1.f.xxx+forestGreen.x*float3(value+hue,value+.025f*warmth,value-hue*.8f));
}
float3 AuthorColor(Surface material,float3 base){
    base*=material.tintGamma.rgb;
    if(material.tintGamma.w!=1.f)base=pow(max(base,0.f),rcp(material.tintGamma.w));
    return base;
}
float3 ApplyForestTint(float3 base,float3 tint){
    return tint.x<0.f?lerp(base,-tint,.90f):base*tint;
}
float AuthorRoughness(Surface material,float roughness,float2 uv,bool explicitLod,float lod=0.f){
    if(material.roughnessOverride!=0xffffffffu){
        Texture2D<float4> map=ResourceDescriptorHeap[NonUniformResourceIndex(material.roughnessOverride)];
        SamplerState sampling=SamplerDescriptorHeap[0];
        const float2 coord=uv*material.overrideUv;
        roughness=explicitLod?map.SampleLevel(sampling,coord,lod).r:map.Sample(sampling,coord).r;
    }
    if(material.roughnessOverride!=0xffffffffu||material.roughnessBias!=0.f)
        return clamp(roughness+material.roughnessBias,.04f,1.f);
    return roughness;
}
float2 MaterialUV(Surface material,uint slot,float2 uv0,float2 uv1){TextureMapping m=material.mapping[slot];float2 uv=(m.rotationSet.z>.5?uv1:uv0)*m.offsetScale.zw;return float2(m.rotationSet.x*uv.x-m.rotationSet.y*uv.y,m.rotationSet.y*uv.x+m.rotationSet.x*uv.y)+m.offsetScale.xy;}
float4 SampleMaterial(uint descriptor,Surface material,uint slot,float2 uv0,float2 uv1){Texture2D<float4> image=ResourceDescriptorHeap[NonUniformResourceIndex(descriptor)];SamplerState sampleState=SamplerDescriptorHeap[NonUniformResourceIndex((uint)material.mapping[slot].rotationSet.w)];return image.Sample(sampleState,MaterialUV(material,slot,uv0,uv1));}
float4 SampleMaterialLevel(uint descriptor,Surface material,uint slot,float2 uv0,float2 uv1){Texture2D<float4> image=ResourceDescriptorHeap[NonUniformResourceIndex(descriptor)];SamplerState sampleState=SamplerDescriptorHeap[NonUniformResourceIndex((uint)material.mapping[slot].rotationSet.w)];return image.SampleLevel(sampleState,MaterialUV(material,slot,uv0,uv1),0);}
// Dedicated cut-source inclusion lanes preserve OMM on the remaining scene.
uint HardwareRayMask(uint logicalMask,bool cutActive){
    return logicalMask|(cutActive?0u:((logicalMask&1u)<<3u)|((logicalMask&4u)<<2u));
}
float2 SurfaceRayOpacity(Surface material,float2 uv0,float2 uv1){
    if(material.extra.y==0u)return float2(1,0);
    float alpha=material.opacity.x;
    if(material.albedo!=0xffffffffu)
        alpha*=SampleMaterialLevel(material.albedo,material,0,uv0,uv1).a;
    return float2(material.extra.y==1u?(alpha>=material.opacity.y?1:0):saturate(alpha),material.extra.y);
}
// Textured candidates only. The solar query can defer its triangle intrinsics
// until after material admission; other ray paths keep their existing entry.
float2 RayTexturedOpacity(uint mesh,Surface material,uint primitive,uint geometry,float2 barycentric){
    StructuredBuffer<uint> indices=ResourceDescriptorHeap[
        NonUniformResourceIndex(MeshResource(mesh,MeshIndices,Mg2Indices))];
    StructuredBuffer<Vertex> vertices=ResourceDescriptorHeap[
        NonUniformResourceIndex(MeshResource(mesh,MeshVertices,Mg2Vertices))];
    const MeshRange range=LoadMeshRange(mesh);
    const uint index=range.firstIndex+(primitive+(IsForestPage(mesh)?geometry:0u))*3u;
    Vertex a=vertices[indices[index]],b=vertices[indices[index+1]],c=vertices[indices[index+2]];
    const float3 weights=float3(1-barycentric.x-barycentric.y,barycentric);
    // Opacity samples only the albedo mapping's chosen UV set.
    const bool second=material.mapping[0].rotationSet.z>.5f;
    const float2 uv=(second?a.uv1:a.uv)*weights.x+
        (second?b.uv1:b.uv)*weights.y+(second?c.uv1:c.uv)*weights.z;
    return SurfaceRayOpacity(material,uv,uv);
}
float2 RayOpacity(uint instanceIndex,uint primitive,uint geometry,float2 barycentric){
    instanceIndex=RenderInstanceForRay(instanceIndex);
    StructuredBuffer<Surface> materials=ResourceDescriptorHeap[Materials];GpuInstance instance=LoadInstanceStable(instanceIndex);Surface material=materials[instance.material];
    if(material.extra.y==0)return float2(1,0);
    // Constant-opacity candidates need no triangle fetch, vertex loads or UV
    // interpolation. SurfaceRayOpacity already defines the same exact result.
    if(material.albedo==0xffffffffu)return SurfaceRayOpacity(material,0.f.xx,0.f.xx);
    return RayTexturedOpacity(instance.mesh,material,primitive,geometry,barycentric);
}


uint SkinOffset(uint mesh){
    StructuredBuffer<Deformation> bindings=ResourceDescriptorHeap[Deformations];
    return bindings[mesh].outputOffset;
}

uint LoadRayTriangle(uint instanceIndex,uint primitive,uint geometry,out Vertex a,out Vertex b,out Vertex c,bool relative=false){
    GpuInstance instance=LoadInstanceStable(RenderInstanceForRay(instanceIndex));
    StructuredBuffer<uint> indices=ResourceDescriptorHeap[
        NonUniformResourceIndex(MeshResource(instance.mesh,MeshIndices,Mg2Indices))];
    StructuredBuffer<Vertex> vertices=ResourceDescriptorHeap[
        NonUniformResourceIndex(MeshResource(instance.mesh,MeshVertices,Mg2Vertices))];
    const MeshRange range=LoadMeshRange(instance.mesh);
    const uint first=range.firstIndex+(primitive+(IsForestPage(instance.mesh)?geometry:0u))*3u;
    uint ia=indices[first],ib=indices[first+1],ic=indices[first+2];
    if(instance.flags&2) {
        StructuredBuffer<Vertex> deformed=ResourceDescriptorHeap[DynamicVertices];
        const uint offset=SkinOffset(instance.mesh);
        a=deformed[ia+offset];b=deformed[ib+offset];c=deformed[ic+offset];
    } else {
        a=vertices[ia];b=vertices[ib];c=vertices[ic];
    }
    const float uvScale=InstanceSurfaceUVScale(instance);
    a.uv*=uvScale;b.uv*=uvScale;c.uv*=uvScale;
    float3 scaleSign=sign(instance.scale.xyz)*max(abs(instance.scale.xyz),.000001);
    // Footprints and tangent frames use edge differences. Keep their
    // vertices relative to the instance so small triangles survive rounding.
    if(relative){
        a.position=Rotate(a.position*instance.scale.xyz,instance.rotation);
        b.position=Rotate(b.position*instance.scale.xyz,instance.rotation);
        c.position=Rotate(c.position*instance.scale.xyz,instance.rotation);
    }else{
        a.position=World(a.position,instance);b.position=World(b.position,instance);c.position=World(c.position,instance);
    }
    a.normal=Rotate(a.normal/scaleSign,instance.rotation);
    b.normal=Rotate(b.normal/scaleSign,instance.rotation);
    c.normal=Rotate(c.normal/scaleSign,instance.rotation);
    return instance.material;
}

uint RoomProbeCutVersion(){
    if(resourceAbi.w==0xffffffffu)return 0u;
    StructuredBuffer<uint4> state=ResourceDescriptorHeap[resourceAbi.w];
    return state[0].z;
}

float3 RoomDiffuseBounce(Light light,uint index,float3 position,float3 normal,float3 albedo,float metallic){
    const float3 fallback=RoomBounceFallback(light,position,normal,albedo,metallic);
    if(lightBvhLayout.y==0u||light.parameters.w!=1.f)return fallback;
    StructuredBuffer<RoomProbe> probes=ResourceDescriptorHeap[DomainResource(
        ResourceDomainLighting,LightingRoomProbes)];
    if(probes[index].cutVersion!=RoomProbeCutVersion())return fallback;
    const float3 offset=position-RoomProbeOrigin(light);
    const float probeDistance=length(offset);
    const float distance=probeDistance/max(light.positionRadius.w,0.0291262136f);
    const float3 towardSurface=offset/max(probeDistance,1.e-5f);
    float3 irradiance=0.f;
    float sum=0.f;
    [unroll]for(uint component=0;component<3u;++component){
        const uint lobe=2u*component+(normal[component]<0.f?1u:0u);
        const float3 axis=RoomProbeAxis(lobe);
        const float4 sample=probes[index].radianceDistance[lobe];
        const float moment=probes[index].secondMoment[lobe/4u][lobe%4u];
        const float excess=max(0.f,distance*max(0.f,dot(towardSurface,axis))-sample.w-.025f);
        const float variance=max(.002f,moment-sample.w*sample.w);
        const float visibility=variance/(variance+excess*excess);
        const float normalWeight=saturate(dot(normal,axis));
        irradiance+=sample.rgb*(normalWeight*visibility);
        sum+=normalWeight;
    }
    return albedo*(1.f-metallic)*irradiance/max(sum,1.e-4f);
}
