#include "GraphicsInternal.h"
#include "Fireflies.h"
#include "EarthAtlas.h"
#include "FaunaFlight.h"
#include "PlanetReception.h"
#include "../../shaders/debris_layout.hlsli"
#include <cmath>
#include <cstring>
#include <set>
#include <cstdio>

namespace OASIS {
void DiagnosticLine(const char*) noexcept;
bool RtxTimelineEnabled() noexcept;
bool EmptyCostEnabled() noexcept;
namespace {
float Halton(uint32_t index,uint32_t base){
    float sample=0.f,weight=1.f;
    for(;index;index/=base){
        weight/=float(base);
        sample+=weight*float(index%base);
    }
    return sample;
}
}
    void Graphics::Impl::Render(XRFrame& outputFrame,const GpuProducerCoordinator& coordinator){
        if(!active)return;
        if(outputFrame.input.organicTubeMode==2u){RenderOrganicTube(outputFrame);return;}
        const bool startupTrace=frameNumber<32u;
        auto startupFences=[&](const char* phase){
            if(!startupTrace)return;
            char line[512];
            std::snprintf(line,sizeof(line),
                "gpu_startup phase=%s xr=%llu render=%llu direct=%llu/%llu compute=%llu/%llu copy=%llu/%llu\r\n",
                phase,static_cast<unsigned long long>(outputFrame.input.frameId),static_cast<unsigned long long>(frameNumber),
                static_cast<unsigned long long>(direct.fence->GetCompletedValue()),static_cast<unsigned long long>(direct.serial),
                static_cast<unsigned long long>(compute.fence->GetCompletedValue()),static_cast<unsigned long long>(compute.serial),
                static_cast<unsigned long long>(copy.fence->GetCompletedValue()),static_cast<unsigned long long>(copy.serial));
            DiagnosticLine(line);
        };
        startupFences("begin");
        // Lightweight BETA trace: no full profiling session and no synchronous GPU wait.
        const bool basaltTiming=cutDustOnly&&(frameNumber%36u==0u||
            (outputFrame.laserCut&&frameNumber%6u==0u)||(cutLampStrokeOpen&&!outputFrame.laserHeld)||
            cutLampSnapshotPending||cutLampRetirementPending);
        const bool smokeTiming=outputFrame.input.smoke&&gpuTimestampTiming&&frameNumber%37u==0u;
        const bool measureRender=smokeTiming||developerMode||dlssDiagnosticEnabled||sphereBaselineTiming||depthDiagnosticEnabled||basaltTiming;
        // CPU clocks remain active; no query heaps, EndQuery, ResolveQueryData
        // or timing-tail command lists when the timestamp experiment is off.
        const bool measureGpu=measureRender&&gpuTimestampTiming;
        const int64_t cpuRenderStart=measureRender?QpcCounter():0;
        forestStatus.traceRenderFrame=outputFrame.input.frameId;
        forestStatus.traceResidentMs=forestStatus.traceForestMs=forestStatus.traceRayMs=forestStatus.traceGraphMs=0.f;
        forestStatus.traceForestPublishMs=forestStatus.traceForestRetireMs=forestStatus.traceForestRequestMs=0.f;
        forestStatus.traceForestRayDirty=forestStatus.traceForestRayCompared=forestStatus.traceForestShadowDirty=0;
        forestStatus.tracePtlasDirtyPartitions=forestStatus.tracePtlasLeaseRelocations=0;
        forestStatus.traceSceneInstances=0;
        forestStatus.traceResidentBuckets=forestStatus.traceShadowSlots=0;
        forestStatus.traceHudTick=false;
        const auto traceClock=[&]{return measureRender?QpcCounter():int64_t(0);};
        const auto traceMs=[](int64_t start){return start?float(1000.*QpcSeconds(QpcCounter()-start)):0.f;};
        if(measureGpu){
            if(!timerInitialized){
                timerInitialized=true;
                D3D12_FEATURE_DATA_D3D12_OPTIONS3 options{};
                const bool copyTiming=SUCCEEDED(device->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS3,&options,sizeof(options)))&&options.CopyQueueTimestampQueriesSupported;
                std::array<QueueState*,GraphQueueCount> queues{&copy,&compute,&direct};
                for(uint32_t q=0;q<GraphQueueCount;++q){
                    if(q==QI(GraphQueue::Copy)&&!copyTiming)continue;
                    auto& t=timerQueues[q];
                    if(FAILED(queues[q]->queue->GetTimestampFrequency(&t.frequency))||!t.frequency)continue;
                    t.calibrationValid=SUCCEEDED(queues[q]->queue->GetClockCalibration(&t.calibrationGpu,&t.calibrationQpc));
                    D3D12_QUERY_HEAP_DESC heap{};
                    heap.Type=q==QI(GraphQueue::Copy)?D3D12_QUERY_HEAP_TYPE_COPY_QUEUE_TIMESTAMP:D3D12_QUERY_HEAP_TYPE_TIMESTAMP;
                    heap.Count=GpuBatchTimer::Slots*GpuBatchTimer::QueriesPerSlot;
                    if(FAILED(device->CreateQueryHeap(&heap,IID_PPV_ARGS(&t.queries))))continue;
                    D3D12_HEAP_PROPERTIES properties{};properties.Type=D3D12_HEAP_TYPE_READBACK;
                    D3D12_RESOURCE_DESC buffer{};
                    buffer.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;
                    buffer.Width=UINT64(heap.Count)*sizeof(UINT64);
                    buffer.Height=1;buffer.DepthOrArraySize=1;buffer.MipLevels=1;
                    buffer.SampleDesc.Count=1;buffer.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
                    if(FAILED(device->CreateCommittedResource(&properties,D3D12_HEAP_FLAG_NONE,&buffer,
                        D3D12_RESOURCE_STATE_COPY_DEST,nullptr,IID_PPV_ARGS(&t.readback))))t.queries.Reset();
                }
            }
            CollectGpuTimings();
        }
        if(outputFrame.viewCount!=viewCount||!outputFrame.viewCount||outputFrame.viewCount>MaxViews)Fail("XR view topology changed after Graphics configuration");
        if(outputFrame.color>=xrRTV.size()||outputFrame.depth>=xrDSV.size())Fail("Output image index out of range");
        publicationCatalog.Clear();publications.clear();descriptorAllocator.BeginRecording();managedMemory.BeginFrame();CollectManaged();residency.Begin();vramCache.RequireActive();
        auto& f=*active;
        auto& xr=outputFrame;
        renderSphere=0u;
        const bool sphereProxy=false;
        const bool campusVisible=!sphereProxy&&renderSphere==0u;
        const GpuSceneCache* tileCatalog=nullptr;
        const auto fetchTileCatalog=[&]{
            return contributions.residentTiles?contributions.residentTiles(contributions.context):nullptr;
        };
        const auto prepareForest=[&](bool visible){
            const auto start=traceClock();
            PrepareForestPages(f,xr,tileCatalog,visible);
            forestStatus.traceForestMs=traceMs(start);
        };
        for(auto* domain:domainRegistry)domain->BeginFrame(outputFrame.input.frameId);
        auto endDomains=[&]{for(auto* domain:domainRegistry)domain->EndFrame();managedMemory.EndFrame(SubmittedFences());descriptorAllocator.EndRecording(SubmittedFences());};
        for(auto* domain:domainRegistry){auto publication=domain->Publish();if(!publication)continue;if(publication.groups.empty()||publication.domain!=domain->Identity()||!domain->ValidatePublication(publication))Fail("GPU domain rejected its own publication");DescribePublication(publication);publications.push_back({nullptr,domain,std::move(publication)});domain->BindPublication(publications.back().publication);}
        auto releasePublications=[&](bool immediateSignal){
            for(auto& bound:publications){
                if(!bound.stream)continue;auto& publication=bound.publication;
                if(immediateSignal&&publication.consumerFence&&publication.consumerValue){
                    if(bound.deferred){
                        if(!coordinator.finishFallback)Fail("Deferred GPU producer cancellation without worker join");
                        coordinator.finishFallback();
                    }

                    ReturnUnusedPublication(publication);
                }
                bound.stream->Release(publication);bound.stream=nullptr;bound.publication={};
            }
        };
        for(auto* stream:streams){
            auto* domain=FindDomain(stream->Domain());if(!domain)Fail("GPU stream domain is not registered");
            auto reserved=std::find_if(reservedStreams.begin(),reservedStreams.end(),[&](const auto& r){return r.stream==stream;});
            GpuPublication publication;
            const bool deferred=reserved!=reservedStreams.end();
            if(deferred){publication=std::move(reserved->publication);reserved->stream=nullptr;}
            else {


                if(coordinator.finishFallback)coordinator.finishFallback();
                publication=stream->Acquire();
            }


            if(!publication){continue;}
            if(publication.groups.empty())Fail("GPU publication missing resource groups");if(publication.domain!=stream->Domain())Fail("GPU publication changed stream domain");if(!publication.producerFence||!publication.producerValue||!publication.consumerFence||!publication.consumerValue)Fail("GPU stream publication missing producer/consumer fence");if(!domain->ValidatePublication(publication))Fail("GPU publication rejected by domain contract");
            DescribePublication(publication);publications.push_back({stream,domain,std::move(publication),deferred});domain->BindPublication(publications.back().publication);
        }
        const bool paired=sphereCount>1u&&!sphereObjectOffsets.empty();
        const bool dense=paired&&DenseSphereField();

        // V1: all geometry, camera poses and interactions are already native.
        // Only the analytic sun moves. No per-body catalogue or frame rebase.
        solarBodies.reset();
        nativeSphere=0u;
        outputFrame.sphereNative=0u;
        outputFrame.sphereRepresentation=SphereRepresentation::Geometry;
        outputFrame.sphereLevels.fill(SphereRepresentation::Hidden);
        outputFrame.sphereLevels[0]=SphereRepresentation::Geometry;
        PublishFrameObjects(f);
        const double lightTime=xr.input.skyTime>=0.?xr.input.skyTime:xr.input.solarTime;
        auto atmosphere=SphereAtmosphere(0u);
        if(solarSystem){atmosphere.radius=0.f;atmosphere.density=0.f;atmosphere.membrane=false;}
        // The orbital sun cannot be assumed above the flat territorial datum.
        // Review uses an explicit overhead source with the same angular size
        // and centre irradiance as the analytic source.
        const bool reviewSun=solarSystem&&atmosphere.mg2ReviewSun;
        const float reviewDistance=40000.f;
        const bool betaSky=solarSystem&&atmosphere.betaDayNight;
        const float sunScale=reviewSun?reviewDistance/OasisOrbitRadius:betaSky?BetaSunDistance/OasisOrbitRadius:1.f;
        const float sunPower=SunPower*sunScale*sunScale;
        const float sunRadius=betaSky&&!reviewSun?BetaSunDistance*.00465f:SunRadius*sunScale;
        const float sunRange=reviewSun?reviewDistance+15000.f:betaSky?BetaSunDistance*1.8f:SunLightRange;
        // BETA's apparent sun is 100 km away. Its origin and frame must
        // follow the local tangent sky on Earth, not the Montreal campus.
        const bool earthSky=betaSky&&xr.input.earthSurface&&!reviewSun;
        const auto skyCenter=earthSky?xr.input.head.p:atmosphere.center;
        const auto radial=xr.input.radialAir;
        const WorldPoint skyUp=earthSky?WorldPoint{radial.x,radial.y,radial.z}:WorldPoint{0,1,0};
        XMFLOAT3 sun=reviewSun?Add(atmosphere.center,{0.f,reviewDistance,0.f}):
            solarSystem?SkySunPosition(atmosphere.center,betaSky?xr.input.skyTime:-1.,xr.input.solarTime):XMFLOAT3{};
        if(earthSky){
            const auto east=EarthGeo::LongitudeEast(EarthGeo::Geographic(skyUp).lon);
            const WorldPoint north{east.y*skyUp.z-east.z*skyUp.y,east.z*skyUp.x-east.x*skyUp.z,east.x*skyUp.y-east.y*skyUp.x};
            auto local=BetaSunPosition({},lightTime);
            // At validation noon use the local meridian, so the sun remains
            // above the horizon when flying to a different part of Earth.
            if(xr.input.smokeAxes[1].w>0.f&&atmosphere.skyMode==1.f){
                const float s=BetaSunDistance/std::sqrt(1.f+.88f*.88f);
                local={0.f,s,.88f*s};
            }
            // Barren-biome artistic daylight: retain night/twilight and azimuth,
            // soften high noon into oblique, readable light without changing relief.
            if(xr.input.earthBarrenKind&&local.y>BetaSunDistance*.42f){
                const auto physicalSun=local;
                const float horizontal=std::sqrt(local.x*local.x+local.z*local.z);
                const float target=BetaSunDistance*std::sqrt(1.f-.42f*.42f);
                if(horizontal>1.f){local.x*=target/horizontal;local.z*=target/horizontal;}
                else {local.x=target;local.z=0.f;}
                local.y=BetaSunDistance*.42f;
                // In orbit a change of the sub-camera biome cannot move the sun.
                const float air=std::exp(-std::max(0.f,radial.w)/2400.f);
                local=Add(physicalSun,Scale(Sub(local,physicalSun),air));
            }
            const auto d=east*local.x+skyUp*local.y+north*local.z;
            sun=Add(skyCenter,{float(d.x),float(d.y),float(d.z)});
        }
        const auto sceneSun=sun;
        const auto sunOffset=Sub(sun,skyCenter);
        const float elevation=betaSky?float(EarthGeo::Dot({sunOffset.x,sunOffset.y,sunOffset.z},skyUp))/std::max(1.f,Length(sunOffset)):1.f;
        const auto smooth=[](float a,float b,float value){const float t=std::clamp((value-a)/(b-a),0.f,1.f);return t*t*(3.f-2.f*t);};
        // Disable the actual global light below the terrain horizon. Allow
        // an unlit interval before/after the faint, opposite night moon.
        const float daylight=betaSky?smooth(0.f,.045f,elevation):1.f;
        const float moon=betaSky&&!xr.input.skyMoonless?smooth(.1045f,.309f,-elevation):0.f;
        const float twilight=betaSky?.035f*smooth(-.309f,0.f,elevation)*(1.f-daylight):0.f;
        const float skyAmbient=daylight+twilight+.003f*moon;
        if(betaSky)xr.orbitSky={float(std::fmod(12.+24.*std::max(0.,lightTime)/BetaSkyPeriod,24.)),
            XMConvertToDegrees(std::asin(std::clamp(elevation,-1.f,1.f))),daylight,moon};
        const float lunarTint=std::clamp(atmosphere.moonTint,0.f,1.f);
        // Same direction as the visible disc in CompositeMoon, one global light at a time.
        const auto lunarPosition=Sub(Scale(betaSky?skyCenter:SpectacleCenter,2.f),sceneSun);
        const XMFLOAT3 lunarColor{.82f-.19f*lunarTint,.84f+.025f*lunarTint,.87f+.13f*lunarTint};
        const float lunarPower=sunPower*.00001f*moon;
        const bool solarLightActive=!betaSky||elevation>0.f;
        auto& membrane=RenderMembrane();
        auto& debris=RenderDebris();
        xr.sphereRepresentation=SphereRepresentation::Geometry;
        const bool visibleSphere=true;
        // Local contributors can draw over the cosmos, but an off-screen
        // contributor must not turn on the native scene graph.
        bool snapshotVisible=f.snapshotCount!=0;
        if(sphereProxy&&solarBodies){
            snapshotVisible=std::any_of(f.objects,f.objects+f.snapshotCount,[&](const GpuInstance& object){
                if(object.flags&(DeformedObject|ShuttleSpeedDust))return true;
                const auto sphere=InstanceCameraSphere(object,object.mesh);
                for(uint32_t eye=0;eye<xr.viewCount;++eye)
                    if(SphereIntersectsView(XMLoadFloat4x4(&xr.vp[eye]),
                        {sphere.x,sphere.y,sphere.z},sphere.w+.05f,true))return true;
                return false;
            });
        }
        const bool coreSceneWork=bool(continentalForest)||snapshotVisible||
            (!sphereProxy&&(f.cpuCount!=0||!meshDomain->Bindings().empty()));
        const bool proxyOnly=sphereProxy&&!coreSceneWork;
        const auto timingPath=coreSceneWork?TimingPath::Native:TimingPath::Sky;
        if(dense||buildingRevision||solarSystem){
            std::optional<SceneLight> globalSun;
            if(renderSphere!=0u||sphereProxy)
                std::erase_if(visualFrame.lights,[](const SceneLight& light){return (light.flags&BuildingLightFlag)!=0u;});
            if(buildingRevision)
                std::erase_if(visualFrame.lights,[](const SceneLight& light){return light.id==0x70000001u;});
            if(coreSceneWork){
                if(solarSystem&&solarLightActive){
                    SceneLight light{};
                    light.position=sceneSun;light.radius=sunRange;light.color=SunColor;light.power=sunPower*daylight;
                    light.id=0x70000000u;light.flags=sphereProxy?0u:1u|4u;
                    globalSun=light;
                }else if(betaSky&&moon>0.f){
                    SceneLight light{};
                    light.position=lunarPosition;light.radius=sunRange;light.color=lunarColor;light.power=lunarPower;
                    light.id=0x70000002u;light.flags=1u|4u;
                    globalSun=light;
                }else if(!solarSystem){
                    if(buildingRevision){
                        SceneLight sun{};
                        sun.direction=Unit({.52f,-.74f,.40f});
                        sun.color=SunColor;sun.power=2.1f;sun.flags=1u|2u|4u;
                        sun.id=0x70000000u;
                        globalSun=sun;
                    }else
                        visualFrame.lights.push_back(SpectacleLight(renderSphere,xr.input.head.p,f.simulationTime));
                }
            }
            visualFrame.lightCount=uint32_t(visualFrame.lights.size());
            PrepareLights(f,visualFrame,globalSun);
        }
        f.instanceCount=meshDomain->TotalInstances();
        if(coreSceneWork) {
            EnsureInstances(f,sceneCache.StaticCount()+f.snapshotCount,f.cpuCount,f.instanceCount);
            EnsureLightBuffers(f);

        }
        tileCatalog=fetchTileCatalog();
        const auto residentTraceStart=traceClock();
        auto residentBatches=PrepareResidentBatches(f,tileCatalog,xr,coreSceneWork,campusVisible);
        forestStatus.traceResidentMs=traceMs(residentTraceStart);
        auto& tileBatchDispatch=residentBatches.tileBatchDispatch;
        auto& opaqueRuns=residentBatches.opaqueRuns;
        auto& residentBuckets=residentBatches.residentBuckets;
        const uint32_t tileBatchBlocks=residentBatches.tileBatchBlocks;
        // One workgroup belongs to exactly one bucket: preserve wave reservations
        // and stable ordered scans while decoupling dispatches from bucket count.
        // Mark and emit share their work table. Use the existing frame transfer
        // arena, whose pages remain alive until the frame fences retire.
        struct ResidentWorkRange {uint32_t first{},groups{};};
        std::array<ResidentWorkRange,5> residentWorkRanges{};
        uint32_t residentCompactionDispatches=0;
        uint32_t residentCacheHits=0,residentCacheMisses=0;
        uint32_t residentPsoSets=0,residentIndirectCalls=0;
        float residentRecordMs=0.f;
        uint32_t residentWorkDescriptor=Invalid;
        if(prismProfile!=6u&&!residentBuckets.empty()){
            constexpr uint32_t workWords=6u;
            std::vector<uint32_t> work;
            for(uint32_t stage=0;stage<residentWorkRanges.size();++stage){
                auto& range=residentWorkRanges[stage];
                range.first=uint32_t(work.size()/workWords);
                for(uint32_t i=0;i<residentBuckets.size();++i){
                    const auto& bucket=residentBuckets[i];
                    if((stage==4u)==(bucket.ordered!=0u))continue;
                    const uint32_t groups=stage==0u?uint32_t((uint64_t(bucket.count)+63u)/64u):
                        stage==1u?bucket.blockCount:stage==2u?bucket.superCount:
                        stage==3u?uint32_t((uint64_t(bucket.blockCount)+63u)/64u):
                        uint32_t((uint64_t(bucket.count)+1023u)/1024u);
                    if(uint64_t(work.size())+uint64_t(groups)*workWords>UINT32_MAX)
                        Fail("Resident work table exceeds 32-bit SRV capacity");
                    for(uint32_t group=0;group<groups;++group){
                        work.push_back(bucket.first);work.push_back(bucket.count);
                        work.push_back(bucket.blockFirst);
                        work.push_back(uint32_t(opaqueRuns.size())+i);
                        work.push_back(group);
                        work.push_back(tileBatchBlocks+bucket.superFirst);
                    }
                    range.groups+=groups;
                }
            }
            if(!work.empty()){
                const auto slice=StageFrameTransfer(f,UINT64(work.size())*sizeof(uint32_t));
                std::memcpy(slice.data,work.data(),work.size()*sizeof(uint32_t));
                f.residentWorkSRV=Srv(slice.resource,uint32_t(work.size()),sizeof(uint32_t),
                    f.residentWorkSRV,slice.offset/sizeof(uint32_t));
                residentWorkDescriptor=Physical(f.residentWorkSRV);
            }
        }
        prepareForest(coreSceneWork&&campusVisible);
        if(startupTrace){
            uint64_t candidates=0;for(const auto& bucket:residentBuckets)candidates+=bucket.count;
            char line[512];
            std::snprintf(line,sizeof(line),
                "gpu_startup_resident xr=%llu render=%llu tiles=%zu visible_tiles=%zu cpu_instances=%u buckets=%zu candidates=%llu mg2_raster=%u inside=%u pos=%.3f,%.3f,%.3f\r\n",
                static_cast<unsigned long long>(outputFrame.input.frameId),static_cast<unsigned long long>(frameNumber),
                (tileCatalog?tileCatalog->ResidentTiles().size():0u),
                tileBatchDispatch.size(),f.cpuCount,residentBuckets.size(),
                static_cast<unsigned long long>(candidates),unsigned(bool(f.forestRaster)),unsigned(xr.input.insideSphere),
                xr.input.head.p.x,xr.input.head.p.y,xr.input.head.p.z);
            DiagnosticLine(line);
        }
        uint32_t forestDrawClusters=0;
        std::array<uint32_t,7> residentSample{};
        const uint64_t forestDrawFrame=f.forestDrawFrame;
        if(forestDrawFrame){
            const D3D12_RANGE read{0,sizeof(residentSample)},empty{};
            void* data=nullptr;
            Hr(f.forestDrawReadback->Map(0,&read,&data),"forest draw sample");
            std::memcpy(residentSample.data(),data,sizeof(residentSample));
            forestDrawClusters=residentSample[0];
            f.forestDrawReadback->Unmap(0,&empty);
            f.forestDrawFrame=0;
        }
        uint8_t forestRayRouteSample=0;
        if(f.forestRayProofPending){
            const D3D12_RANGE read{0,sizeof(D3D12_RAYTRACING_INSTANCE_DESC)+sizeof(UINT64)},empty{};
            void* data=nullptr;
            forestRayRouteSample=2;
            if(SUCCEEDED(f.forestRayProofReadback->Map(0,&read,&data))&&data){
                D3D12_RAYTRACING_INSTANCE_DESC desc{};
                std::memcpy(&desc,data,sizeof(desc));
                UINT64 expected{};
                std::memcpy(&expected,static_cast<const std::byte*>(data)+sizeof(desc),sizeof(expected));
                f.forestRayProofReadback->Unmap(0,&empty);
                if(f.forestTlas&&desc.InstanceMask&&expected&&
                   desc.AccelerationStructure==expected&&
                   expected%D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BYTE_ALIGNMENT==0)
                    forestRayRouteSample=1;
            }
            f.forestRayProofPending=false;
        }
        const bool sampleForest=prismProfile!=6u&&scenePassTiming&&(f.forestRaster||prismSceneMask!=0u)&&!tileBatchDispatch.empty()&&frameNumber%72u==0;
        if(sampleForest&&!f.forestDrawReadback)f.forestDrawReadback=Host(sizeof(residentSample),D3D12_HEAP_TYPE_READBACK);
        EnsureStreamControl(f,uint32_t(meshDomain->Bindings().size()));uint32_t frameSlot=uint32_t(&f-frames.data());auto pendingStatic=sceneCache.Pending(frameSlot);const bool copyStatic=coreSceneWork&&!pendingStatic.empty();
        const bool allowDxr=diagnosticDxrEnabled;
        if(!allowDxr){f.rayInstanceCount=0;f.rayMapBuild=false;if(coreSceneWork)EnsureFrameInstanceCapacity(f,1u);}
        // Mask changes are diagnostic-only. Rebuild each frame slot's ray descriptors
        // before it can consume a different category set; keep memory leases intact.
        const uint32_t lodRayMask=(prismSceneMask&16u)?(prismSceneMask&15u):15u;
        if(allowDxr&&coreSceneWork&&f.lodRayMask!=lodRayMask){
            f.tlasBuilt=false;f.forestRayReset=true;
        }
        const auto rayTraceStart=traceClock();
        auto rayFrame=coreSceneWork&&allowDxr?PrepareRayScene(f,tileCatalog,frameSlot,campusVisible):RayFrameData{};
        forestStatus.traceRayMs=traceMs(rayTraceStart);
        auto& rayTileAcks=rayFrame.acks;
        // Sparse diagnostic; report the actual summary work, not a second
        // reference traversal of the territory.
        if(tileCatalog&&frameNumber%72u==0u){
            char line[384];
            std::snprintf(line,sizeof(line),
                "mg2_a12 render=%llu tiles=%zu resident_slots=%llu material_keys=%zu deformation_keys=%zu ray_ack_tiles=%zu summary_tile_walks=0 ray_ack_extra_walks=0\r\n",
                static_cast<unsigned long long>(frameNumber),tileCatalog->ResidentTiles().size(),
                static_cast<unsigned long long>(tileCatalog->ResidentSlotCount()),
                tileCatalog->ResidentMaterials(campusVisible).size(),
                tileCatalog->ResidentDeformableMeshes().size(),rayTileAcks.size());
            DiagnosticLine(line);
        }
        const auto& rayCpuDirty=rayFrame.cpuDirty;
        const bool rayDirty=rayFrame.dirty;
        if(coreSceneWork||!publications.empty()){
            if(!PrepareResidency(xr,f,coreSceneWork,campusVisible)){outputFrame.presentationFailure=XRFrameFailure::SceneResidency;releasePublications(true);publications.clear();endDomains();return;}
        }else{
            std::fill(visibleMaterialBits.begin(),visibleMaterialBits.end(),0);requiredResidencyPages.clear();
        }
        // Native geometry is always OASIS; nativeSphere is fixed to zero.
        // Track actual OpenXR pose discontinuities without a removed LOD handoff.
        const bool trackingChanged=xr.input.trackingRevision!=lastTrackingRevision||xr.immersionRevision!=lastImmersionRevision;
        const bool displayGap=lastDisplayTime&&xr.displayTime-lastDisplayTime>xr.displayPeriod*2;
        if(trackingChanged||displayGap)historyReady=false;
        lastTrackingRevision=xr.input.trackingRevision;lastImmersionRevision=xr.immersionRevision;
        lastDisplayTime=xr.displayTime;

        const bool dlssUsable=dlss.available&&MsaaSamples==1u&&xr.viewCount==2u&&
            coreSceneWork&&f.instanceCount==f.cpuCount&&f.snapshotCount==0u&&
            f.residentCount==0u&&dynamicMeshes.empty()&&staticTransparent.empty();
        const bool useDlss=dlssUsable&&dlss.initialized&&dlss.requested>0.f;
        const bool useFxaa=aaMode&&MsaaSamples==1u&&!useDlss&&!sphereProxy;
        const bool ambientReflections=!allowDxr||reflectionMode==SceneReflections::Ambient;
        const bool selectiveReflections=reflectionMode==SceneReflections::Selective;
        if(useDlss!=dlss.historyReady||!xr.tracked)historyReady=false;
        const uint32_t nextWidth=useDlss?std::clamp(uint32_t(std::lround(float(width)*dlss.requested)),
                                                   dlss.minimum.x,dlss.maximum.x):width;
        const uint32_t nextHeight=useDlss?std::clamp(uint32_t(std::lround(float(height)*dlss.requested)),
                                                    dlss.minimum.y,dlss.maximum.y):height;
        if(renderWidth!=nextWidth||renderHeight!=nextHeight)historyReady=false;
        renderWidth=nextWidth;
        renderHeight=nextHeight;
        renderMips=std::bit_width(std::max(renderWidth,renderHeight));
        const bool resetDlssHistory=trackingChanged||!dlss.historyReady||
            dlss.lastRenderSize.x!=renderWidth||dlss.lastRenderSize.y!=renderHeight;
        const uint32_t reflectionProfile=selectiveReflections?1u:3u;
        uint32_t output=uint32_t(frameNumber&1),previous=1-output;
        auto* shadingRateImage=peripheralShading==PeripheralShading::Auto&&
            coreSceneWork&&xr.tracked&&xr.viewCount==2u&&MsaaSamples==1?
            vrsImage.resource.Get():nullptr;
        const bool refreshVrs=shadingRateImage&&(!vrsImageReady||
            vrsWidth!=renderWidth||vrsHeight!=renderHeight||
            std::memcmp(vrsFov.data(),xr.fov.data(),sizeof(vrsFov))!=0);
        auto bindVrs=[shadingRateImage](ID3D12GraphicsCommandList7* l,bool fullRate=false){
            if(!shadingRateImage)return;
            if(fullRate){
                l->RSSetShadingRateImage(nullptr);
                constexpr D3D12_SHADING_RATE_COMBINER full[]{
                    D3D12_SHADING_RATE_COMBINER_PASSTHROUGH,D3D12_SHADING_RATE_COMBINER_PASSTHROUGH};
                l->RSSetShadingRate(D3D12_SHADING_RATE_1X1,full);
                return;
            }
            constexpr D3D12_SHADING_RATE_COMBINER combiners[]{
                D3D12_SHADING_RATE_COMBINER_PASSTHROUGH,
                D3D12_SHADING_RATE_COMBINER_OVERRIDE};
            l->RSSetShadingRate(D3D12_SHADING_RATE_1X1,combiners);
            l->RSSetShadingRateImage(shadingRateImage);
        };
        const auto prismCameraVisible=[&](uint32_t flags){
            const uint32_t category=OASIS_PRISM_CATEGORY(flags);
            return OASIS_PRISM_VISIBLE(prismSceneMask,category);
        };
        const bool forestExterior=solarSystem&&atmosphere.forestAtmosphere&&xr.input.forestExterior&&!xr.input.earthBareTerrain;
        std::array<XMFLOAT4,Fireflies::Count> glowingFireflies{};uint32_t glowingCount=0;
        const float heightAboveGround=xr.input.head.p.y-xr.input.forestGroundY;
        const bool fireflyNight=betaSky&&forestExterior&&!solarLightActive&&atmosphere.fireflyPower>0.f&&heightAboveGround>=0.f&&heightAboveGround<=Fireflies::MaxViewerHeight;
        if(fireflyNight&&xr.input.fireflyFlightsPrepared){
            for(unsigned i=0;i<Fireflies::Count;++i){
                XMFLOAT4 flight=xr.input.fireflyFlights[i];
                if(std::abs(flight.w)<=.0001f)continue;
                flight.w*=atmosphere.fireflyPower;glowingFireflies[glowingCount++]=flight;
                MicroLight light{};light.position={flight.x,flight.y,flight.z};
                light.color=flight.w<0.f?XMFLOAT3{.66f,.025f,1.f}:XMFLOAT3{.035f,.36f,1.f};
                light.power=.045f*std::abs(flight.w);light.family=MicroFamily::Firefly;
                light.emitterRadius=.025f; // bounded wet-surface highlight, not a pinprick
                // Contacts are offset toward the viewer. Aim the broad lobe
                // back into the vegetation, not toward the player's eyes.
                light.direction=Unit(Sub(light.position,xr.input.head.p));
                light.outerCos=-.15f;light.innerCos=.65f;
                visualFrame.microLights.push_back(light);
            }
        }
        // Compact only contributors enabled by their family. No global light
        // list, shadow atlas, cluster rebuild, or per-emitter scene geometry.
        std::array<MicroLight,MicroLightCapacity> activeMicro{};uint32_t microCount=0;
        XMFLOAT3 microLow{},microHigh{};
        bool microDxrWanted=false;
        if(coreSceneWork)for(auto light:visualFrame.microLights){
            const auto family=uint32_t(light.family);
            if(family>=microModes.size()||microModes[family]==0u||!(light.range>0.f))continue;
            light.power*=family==0u?atmosphere.microFireflyGain:family==1u?atmosphere.microVehicleGain:1.f;
            if(family==0u)light.range=atmosphere.microFireflyRange;
            else if(family==1u)light.range=atmosphere.microTailRange;
            if(!(light.power>0.f))continue;
            if(microCount>=MicroLightCapacity)Fail("MicroLight batch capacity exceeded");
            const auto p=light.position;const float r=light.range;
            if(!microCount){microLow={p.x-r,p.y-r,p.z-r};microHigh={p.x+r,p.y+r,p.z+r};}
            else{microLow={std::min(microLow.x,p.x-r),std::min(microLow.y,p.y-r),std::min(microLow.z,p.z-r)};microHigh={std::max(microHigh.x,p.x+r),std::max(microHigh.y,p.y+r),std::max(microHigh.z,p.z+r)};}
            microDxrWanted|=microModes[family]==2u;
            activeMicro[microCount++]=light;
        }
        const bool drawForestInsects=forestExterior&&atmosphere.forestInsects>0.f&&(!betaSky||elevation>0.f);
        uint32_t staticCount=sceneCache.StaticCount();f.transparentCount=0;bool hasReflections=false;
        if(coreSceneWork){
            auto alpha=[&](uint32_t index,uint32_t mesh,const auto& p){
                f.transparent[f.transparentCount++]={index,mesh,{p.x,p.y,p.z}};
            };
            if(!sphereProxy)for(uint32_t index:staticTransparent){
                const auto& instance=CpuInstance(f,index);
                if(prismCameraVisible(instance.flags))alpha(index,instance.mesh,instance.positionRadius);
            }
            hasReflections=!sphereProxy&&staticReflectionCandidates[reflectionProfile];
            for(uint32_t i=0;i<f.dynamicCount;i++){const auto& object=f.objects[i];
                if(i<f.snapshotCount&&(object.flags&AlphaBlendObject)&&prismCameraVisible(object.flags)&&
                   ((object.flags&OASIS_INSTANCE_FOREST_INSECTS)==0u||!betaSky||drawForestInsects))
                {
                    auto center=object.positionRadius;
                    center.x+=object.positionLow.x;center.y+=object.positionLow.y;center.z+=object.positionLow.z;
                    alpha(staticCount+i,object.mesh,center);
                }
                if(!sphereProxy&&!(object.flags&128u)&&!hasReflections&&object.material<surfaceData.size())
                    hasReflections=SurfaceMayReflect(surfaceData[object.material],reflectionProfile);
            }
            if(!sphereProxy)for(const auto& batch:tileBatchDispatch){
                uint32_t first=batch.first;
                for(const auto& object:batch.tile->objects){
                    if(object.enabled&&(object.flags&AlphaBlendObject)&&prismCameraVisible(object.flags)&&
                       ((object.flags&OASIS_INSTANCE_FOREST_INSECTS)==0u||drawForestInsects)){
                        bool visible=true;
                        if(object.flags&BuildingObject){
                            visible=false;
                            if(renderSphere==0u){
                                const auto sphere=InstanceCameraSphere(ConvertResidentBase(object),object.mesh);
                                const XMFLOAT3 center{sphere.x,sphere.y,sphere.z};
                                const float radius=sphere.w+0.00291262136f;
                                for(uint32_t eye=0;eye<xr.viewCount&&!visible;++eye)
                                    visible=SphereIntersectsView(XMLoadFloat4x4(&xr.vp[eye]),center,radius,true);
                            }
                        }
                        if(visible)alpha(first,object.mesh,object.position);
                    }
                    ++first;
                }
            }
            if(!sphereProxy&&!hasReflections)
                for(const auto& batch:tileBatchDispatch){
                    for(const auto& [material,count]:batch.tile->materialCounts){
                        if(!count)continue;
                        if(material>=surfaceData.size())
                            Fail("Resident tile reflection material out of range");
                        if(SurfaceMayReflect(surfaceData[material],reflectionProfile)){
                            hasReflections=true;break;
                        }
                    }
                    if(hasReflections)break;
                }
            if(!sphereProxy&&!hasReflections)for(uint32_t material:contributions.streamMaterials){if(material>=surfaceData.size()){hasReflections=true;break;}if(SurfaceMayReflect(surfaceData[material],reflectionProfile)){hasReflections=true;break;}}


            if(!sphereProxy&&!hasReflections&&!meshDomain->Bindings().empty()&&contributions.streamMaterials.empty())hasReflections=true;
        }else{
            hasReflections=false;historyReady=false;
        }
        const UINT64 completedImpactFence=direct.fence->GetCompletedValue();
        for(auto& frame:frames){
            if(!frame.cutImpactReadbackFence||frame.cutImpactReadbackFence>completedImpactFence)continue;
            frame.cutImpactReadbackFence=0;
            const uint32_t owner=frame.cutImpactReadbackOwner;
            if(frame.cutImpactReadbackEpoch!=cutFlightEpoch[owner])continue;
            const D3D12_RANGE read{0,sizeof(uint32_t)};
            const D3D12_RANGE noWrite{};
            void* mapped{};
            Hr(frame.cutImpactReadback->Map(0,&read,&mapped),"read pending cut impacts");
            cutDrainPending[owner]=*static_cast<const uint32_t*>(mapped)!=0u;
            frame.cutImpactReadback->Unmap(0,&noWrite);
        }
        auto& flightRemaining=cutFlightRemaining[renderSphere];
        // The guide and afterimages have no collision work of their own.
        bool aimVisible=false;
        if(f.instanceCount){
            aimVisible=xr.basaltRay.has_value()||xr.laserAfterimageCount!=0u;
            for(uint32_t hand=0;hand<2;++hand){
                const auto& shot=xr.shotHands[hand];
                aimVisible|=shot.aim.tracked;
                if(shot.fired&&shot.aim.tracked)
                    flightRemaining=std::max(flightRemaining,CutFlightDuration(hand,xr));
            }
        }
        const float cutDt=std::clamp(float(double(xr.displayPeriod)*1e-9),.00001f,.05f);
        const bool flyingProjectiles=flightRemaining>0.f;
        cutActive=flyingProjectiles||cutDrainPending[renderSphere];
        const auto roomProbe=allowDxr&&coreSceneWork&&campusVisible&&buildingRevision&&f.rayInstanceCount?
            PrepareRoomProbes(f,xr.input.head.p,QpcSeconds(QpcCounter())):RoomProbeUpdate{};
        // Broad/ambient optics are evaluated in the direct pass. They do not
        // require a reflection render target, history, or reflection TLAS work.
        const bool temporalReflections=hasReflections&&!ambientReflections;
        // Use one acceleration origin per fenced frame slot. A translation
        // update alone is sufficient when the geometry is unchanged.
        XMFLOAT4 traceBase{};
        // Native planet meshes also use the ordinary DXR TLAS (e.g. a
        // barren scene with no legacy MG2 parts). Its absolute float
        // translations lost up to a metre while the raster retained the
        // split position. Rebase that TLAS too, on a stable metric grid.
        const bool nativeEarthTlas=EarthFreeRoam()&&!f.tlasPartitioned;
        if(f.tlasPartitioned||nativeEarthTlas){
            const auto& p=xr.input.head.p;
            const double side=nativeEarthTlas?2000.:TerritorialTileMeters;
            const auto axis=[side](float v){return float(std::floor(double(v)/side)*side);};
            traceBase={axis(p.x),axis(p.y),axis(p.z),nativeEarthTlas?1.f:0.f};
        }
        const bool moveTraceBase=std::memcmp(&traceBase,&f.ptlasBase,sizeof(traceBase))!=0;
        RenderPassPlan passPlan{};
        if(coreSceneWork){
            passPlan.occlusion=!sphereProxy&&f.instanceCount>SmallSceneOcclusionThreshold;
            passPlan.depthHierarchy=passPlan.occlusion||temporalReflections;
            passPlan.clusteredLights=f.lightCount>DirectLightLimit;
            passPlan.reflections=temporalReflections;
            passPlan.shadowAtlas=f.hasShadowAtlasLights;
            passPlan.rayQueries=allowDxr&&!sphereProxy&&(temporalReflections||f.hasShadowedLights||cutActive||roomProbe.dispatchCount||microDxrWanted);
            if(!passPlan.rayQueries&&f.forestTlas&&f.forestTlas!=f.forestRaster){
                f.tlasBuilt=false;
                // The old descriptors may still contain retired MG2 addresses.
                // Reinitialize CPU slots before the next ray build.
                f.forestRayReset=true;
                f.forestTlas.reset();
            }
            // The first user shot must build TLAS even when the ray snapshot
            // did not change while no ray tracing passes were active.
            passPlan.rayWork=(rayDirty||!f.tlasBuilt||moveTraceBase)&&
                passPlan.rayQueries&&f.rayInstanceCount>0;
            passPlan.rayMapWork=f.rayMapBuild&&passPlan.rayQueries&&f.rayInstanceCount>0;
        }
        const bool useLightBvh=coreSceneWork&&f.lightCount&&
            (passPlan.clusteredLights||temporalReflections||!externalDomains.empty());
        if(useLightBvh)EnsureLightBvhBuffers(f);
        // No speculative optical caches in the active render plan.
        const bool opticalSample=coreSceneWork&&PrepareOpticalSample(f);
        uint32_t opticalReadbackNode=UINT32_MAX;
        const bool depthSample=coreSceneWork&&f.cpuCount&&PrepareDepthSample(f);
        const bool splitDepth=coreSceneWork&&f.cpuCount&&passPlan.occlusion&&!depthBaselineRequested;
        // D6 is deliberately opt-in: unknown GPU consumers, live cuts and MSAA
        // retain the complete depth-before-color contract.
        const bool hybridDepth=!continentalForest&&splitDepth&&depthHybridRequested&&prismProfile!=6u&&MsaaSamples==1u&&
            !cutWorkSubmitted&&!writableSceneMeshes&&externalDomains.empty()&&
            f.instanceCount==f.cpuCount&&meshDomain->Bindings().empty();
        const uint32_t solarOutput=uint32_t(frameNumber&1u),solarPrevious=solarOutput^1u;
        auto& solarSamples=solarHistory[solarOutput];
        const bool solarSamplesActive=coreSceneWork&&solarSystem&&solarSamples.resource&&solarTileWork&&solarTileResetPSO&&solarTileCompactPSO&&solarTileFinalizePSO&&solarReceivers.resource&&solarDepthPSO&&solarDepthSeedPSO&&
            passPlan.rayQueries&&f.rayInstanceCount&&f.hasGlobalSun&&
            (uint32_t(f.globalSun.parameters.z)&1u)!=0u&&f.globalSun.colorPower.w>0.f&&
            (!cutWorkSubmitted||cutDustOnly)&&!cutActive&&
            !hybridDepth&&MsaaSamples==1u&&prismProfile<5u&&
            (solarVisibilityMode==SceneSolarVisibility::Adaptive||solarVisibilityMode==SceneSolarVisibility::Low);
        const bool serActive=solarSamplesActive&&serRequested&&serHardware&&solarRayGenState&&solarRayGenTable;
        const bool solarRayGenActive=solarSamplesActive&&(solarRayGenRequested||serActive)&&solarRayGenState&&solarRayGenTable;
        // 0 historical compute, 1 RayGen reference, 2 actual SER.
        const uint32_t serRoute=serActive?2u:solarRayGenActive?1u:0u;
        if(lastSerRoute!=serRoute){
            lastSerRoute=serRoute;
            char line[160];
            std::snprintf(line,sizeof(line),"ser02_route=%u requested=%u available=%u solar_prepass=%u\r\n",serRoute,
                unsigned(serRequested),unsigned(serHardware&&bool(solarRayGenState)),unsigned(solarSamplesActive));
            DiagnosticLine(line);
        }
        const uint32_t microRoute=microModes[0]|(microModes[1]<<2u)|(microModes[2]<<4u)|(microDxrWanted?64u:0u)|(serRequested?128u:0u);
        if(lastMicroRoute!=microRoute){lastMicroRoute=microRoute;char line[200];
            std::snprintf(line,sizeof(line),"micro_route firefly=%u vehicle=%u other=%u active=%u dxr_requested=%u ser_requested=%u micro_ser=0\r\n",microModes[0],microModes[1],microModes[2],microCount,unsigned(microDxrWanted),unsigned(serRequested));DiagnosticLine(line);}
        const D3D12_BARRIER_SYNC solarSync=solarRayGenActive?(D3D12_BARRIER_SYNC_COMPUTE_SHADING|D3D12_BARRIER_SYNC_RAYTRACING):D3D12_BARRIER_SYNC_COMPUTE_SHADING;
        // Only the ordinary split-depth path is extended. Diagnostic bypass,
        // MSAA and hybrid depth preserve their original behavior.
        const bool rasterActive=splitDepth&&!hybridDepth&&rasterOcclusionPSO&&MsaaSamples==1u&&
            xr.viewCount<=2u&&visibilityDiagnosticMask==0u;
        depthHybridActive=hybridDepth;
        depthSplitActive=splitDepth;
        uint32_t depthSampleNode=UINT32_MAX;
        auto& c=*f.constants;c={};
        c.traceBase=passPlan.rayWork?traceBase:f.ptlasBase;
        PrepareOrganicConstants(c,xr.input);
        if(xr.input.pauseFrame&&xr.orbit.pauseOpen&&xr.viewCount){
            XMFLOAT3 center{};for(unsigned i=0;i<xr.viewCount;++i)center=Add(center,xr.eyes[i]);
            center=Scale(center,1.f/float(xr.viewCount));
            const auto pose=Matrix(xr.input.head);
            const auto right=Unit(TransformDirection({1.f,0.f,0.f},pose));
            const auto up=Unit(TransformDirection({0.f,1.f,0.f},pose));
            const auto forward=Unit(TransformDirection({0.f,0.f,1.f},pose));
            const auto origin=Add(center,Scale(forward,1.4f));
            c.pauseOrigin={origin.x,origin.y,origin.z,1.f};
            c.pauseRight={right.x,right.y,right.z,.72f};
            c.pauseUp={up.x,up.y,up.z,.48f};
            c.pauseNormal={forward.x,forward.y,forward.z,0.f};
            c.pauseMeta={1u,xr.orbit.shellMeta.y,xr.orbit.shellMeta.x,xr.orbit.shellMeta.z};
            c.pauseTitle=xr.orbit.pauseTitle;c.pauseDetail=xr.orbit.shellInfo[1];
            std::copy(xr.orbit.shellRows.begin(),xr.orbit.shellRows.end(),c.pauseRows);
            std::copy(xr.orbit.pauseValues.begin(),xr.orbit.pauseValues.end(),c.pauseValues);
        }
        if(xr.input.organicTubeMode==1u){
            std::copy(xr.organicHandPulses.begin(),xr.organicHandPulses.end(),c.organicHandPulses);
            std::copy(xr.organicStrokeStart.begin(),xr.organicStrokeStart.end(),c.organicStrokeStart);
            std::copy(xr.organicStrokeEnd.begin(),xr.organicStrokeEnd.end(),c.organicStrokeEnd);
        }
        c.targetOrigin=xr.targetOrigin;
        if(c.targetOrigin.w>0.f)for(uint32_t view=0;view<xr.viewCount;++view){
            const auto& fov=xr.fov[view];
            c.targetFov[view]={std::tan(fov.angleLeft),std::tan(fov.angleRight),std::tan(fov.angleDown),std::tan(fov.angleUp)};
        }
        c.solarCacheInfo={solarSamplesActive?Physical(solarTileWorkUAV):Invalid,solarSamplesActive?Physical(solarTileWorkSRV):Invalid,prismSceneMask,prismProfile};
        // Previous blocker distances are only hints: every reused blocker
        // is revalidated against the current TLAS and solar ray. A missed XR
        // display period cannot invalidate this geometric proof.
        const uint32_t solarHistoryRejectMask=(!solarSamplesActive?1u:0u)|
            (!solarHistoryValid?2u:0u)|(trackingChanged?4u:0u)|
            (solarLastFrame+1u!=frameNumber?8u:0u)|
            (solarLastWidth!=renderWidth||solarLastHeight!=renderHeight?16u:0u);
        const bool solarTemporal=solarHistoryRejectMask==0u;
        c.solarHistoryInfo={solarLastWidth,solarLastHeight,solarTemporal?1u:0u,uint32_t(frameNumber)};
        for(uint32_t view=0;view<MaxViews;++view){
            c.solarPreviousVP[view]=solarLastVP[view];
            c.solarPreviousInverseVP[view]=solarLastInverseVP[view];
        }
        const bool blendSky=(dense||solarSystem)&&f.transparentCount!=0u;
        c.nativeSky={moon,blendSky?1.f:0.f,betaSky?1.f:0.f,skyAmbient};
        if(paired){
            c.spherePair={dense?2u:1u,renderSphere,0u,staticCount};
            c.sphereScene.x=staticCount; // all static geometry remains native
        }
        if(solarSystem){
            c.sphereScene.z=1u; // fixed native world, not orbital instance transforms
            c.solarSun={sun.x,sun.y,sun.z,solarLightActive?sunRadius:0.f};
            c.solarOrientation={0.f,0.f,0.f,1.f};
        }
        if(tileCatalog){
            const auto camera=solarSystem?xr.input.head.p:
                XMFLOAT3{float(tileCatalog->TileViewerX()),0.f,float(tileCatalog->TileViewerZ())};
            c.tileViewer={camera.x,camera.z,xr.input.head.p.y,0};
        }
        c.tileViewer.w=std::bit_cast<float>(sampleForest?residentBatches.forestCounter+1u:0u);
        const bool reflectionHistoryReady=historyReady&&temporalReflections;
        if(useDlss){
            const float scale=float(renderWidth)/float(width);
            const auto phases=uint32_t(std::ceil(8.f/(scale*scale)));
            const auto sample=uint32_t(frameNumber%phases)+1u;
            c.dlssJitter={Halton(sample,2)-.5f,Halton(sample,3)-.5f,0.f,0.f};
        }
        std::copy(xr.input.trenchAxes.begin(),xr.input.trenchAxes.end(),c.trenchAxes);
        std::copy(xr.input.trenchRipples.begin(),xr.input.trenchRipples.end(),c.trenchRipples);
        for(uint32_t view=0;view<xr.viewCount;view++){
            if(c.trenchAxes[1].w>0.f){
                const auto& ep=xr.eyes[view];
                const auto d=(xr.worldEyesValid?xr.worldEyes[view]:WorldPoint{ep.x,ep.y,ep.z})-xr.input.trenchOrigin;
                const auto axis=[&](XMFLOAT4 v){return float(d.x*v.x+d.y*v.y+d.z*v.z);};
                c.trenchEye[view]={axis(c.trenchAxes[0]),axis(c.trenchAxes[1]),axis(c.trenchAxes[2]),0.f};
            }
        }
        c.prairieAlong={};c.prairieAcross={};
        if(xr.input.lamarActive&&continentalForest){
            const LamarValley valley;
            const auto center=continentalForest->BodyCenter();
            c.prairieAlong={float(valley.along.x),float(valley.along.y),float(valley.along.z),float(Lamar::population)};
            c.prairieAcross={float(valley.across.x),float(valley.across.y),float(valley.across.z),float(xr.input.herdTime)};
            for(uint32_t view=0;view<xr.viewCount;++view){
                const auto& ep=xr.eyes[view];
                const auto point=(xr.worldEyesValid?xr.worldEyes[view]:WorldPoint{ep.x,ep.y,ep.z})-center;
                const auto q=valley.Local(point);
                c.prairieEye[view]={float(q.x),float(q.z),float(Planet::Radius/EarthGeo::Dot(point,valley.up)),0.f};
            }
        }
        c.riverBounds={};
        if(const auto& image=xr.input.river){
            c.riverBounds=image->bounds;
            std::copy(image->axes.begin(),image->axes.end(),c.riverAxes);
            static_assert(sizeof(c.riverCells)==sizeof(image->cells));
            std::memcpy(c.riverCells,image->cells.data(),sizeof(c.riverCells));
            for(uint32_t view=0;view<xr.viewCount;++view){
                const auto& ep=xr.eyes[view];
                const auto d=(xr.worldEyesValid?xr.worldEyes[view]:WorldPoint{ep.x,ep.y,ep.z})-image->origin;
                const auto axis=[&](XMFLOAT4 v){return float(d.x*v.x+d.y*v.y+d.z*v.z);};
                c.riverEye[view]={axis(c.riverAxes[0]),axis(c.riverAxes[1]),axis(c.riverAxes[2]),image->phase};
            }
        }
        // Ocean and river share the depth composite. Only supply ocean optics
        // inside a marine survey, and never supersede a live hydraulic reach.
        if(EarthFreeRoam()&&!xr.input.river&&xr.worldEyesValid){
            const Planet body{};
            if(const auto* site=MarineSurvey::Find(xr.worldEyes[0]-body.center)){
                const auto axis=[](WorldPoint v){return XMFLOAT4{float(v.x),float(v.y),float(v.z),0};};
                static_assert(sizeof(xr.marineFx)==11u*sizeof(XMUINT4));
                static_assert((11u+MaxViews)*sizeof(XMUINT4)<=sizeof(c.riverCells));
                std::memcpy(c.riverCells,xr.marineFx.data(),sizeof(xr.marineFx));
                c.riverAxes[0]=axis(site->east);
                c.riverAxes[1]=axis(body.Up(xr.worldEyes[0]));
                c.riverAxes[2]=axis(site->north);
                c.riverBounds={100.f,100.f,0.f,-1.f}; // negative spacing denotes continuous sea
                const double t=xr.input.worldTime>=0.?xr.input.worldTime:xr.input.time;
                struct Transition {double when=-1.e12;bool wet=false;};
                static thread_local Transition state[MaxViews]{};
                for(uint32_t view=0;view<xr.viewCount;view++){
                    const auto q=site->Local(xr.worldEyes[view]-body.center);
                    const auto lamp=xr.marineFx[4];
                    const auto d=xr.marineEmitter-xr.worldEyes[view];
                    const XMFLOAT4 emitter=lamp.w>0.f?XMFLOAT4{float(d.x),float(d.y),float(d.z),lamp.z}:XMFLOAT4{};
                    std::memcpy(&c.riverCells[11+view],&emitter,sizeof(emitter));
                    if(!view){
                        static thread_local int lastState=-1;
                        const int beamState=int(lamp.w)+2*int(lamp.x)+4*int(lamp.y)+8*int(q.y<=-52.);
                        if(lastState!=beamState){
                            const auto dir=xr.marineFx[5];
                            char line[260];
                            std::snprintf(line,sizeof(line),
                                "marine_beam on=%d aim=%d grip=%d height=%.2f eye_to_tip=%.3f axis=%.3f,%.3f,%.3f\r\n",
                                int(lamp.w),int(lamp.x),int(lamp.y),q.y,lamp.w>0.f?d.Length():0.,dir.x,dir.y,dir.z);
                            DiagnosticLine(line);lastState=beamState;
                        }
                    }
                    const auto phase=std::fmod(t,20.*3.141592653589793);
                    c.riverEye[view]={float(q.x),float(q.y),float(q.z),float(phase)};
                    auto& last=state[view];
                    const bool wet=q.y<MarineSurvey::Wave(q.x,q.z,phase);
                    if(last.wet!=wet||t<last.when)last={t,wet};
                    const float age=float(std::min(100.,t-last.when));
                    if(view==0)c.riverBounds.x=age;
                    else c.riverBounds.y=age;
                }
            }
        }
        for(uint32_t view=0;view<xr.viewCount;view++){
            c.vp[view]=xr.vp[view];
            c.inverseVP[view]=xr.inverseVP[view];
            if(useDlss){
                const auto jitter=XMMatrixTranslation(2.f*c.dlssJitter.x/float(renderWidth),
                    -2.f*c.dlssJitter.y/float(renderHeight),0.f);
                const auto jittered=XMLoadFloat4x4(&xr.vp[view])*jitter;
                XMStoreFloat4x4(&c.vp[view],jittered);
                XMStoreFloat4x4(&c.inverseVP[view],XMMatrixInverse(nullptr,jittered));
                c.prevDlssVP[view]=resetDlssHistory?xr.vp[view]:dlss.previousVP[view];
            }
            {
                auto clip=XMLoadFloat4x4(&c.vp[view]);
                c.eyeLow[view]={};
                if(xr.worldEyesValid){
                    const auto& e=xr.eyes[view];
                    const auto low=RelativeTo(xr.worldEyes[view],{e.x,e.y,e.z});
                    const float zn=xr.input.SceneNearZ(),zf=xr.input.SceneFarZ();
                    const float offset=zn*zf/(zf-zn);
                    c.eyeLow[view]={low.x,low.y,low.z,offset};
                    clip.r[3]=XMVectorSet(0,0,offset,0);
                }
                XMStoreFloat4x4(&c.eyeInverse[view],XMMatrixInverse(nullptr,clip));
                const auto m=XMMatrixTranspose(clip);
                const XMVECTOR planes[]{m.r[3]+m.r[0],m.r[3]-m.r[0],m.r[3]+m.r[1],m.r[3]-m.r[1],
                                        m.r[2],m.r[3]-m.r[2]};
                for(uint32_t i=0;i<6;++i)
                    XMStoreFloat4(&c.meshletClipPlanes[view][i],XMPlaneNormalize(planes[i]));
            }
            c.previousVP[view]=reflectionHistoryReady?lastVP[view]:c.vp[view];
            c.eye[view]={xr.eyes[view].x,xr.eyes[view].y,xr.eyes[view].z,1};
            lastVP[view]=c.vp[view];
        }
        for(uint32_t i=0;i<ShadowSlots*6;i++)c.shadowVP[i]=shadowMatrices[i];
        SetDomain(f,ResourceDomain::Meshes,{verticesSRV,meshletsSRV,remapSRV,trianglesSRV,rangesSRV,materialsSRV,indicesSRV,nativeMeshletBoundsSRV,geometryUAVs[0],geometryUAVs[1],geometryUAVs[2],geometryUAVs[3],geometryUAVs[4],geometryUAVs[5],triangleSolidsSRV});
        if(f.forestRaster)for(uint32_t i=0;i<ForestGeneration::Count;++i){
            const auto handle=f.forestRaster->views[i];
            f.resourceTableData[uint32_t(ResourceDomain::Meshes)][Mg2Routes+i]={Physical(handle),Generation(handle)};
        }
        if(nativeCameraBoxesSRV.Valid())
            f.resourceTableData[uint32_t(ResourceDomain::Meshes)][MeshCameraBoxes]={Physical(nativeCameraBoxesSRV),Generation(nativeCameraBoxesSRV)};
        SetDomain(f,ResourceDomain::Frame,{f.worldInstanceSRV,f.opaqueOrderSRV,{},f.worldInstanceUAV,{}, {},{}, {},f.cpuVisibility.depthArgumentsUAV,f.cpuVisibility.depthCountUAV,f.publishedVisibility.depthArgumentsUAV,f.publishedVisibility.depthCountUAV,f.cpuVisibility.cullArgumentsUAV,f.cpuVisibility.cullCountUAV,f.publishedVisibility.cullArgumentsUAV,f.publishedVisibility.cullCountUAV,f.cpuVisibility.shadowArgumentsUAV,f.cpuVisibility.shadowCountUAV,f.publishedInstanceSRV,f.instanceRangesSRV,
            f.cpuVisibility.batchVisibilityUAV,f.cpuVisibility.batchVisibilitySRV,
            f.cpuVisibility.batchArgumentsUAV,f.cpuVisibility.batchCountUAV,
            f.cpuVisibility.tileMarksUAV,f.cpuVisibility.tileMarksSRV,
            f.cpuVisibility.tilePrefixesUAV,f.cpuVisibility.tilePrefixesSRV,
            f.cpuVisibility.tileTotalsUAV,f.cpuVisibility.tileTotalsSRV,
            f.cpuVisibility.tileOffsetsUAV,f.cpuVisibility.tileOffsetsSRV});
        SetDomain(f,ResourceDomain::Lighting,{
            f.lightsSRV,f.clusterSRV,f.clusterUAV,shadowSRV,
            f.clusterIndicesSRV,f.clusterIndicesUAV,
            f.clusterGroupCountsSRV,f.clusterGroupCountsUAV,
            f.clusterGroupOffsetsSRV,f.clusterGroupOffsetsUAV,
            f.clusterDirectionalIndicesSRV,f.clusterDirectionalIndicesUAV,
            f.clusterDirectionalCountSRV,f.clusterDirectionalCountUAV,
            f.clusterBoundsSRV,f.clusterBoundsUAV,
            f.lightBvhNodesSRV,f.lightBvhNodesUAV,
            f.lightBvhPairsSRV,f.lightBvhPairsUAV,
            f.lightBvhBoundsSRV,f.lightBvhBoundsUAV,
            roomProbesSRV,roomProbesUAV,
            solarSamplesActive?solarHistorySRV[solarOutput]:DescriptorHandle{},
            solarSamplesActive?solarHistoryUAV[solarOutput]:DescriptorHandle{},
            opticalSample?f.opticalStatsUAV:DescriptorHandle{},
            DescriptorHandle{},
            DescriptorHandle{},
            DescriptorHandle{}, // E-067: no reference-eye table
            solarTemporal?solarHistorySRV[solarPrevious]:DescriptorHandle{},
            solarSamplesActive?solarReceiversSRV:DescriptorHandle{}});
        SetDomain(f,ResourceDomain::History,{hierarchySRV,depthSRV,hdrResolvedSRV,reflectionsResolvedSRV,historySRV[previous],historyDepthSRV[previous],historyUAV[output],historyDepthUAV[output],
            temporalReflections?historySRV[output]:reflectionsResolvedSRV,hierarchySRV});
        for(uint32_t mip=0;mip<hierarchyUAV.size();mip++)f.resourceTableData[uint32_t(ResourceDomain::History)][HistoryHiZMipBase+mip]={Physical(hierarchyUAV[mip]),Generation(hierarchyUAV[mip])};
        SetDomain(f,ResourceDomain::Animation,{f.dynamicSRV,f.dynamicUAV,deformationsSRV,f.motionSRV,f.boneSRV,f.weightSRV,skinSRV,morphSRV,f.deformedBoundsSRV,f.deformedBoundsUAV});
        SetDomain(f,ResourceDomain::Visibility,{f.hotBoundsSRV,f.hotBoundsUAV,f.hotMeshesSRV,f.hotMeshesUAV,
            depthSample?f.depthStatsUAV:DescriptorHandle{},buildingRevision?buildingCameraBoxesSRV:DescriptorHandle{}});
        SetDomain(f,ResourceDomain::RayTracing,{f.tlasSRV,f.rayUAV,f.blasAddressesSRV,f.rayMapSRV});
        c.resourceAbi={DescriptorIndex(f.resourceDirectorySRV),ResourceAbiVersion,0,0};c.dimensions={renderWidth,renderHeight,renderMips,visibilityDiagnosticMask};c.outputDimensions={width,height,renderWidth,renderHeight};c.counts={coreSceneWork?f.instanceCount:0u,coreSceneWork?f.additionalCount:0u,coreSceneWork?f.lightCount:0u,coreSceneWork&&reflectionHistoryReady?1u:0u};c.topology={xr.viewCount,MsaaSamples,passPlan.reflections?1u:0u,f.rayInstanceCount};c.timing={xr.input.SceneNearZ(),xr.input.SceneFarZ(),float(f.simulationTime),3.f};
        c.lightBvhLayout={useLightBvh?f.lightBvhLeaves:0u,roomProbe.ready,
            0u,coreSceneWork&&f.hasGlobalSun?1u:0u};
        c.globalSun=f.globalSun;
        c.reflectionSettings={selectiveReflections?.18f:.38f,
            ambientReflections?0.f:selectiveReflections?145.631068f:349.514563f,
            opticalSample?float(1u+((frameNumber/8u)&255u)):0.f,float(solarVisibilityMode)};
        const auto hudMemory=managedMemory.Budget();
        constexpr double gibibyte=1024.0*1024.0*1024.0;
        const float potentialFrameMs=frameCosts[size_t(timingPath)].ms;
        const float estimatedFps=potentialFrameMs>0?1000.f/potentialFrameMs:-1.f;
        const float margin=estimatedFps>0.f?
            100.f*std::max(0.f,(estimatedFps-xr.headsetTargetHz)/xr.headsetTargetHz):-1000.f;
        c.hud={hudFps,estimatedFps,margin,developerMode?1.f:0.f};
        // Historical terrain-deposit map coordinates are preserved, but
        // these bounds no longer define a membrane or atmospheric volume.
        c.atmosphereSphere=solarSystem?
            XMFLOAT4{SpectacleCenter.x,SpectacleCenter.y,SpectacleCenter.z,SpectacleRadius}:
            XMFLOAT4{atmosphere.center.x,atmosphere.center.y,atmosphere.center.z,atmosphere.radius};
        c.atmosphereColor={atmosphere.color.x,atmosphere.color.y,atmosphere.color.z,atmosphere.density};
        c.atmosphereParams={-1.f,1.f,0,0};
        c.forestAtmosphere=forestExterior?XMFLOAT4{std::max(0.f,atmosphere.forestFog),
            std::max(0.f,atmosphere.forestDew),drawForestInsects?std::max(0.f,atmosphere.forestInsects):0.f,xr.input.forestGroundY}:XMFLOAT4{};
        c.weatherPlayer={xr.input.head.p.x,xr.input.head.p.y,xr.input.head.p.z,atmosphere.center.y};
        c.weatherParams={betaSky?std::clamp(atmosphere.weatherRadius,3.f,112.f):0.f,
            std::clamp(xr.input.weatherPhysicalIntensity,0.f,2.f),xr.input.weatherRainEffective>0.f?std::clamp(xr.input.weatherRainEffective,0.f,1.f):atmosphere.weatherRain>0.f?std::clamp(atmosphere.weatherRain,0.f,1.f):-std::clamp(atmosphere.weatherSnow,0.f,1.f),float(xr.input.weatherTime)};
        c.weatherDrift={xr.input.weatherDrift.x,0.f,xr.input.weatherDrift.z,xr.input.weatherStorm};
        for(size_t i=0;i<5;++i){c.weatherCenters[i]=atmosphere.weatherCenters[i];c.weatherHalves[i]=atmosphere.weatherHalves[i];}
        c.radialAir=xr.input.radialAir;
        c.orbitalSky={xr.input.earthSurface?xr.input.earthAltitude:0.f,xr.input.earthSurface?1.f:0.f,0.f,0.f};
        c.forestFogExtension=xr.input.forestFogExtension;
        if(solarSystem&&atmosphere.forestAtmosphere&&c.forestFogExtension.w!=0.f)
            c.forestAtmosphere.x=std::max(0.f,atmosphere.forestFog);
        if(xr.input.earthSurface&&xr.input.weatherRainEffective==0.f&&xr.input.weatherPhysicalIntensity==0.f)
            c.weatherParams.z=0.f;
        if(xr.input.earthBareTerrain){
            c.forestAtmosphere.x=0.f;
            c.weatherParams={0.f,xr.input.earthGust,0.f,xr.input.earthGustPhase};
            const auto wind=xr.input.earthGustDirection;
            c.weatherDrift={wind.x,wind.y,wind.z,-float(xr.input.earthBarrenKind)};
        }
        c.forestFogBounds=forestFogBounds;
        c.forestFogStyle={atmosphere.forestFogTone,atmosphere.forestFogContrast,forestFogHeight.x,forestFogHeight.y};
        c.forestFogBinding={forestFogTexture==Invalid?Invalid:Physical(textures[forestFogTexture].descriptor),
            uint32_t(std::lround(100.f*atmosphere.forestBarkSpecular)),
            betaSky?uint32_t(std::lround(100.f*std::clamp(atmosphere.forestFogAltitude,0.f,4.f))):0u,0u};
        c.lightbeamOptics=visualFrame.lightbeamOptics;c.lightbeamAim=visualFrame.lightbeamAim;
        c.shuttleLampRange.z=visualFrame.shuttleAirImpurity;
        c.shuttleBeamTuning=visualFrame.shuttleBeamTuning;
        c.mobileLamps={Invalid,Invalid,Invalid,0u};
        const auto beamOffset=visualFrame.roadLamp;
        c.roadLamp={beamOffset.x,beamOffset.y,beamOffset.z,0.f};
        for(uint32_t j=0;j<f.lightCount&&j<visualFrame.lights.size();++j){
            if(f.lightIds[j]==0x75003100u)c.mobileLamps.x=j;
            if(f.lightIds[j]==0x75003101u)c.mobileLamps.y=j;
            if(visualFrame.roadLampNode!=Invalid&&visualFrame.lights[j].animationNode==visualFrame.roadLampNode)
                c.mobileLamps.z=j;
        }
        const auto roadAnchor=visualFrame.roadOrigin;
        c.roadOrigin={roadAnchor.x,roadAnchor.y,roadAnchor.z,0.f};
        std::memcpy(c.gt94Map,visualFrame.gt94Map.data(),sizeof(c.gt94Map));
        const auto& heat=visualFrame.tyreHeat;
        c.vehicleFinish={atmosphere.vehicleCoat,atmosphere.vehicleSky,atmosphere.wheelShine,atmosphere.tyreSheen};
        c.vehicleTyres={heat[0],heat[1],heat[3],heat[4]};
        c.vehicleWeather={heat[5],atmosphere.testClouds>.5f?atmosphere.cloudCover:0.f,heat[2],0.f};
        const auto hullOrigin=visualFrame.shuttleOrigin;
        c.shuttleOrigin={hullOrigin.x,hullOrigin.y,hullOrigin.z,0.f};
        // Road scatter follows the sky envelope. SEEK has powered projectors.
        c.shuttleLampRange.w=betaSky?(c.shuttleBeamTuning.w>0.f?1.f:
            (1.f-smooth(-.035f,.035f,elevation))*(1.f-.25f*moon)):0.f;
        std::memcpy(c.lightbeamHeat,visualFrame.lightbeamHeat.data(),sizeof(c.lightbeamHeat));
        if(betaSky){
            c.shuttleRainCycle={xr.input.shuttleRainPhase,float(xr.input.shuttleCondensationCount),0.f,0.f};
            std::copy(xr.input.shuttleCondensation.begin(),xr.input.shuttleCondensation.end(),c.shuttleCondensation);
            std::copy(xr.input.shuttleCondensationTail.begin(),xr.input.shuttleCondensationTail.end(),c.shuttleCondensationTail);
            std::copy(xr.input.aviationBeacons.begin(),xr.input.aviationBeacons.end(),c.aviationBeacons);
            for(const auto& lamp:visualFrame.lights)if(lamp.id>=0x75003100u&&lamp.id<=0x75003101u){
                const auto i=lamp.id-0x75003100u;
                const auto d=visualFrame.lampOffsets[i];
                c.shuttleLamp[i]={d.x,d.y,d.z,lamp.power/10500.f};
                c.shuttleLampAxis[i]={lamp.direction.x,lamp.direction.y,lamp.direction.z,lamp.outerCos};
                if(i==0u)c.shuttleLampRange.x=lamp.radius;else c.shuttleLampRange.y=lamp.radius;
            }
            c.shuttleWashAxis=xr.input.shuttleWashAxis;
            for(size_t i=0;i<4;++i)c.shuttleWash[i]=xr.input.shuttleWash[i];
        }
        c.faunaOptics={atmosphere.fireflySurfaceRadius,atmosphere.fireflyFogRadius,atmosphere.fireflySurfaceGain,atmosphere.fireflyFogGain};
        c.faunaFlight={atmosphere.flySize,std::clamp(atmosphere.fireflyBodyGain,0.f,1.f),
            xr.input.faunaTime>=0.?float(xr.input.faunaTime):c.timing.z,ReceptionHasCrops()?xr.input.cropDormancy:0.f};
        c.forestGreen={betaSky?std::clamp(atmosphere.randomGreen,0.f,1.f):0.f,
                       atmosphere.barkSpom,StreetSodiumIntensity(xr.input.skyTime),0.f};
        // Publish only the glowing subset of the two local cohorts.
        // No additional scene lights or per-insect geometry.
        c.microInfo={microCount,microModes[0],microModes[1],microModes[2]};
        c.microTuning={atmosphere.microTailNearBoost,atmosphere.microBarkBoost,0.f,0.f};
        c.microLow={microLow.x,microLow.y,microLow.z,0.f};c.microHigh={microHigh.x,microHigh.y,microHigh.z,0.f};
        for(uint32_t i=0;i<microCount;++i){
            const auto& l=activeMicro[i];
            c.microLights[i]={{l.position.x,l.position.y,l.position.z,l.range},{l.color.x,l.color.y,l.color.z,l.power},
                {l.direction.x,l.direction.y,l.direction.z,l.outerCos},{l.innerCos,l.emitterRadius,float(l.family),microModes[uint32_t(l.family)]==2u&&passPlan.rayQueries&&f.rayInstanceCount?1.f:0.f}};
        }
        c.forestFogBinding.w=glowingCount;
        for(uint32_t i=0;i<glowingCount;++i)c.fireflies[i]=glowingFireflies[i];
        if(glowingCount){
            // Conservative projection of each influence cube (8 corners).
            // The present shader runs only inside the visible union. If a cube
            // intersects the near plane, fail open, never clip its glow.
            for(uint32_t view=0;view<xr.viewCount;++view){
                XMFLOAT4 bounds{1.f,1.f,0.f,0.f};
                const auto matrix=XMLoadFloat4x4(&c.vp[view]);
                for(uint32_t i=0;i<c.forestFogBinding.w;++i){
                    const auto& fly=c.fireflies[i];
                    XMFLOAT4 box{1.e6f,1.e6f,-1.e6f,-1.e6f};
                    bool crossesNear=false,hasFront=false;
                    for(unsigned corner=0;corner<8;++corner){
                        constexpr float radius=Fireflies::GlowReach;
                        XMFLOAT4 clip;
                        XMStoreFloat4(&clip,XMVector4Transform(XMVectorSet(
                            fly.x+((corner&1u)?radius:-radius),
                            fly.y+((corner&2u)?radius:-radius),
                            fly.z+((corner&4u)?radius:-radius),1.f),matrix));
                        if(clip.w<=.01f){crossesNear=true;continue;}
                        hasFront=true;
                        const float u=.5f+.5f*clip.x/clip.w,v=.5f-.5f*clip.y/clip.w;
                        box.x=std::min(box.x,u);box.y=std::min(box.y,v);
                        box.z=std::max(box.z,u);box.w=std::max(box.w,v);
                    }
                    if(!hasFront)continue;
                    if(crossesNear){bounds={0.f,0.f,1.f,1.f};break;}
                    if(box.z<0.f||box.w<0.f||box.x>1.f||box.y>1.f)continue;
                    bounds.x=std::min(bounds.x,std::clamp(box.x-.01f,0.f,1.f));
                    bounds.y=std::min(bounds.y,std::clamp(box.y-.01f,0.f,1.f));
                    bounds.z=std::max(bounds.z,std::clamp(box.z+.01f,0.f,1.f));
                    bounds.w=std::max(bounds.w,std::clamp(box.w+.01f,0.f,1.f));
                }
                c.fireflyScreenBounds[view]=bounds;
            }
        }
        auto lightFor=[&](const AtmosphereSettings& profile){
            uint32_t best=0u;
            if(paired){
                auto distance=[&](uint32_t i){
                    const auto& p=f.lightData[i].positionRadius;
                    const auto d=Sub({p.x,p.y,p.z},profile.center);
                    return Dot(d,d);
                };
                for(uint32_t i=1;i<f.lightCount;++i)if(distance(i)<distance(best))best=i;
                if(f.lightCount&&f.hasGlobalSun){
                    const auto& p=f.globalSun.positionRadius;
                    const auto delta=Sub({p.x,p.y,p.z},profile.center);
                    if(Dot(delta,delta)<distance(best))return &f.globalSun;
                }
            }
            if(f.lightCount)return &f.lightData[best];
            return f.hasGlobalSun?&f.globalSun:nullptr;
        };
        if(solarSystem){
            // Same physical solar light as the native terrain and buildings.
            c.atmosphereLight={sceneSun.x,sceneSun.y,sceneSun.z,solarLightActive?sunRange:0.f};
            c.atmosphereEmission={SunColor.x,SunColor.y,SunColor.z,sunPower*daylight};
            if(betaSky&&moon>0.f){
                c.atmosphereLight={lunarPosition.x,lunarPosition.y,lunarPosition.z,sunRange};
                c.atmosphereEmission={lunarColor.x,lunarColor.y,lunarColor.z,lunarPower};
            }
        }else if(const auto* light=lightFor(atmosphere)){
            c.atmosphereLight=light->positionRadius;c.atmosphereEmission=light->colorPower;
            c.atmosphereParams.x=light->parameters.y;
            if(!solarSystem&&atmosphere.emissionReferencePower>0)
                c.atmosphereParams.y=light->colorPower.w/atmosphere.emissionReferencePower;
        }
        const bool drawMembrane=!sphereProxy&&
            atmosphere.membrane&&atmosphere.radius>0.f;
        if(drawMembrane)EnsureMembraneResources();
        c.membraneField={drawMembrane?Physical(membrane.fieldSRV):Invalid,MembraneFieldSize,0u,0u};
        static_assert(HandCount==2u&&MembranePassagePulseCount==4u);
        const bool resetMembrane=drawMembrane&&membrane.resetHistory;
        if(drawMembrane&&(!paired||xr.membraneHandSphere==renderSphere)){
            std::copy(xr.membraneHandPulses.begin(),xr.membraneHandPulses.end(),c.membraneHandPulses);
            std::copy(xr.membraneStrokeStart.begin(),xr.membraneStrokeStart.end(),c.membraneStrokeStart);
            std::copy(xr.membraneStrokeEnd.begin(),xr.membraneStrokeEnd.end(),c.membraneStrokeEnd);
        }
        if(drawMembrane&&(!paired||xr.membranePassageSphere==renderSphere)){
            std::copy(xr.membranePassagePulses.begin(),xr.membranePassagePulses.end(),c.membranePassagePulses);
        }
        const auto membraneDelta=drawMembrane&&!resetMembrane?
            std::max(0.0,f.simulationTime-membrane.lastTime):0.0;
        const auto patternTime=membrane.patternTime+membraneDelta*atmosphere.film.patternSpeed;
        const auto waveTime=membrane.waveTime+membraneDelta*atmosphere.film.waveSpeed;
        c.membraneAnimation={float(patternTime),float(waveTime),
                             atmosphere.film.waveDuration,atmosphere.film.waveStrength};
        c.membraneOptics={atmosphere.membrane?atmosphere.film.opacity:0.f,atmosphere.film.deformation,
                          atmosphere.film.glitter,std::cos(XMConvertToRadians(atmosphere.film.glitterWidth))};
        c.membraneTint={atmosphere.film.tint.x,atmosphere.film.tint.y,atmosphere.film.tint.z,1.f};
        const bool runCut=!sphereProxy&&cutActive&&coreSceneWork&&f.instanceCount&&passPlan.rayQueries;
        const bool runOverlay=runCut||(aimVisible&&f.instanceCount&&(coreSceneWork||sphereProxy));
        const bool hdrProjectileComposite=runOverlay&&!paired&&!useDlss&&!sphereProxy;
        const bool mergeReflections=passPlan.reflections&&
            (useFxaa||useDlss||hdrProjectileComposite||!externalDomains.empty());
        const bool presentReflections=passPlan.reflections&&!mergeReflections;
        // CPU history is common to successive XR poses. GPU pages are private
        // to a retired frame slot and uploaded through the graph's copy pass.
        const auto smokeStart=smokeTiming?QpcCounter():0;
        bool smokeActive=false;
        if(xr.input.smoke&&coreSceneWork){
            const auto& in=xr.input;
            const auto& snapshot=*in.smoke;
            std::copy(in.smokeAxes.begin(),in.smokeAxes.end(),c.smokeAxes);
            std::copy(in.flameSources.begin(),in.flameSources.end(),c.flameSources);
            const auto rotate=[&](WorldPoint d){
                const auto dot=[&](XMFLOAT4 v){return float(d.x*v.x+d.y*v.y+d.z*v.z);};
                return Smoke::Vec{dot(c.smokeAxes[0]),dot(c.smokeAxes[1]),dot(c.smokeAxes[2])};
            };
            const auto pack=[](Smoke::Vec p){return XMFLOAT4{p.x,p.y,p.z,0};};
            static_assert(MaxViews==Smoke::RayIndex::MaxEyes);
            auto& index=smokeIndex;
            Smoke::Projection lenses[MaxViews]{},solarLens{};
            float focal=0;
            for(uint32_t view=0;view<xr.viewCount;++view){
                const auto& ep=xr.eyes[view];
                const auto o=rotate((xr.worldEyesValid?xr.worldEyes[view]:WorldPoint{ep.x,ep.y,ep.z})-in.smokeOrigin);
                c.smokeEye[view]=pack(o);
                // Project eye-relative vectors with the actual (possibly jittered) VP.
                const auto& m=c.vp[view];
                const Smoke::Projection lens{rotate({m._11,m._21,m._31})*.5f,
                    rotate({m._12,m._22,m._32})*(-.5f),rotate({m._14,m._24,m._34}),o};
                lenses[view]=lens;
                const auto& fov=xr.fov[view];
                focal=std::max(focal,Mg2FocalPixels(float(width),float(height),
                    std::tan(fov.angleRight)-std::tan(fov.angleLeft),
                    std::tan(fov.angleUp)-std::tan(fov.angleDown)));
                Smoke::Rect flames;
                for(size_t k=0;k<in.flameSources.size();++k){
                    const auto& p=in.flameSources[k];
                    if(k<2||p.w>0.f)flames.include(lens.bounds({{p.x,p.y+.44f,p.z},1.f/(.66f*.66f),{},1.f}));
                }
                c.flameBounds[view]={flames.x,flames.y,flames.u,flames.v};
            }
            index.begin(xr.viewCount,{float(width),float(height),focal,atmosphere.mg2PixelError},
                        in.worldTime>=0.?in.worldTime:in.time);
            const auto light=rotate(WorldPoint{sceneSun.x,sceneSun.y,sceneSun.z}-in.smokeOrigin);
            const bool sunlight=solarLightActive&&light.squared()>1.f&&!snapshot.kernels.empty();
            if(sunlight){
                solarLens=Smoke::solar(light,snapshot,lenses,index.views,focal,index.error,index.Side*index.bins);
                c.smokeSun[0]=pack(solarLens.horizontal);
                c.smokeSun[1]=pack(solarLens.vertical);
                c.smokeSun[2]=pack(solarLens.depth);
                c.smokeSun[3]=pack(light);
                c.smokeSun[3].w=1.f;
            }
            index.select(snapshot,lenses,sunlight?&solarLens:nullptr);
            for(unsigned view=0;view<=xr.viewCount;++view){
                const auto box=index.planes[view].visible;
                (view==xr.viewCount?c.smokeSun[4]:c.smokeBounds[view])={box.x,box.y,box.u,box.v};
            }
            smokeActive=index.compact||index.maskWords!=0;
            if(smokeActive){
                const auto prepareSmoke=[&](unsigned slot,const void* data,uint32_t count,uint32_t bytes){
                    if(count>f.smokeCapacity[slot]){
                        const auto capacity=std::max(count,f.smokeCapacity[slot]*2u);
                        auto& resource=f.smokeDevice[slot];
                        passGraph.Forget(resource.Get());
                        const auto flags=slot==2?D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS:D3D12_RESOURCE_FLAG_NONE;
                        resource=Temporary(Buffer(UINT64(capacity)*bytes,flags),D3D12_RESOURCE_STATE_COMMON);
                        f.smokeSRV[slot]=Srv(resource.Get(),capacity,bytes,f.smokeSRV[slot]);
                        if(slot==2)f.smokeUAV=UavBuffer(resource.Get(),capacity,bytes,f.smokeUAV);
                        f.smokeCapacity[slot]=capacity;
                    }
                    if(data){
                        auto& slice=f.smokeStaging[slot];
                        slice=StageFrameTransfer(f,UINT64(count)*bytes);
                        std::memcpy(slice.data,data,slice.bytes);
                    }
                    return Physical(f.smokeSRV[slot]);
                };
                static_assert(sizeof(Smoke::Kernel)==32);
                c.smokeInfo={prepareSmoke(0,snapshot.kernels.data(),index.particles,32u),
                             prepareSmoke(1,index.words.data(),uint32_t(index.words.size()),4u),
                             index.compact?Physical(f.smokeSRV[1]):prepareSmoke(2,nullptr,index.maskWords,4u),
                             index.compact?0u:Physical(f.smokeUAV)};
                c.smokeLayout={index.particles,index.views,index.bins,index.rectStart};
                c.smokeJobs={index.jobStart,index.jobs,unsigned(index.compact),0};
            }
        }
        const float smokeIndexMs=smokeTiming?float(1000.*QpcSeconds(QpcCounter()-smokeStart)):0.f;
        const bool drawSoilSpray=coreSceneWork&&!soilSpray.empty();
        if(drawSoilSpray){
            if(soilSpray.size()>UINT32_MAX/64u)Fail("Soil spray draw address space");
            const uint32_t count=uint32_t(soilSpray.size());
            if(count>f.soilSprayCapacity){
                const uint32_t capacity=std::max(count,std::max(64u,f.soilSprayCapacity*2u));
                f.soilSprayUpload=Host(UINT64(capacity)*sizeof(SoilSprayBlock),D3D12_HEAP_TYPE_UPLOAD);
                f.soilSpraySRV=Srv(f.soilSprayUpload.Get(),capacity,sizeof(SoilSprayBlock),f.soilSpraySRV);
                f.soilSprayCapacity=capacity;
            }
            void* mapped{};const D3D12_RANGE empty{0,0};
            Hr(f.soilSprayUpload->Map(0,&empty,&mapped),"soil spray upload");
            const size_t bytes=soilSpray.size()*sizeof(SoilSprayBlock);
            std::memcpy(mapped,soilSpray.data(),bytes);
            const D3D12_RANGE written{0,bytes};f.soilSprayUpload->Unmap(0,&written);
        }
        const bool drawDebris=coreSceneWork&&cutInitialCount!=0u&&(solarSystem||atmosphere.radius>0.f);
        if(drawDebris)EnsureDebrisResources();
        const bool resetDebris=drawDebris&&debris.needsReset;
        c.debrisBindings={drawDebris?Physical(debris.eventSRV):Invalid,
                          drawDebris?Physical(debris.floorSRV):Invalid,
                          cutSpatialRoot==0u?Physical(cutSpatialNodesSRV):Invalid,
                          sphereCutRanges[renderSphere].root};
        // Prepare only selects a Frame whose fences have completed on all queues.
        f.retiredCutResources.clear();
        ComPtr<ID3D12Resource> previousPool,previousScratch;
        DescriptorHandle previousPoolSRV,previousPoolUAV,previousScratchSRV,previousScratchUAV;
        const uint32_t previousPoolCapacity=cutCachePoolCapacity,previousScratchCapacity=cutCapacity;
        if(cutInitialCount&&(runCut||xr.laserCut)){
            const UINT64 completed=direct.fence->GetCompletedValue();
            for(auto& frame:frames){
                if(!frame.cutCacheReadbackFence||frame.cutCacheReadbackFence>completed)continue;
                frame.cutCacheReadbackFence=0;
                const D3D12_RANGE read{0,2u*sizeof(uint32_t)};
                void* mapped{};
                Hr(frame.cutCacheReadback->Map(0,&read,&mapped),"read cut buffer capacity");
                const auto* errors=static_cast<const uint32_t*>(mapped);
                for(uint32_t tool=0;tool<2u;++tool){
                    if(!(frame.cutCacheReadbackMask&(1u<<tool)))continue;
                    if(frame.cutCacheReadbackCapacity==cutCachePoolCapacity&&errors[tool]==CutPoolFull)
                        cutCacheNeedsGrowth=true;
                    if(frame.cutScratchReadbackCapacity==cutCapacity&&errors[tool]==CutScratchFull)
                        cutScratchNeedsGrowth=true;
                }
                const D3D12_RANGE noWrite{};
                frame.cutCacheReadback->Unmap(0,&noWrite);
            }
            if(cutCacheNeedsGrowth){
                const uint64_t grown=uint64_t(cutCachePoolCapacity)+
                    std::max(cutCapacity,cutCachePoolCapacity/2u);
                if(grown<=UINT32_MAX){
                    auto larger=Temporary(Buffer(grown*sizeof(CutTriangle),
                        D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS),D3D12_RESOURCE_STATE_COMMON,false);
                    if(larger){
                        const auto capacity=uint32_t(grown);
                        const auto newSRV=Srv(larger.Get(),capacity,sizeof(CutTriangle));
                        const auto newUAV=UavBuffer(larger.Get(),capacity,sizeof(CutTriangle));
                        previousPool=std::move(cutCachePool);
                        previousPoolSRV=cutCachePoolSRV;
                        previousPoolUAV=cutCachePoolUAV;
                        cutCachePool=std::move(larger);
                        cutCachePoolSRV=newSRV;
                        cutCachePoolUAV=newUAV;
                        cutCachePoolCapacity=capacity;
                    }
                }
            }
            if(cutScratchNeedsGrowth&&cutCapacity<=UINT32_MAX/2u){
                const uint32_t grown=cutCapacity*2u;
                auto larger=Temporary(Buffer(uint64_t(grown)*sizeof(CutTriangle),
                    D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS),D3D12_RESOURCE_STATE_COMMON,false);
                if(larger){
                    const auto newSRV=Srv(larger.Get(),grown,sizeof(CutTriangle));
                    const auto newUAV=UavBuffer(larger.Get(),grown,sizeof(CutTriangle));
                    previousScratch=std::move(cutScratch);
                    previousScratchSRV=cutScratchSRV;
                    previousScratchUAV=cutScratchUAV;
                    cutScratch=std::move(larger);
                    cutScratchSRV=newSRV;
                    cutScratchUAV=newUAV;
                    cutCapacity=grown;
                }
            }
        }
        const uint32_t previousBrushCapacity=cutBrushCapacity;
        ComPtr<ID3D12Resource> previousBrushes,previousCandidates;
        DescriptorHandle previousBrushUAV,previousCandidatesUAV;
        if(runOverlay&&cutBrushes){
            if(cutBrushSampleFence&&direct.fence->GetCompletedValue()>=cutBrushSampleFence){
                D3D12_RANGE read{0,sizeof(uint32_t)};
                void* data{};
                Hr(cutBrushSample->Map(0,&read,&data),"read completed cut generation");
                uint32_t generation{};
                std::memcpy(&generation,data,sizeof(generation));
                const D3D12_RANGE noWrite{0,0};
                cutBrushSample->Unmap(0,&noWrite);
                cutBrushBound=generation+(cutBrushBound-cutBrushSampleBound);
                cutBrushSampleFence=0;
            }
            // At most two transactions can commit in this frame. Reserve space
            // before publishing either set of GPU parameters.
            if(cutBrushBound>=cutBrushCapacity-1u){
                const uint32_t grown=cutBrushCapacity+cutBrushCapacity/2u;
                if(grown<=cutBrushCapacity||grown==UINT32_MAX)Fail("cut history address capacity");
                constexpr auto uav=D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
                auto larger=Temporary(Buffer(UINT64(grown)*CutBrushStride,uav),
                    D3D12_RESOURCE_STATE_COMMON,false);
                auto candidates=larger?Temporary(Buffer((UINT64(grown)+1u)*sizeof(uint32_t),uav),
                    D3D12_RESOURCE_STATE_COMMON,false):ComPtr<ID3D12Resource>{};
                if(larger&&candidates){
                    previousBrushes=std::move(cutBrushes);
                    previousCandidates=std::move(cutBrushCandidates);
                    previousBrushUAV=cutBrushesUAV;
                    previousCandidatesUAV=cutBrushCandidatesUAV;
                    cutBrushes=std::move(larger);
                    cutBrushCandidates=std::move(candidates);
                    cutBrushesUAV=UavBuffer(cutBrushes.Get(),grown,CutBrushStride);
                    cutBrushCandidatesUAV=UavBuffer(cutBrushCandidates.Get(),grown+1u,0u);
                    cutBrushCapacity=grown;
                }
            }
        }
        CutDispatch cutDispatch{};
        if(runOverlay)cutDispatch=PrepareCutDispatch(f,xr,runCut,sphereProxy);
        const bool stepProjectiles=cutDispatch.step!=0;
        uint32_t projectileStepNode=UINT32_MAX;

        // The depth atlas and distant spherical impostors no longer exist.
        c.projectileOverlay.z=runOverlay?Physical(cutOverlaySRV):Invalid;
        const bool drawCut=cutInitialCount!=0&&!sphereProxy;
        const auto& cutRange=sphereCutRanges[renderSphere];
        if(cutDustOnly&&!cutLampRetired){
            PollLampSnapshot();
            if(cutLampStrokeOpen&&!xr.laserHeld){
                cutLampStrokeOpen=false;cutLampSnapshotPending=true;
            }
        }
        const auto lampSnapshotParameters=drawCut&&cutDustOnly&&!xr.laserHeld?
            PrepareLampSnapshot(f):D3D12_GPU_VIRTUAL_ADDRESS{};
        // Before the first edit, the ordinary scene mesh is the only draw.
        const bool drawCutBlocks=drawCut&&cutWorkSubmitted&&cutRange.count!=0u;
        const auto lampRetirementParameters=drawCutBlocks?PrepareLampRetirement(f):D3D12_GPU_VIRTUAL_ADDRESS{};
        const UINT64 cutDrawOffset=UINT64(cutRange.first)*5u*sizeof(uint32_t);
        uint32_t cutShadowSlots=0;
        if(drawCut&&passPlan.shadowAtlas){
            for(uint32_t slot=0;slot<ShadowSlots;++slot)
                if(f.shadowIDs[slot]!=Invalid)cutShadowSlots|=1u<<slot;
            f.shadowDirty|=cutShadowSlots&~lastCutShadowSlots;
            if(lampRetirementParameters)f.shadowDirty|=cutShadowSlots;
        }
        const uint32_t predicatedShadowSlots=cutShadowsPending?
            cutShadowSlots&~f.shadowDirty:0u;
        const uint32_t shadowWork=f.shadowDirty|predicatedShadowSlots;
        c.resourceAbi.w=drawCut?Physical(cutStateSRV):Invalid;
        c.cutGeometry={Invalid,Invalid,Invalid,cutStaticCount};
        c.cutSourceRange={cutStaticFirst,cutStaticCount,uint32_t(cutDustOnly),0u};
        c.cutRaster={Invalid,Invalid,Invalid,Invalid};
        if(drawCut||drawDebris){
            c.cutGeometry={Physical(cutOriginalSRV),
                drawCutBlocks&&cutRange.root!=Invalid?Physical(cutSpatialNodesSRV):Invalid,
                drawCutBlocks?cutRange.root:Invalid,cutStaticCount};
            c.cutRaster={Physical(cutCacheStateSRV),
                Physical(cutCacheBlockSRVs[0]),Physical(cutCacheBlockSRVs[1]),
                Physical(cutCachePoolSRV)};
        }
        bool drawContinental=false;
        Forest::ForestRayFrame continentalRay{};
        if(coreSceneWork&&continentalForest){
            continentalForest->CollectFrame(f.continentalWork);
            const auto eyePoint=[&](uint32_t index){
                const auto& eye=c.eye[index];
                return xr.worldEyesValid?xr.worldEyes[index]:WorldPoint{eye.x,eye.y,eye.z};
            };
            const auto player=(eyePoint(0)+eyePoint(xr.viewCount-1))*.5;
            for(uint32_t eye=0;eye<2;++eye){
                const uint32_t source=std::min(eye,xr.viewCount-1);
                const auto local=RelativeTo(eyePoint(source),player);
                // The first three rows contain XR rotation, asymmetric projection and jitter.
                // Rebuild the translation from the small eye offsets and finite reverse Z.
                auto matrix=XMLoadFloat4x4(&c.vp[source]);
                const float nearZ=xr.input.SceneNearZ(),farZ=xr.input.SceneFarZ();
                matrix.r[3]=XMVectorSet(0,0,nearZ*farZ/(farZ-nearZ),0);
                matrix=XMMatrixTranslation(-local.x,-local.y,-local.z)*matrix;
                XMFLOAT4X4 relativeVP;
                XMStoreFloat4x4(&relativeVP,matrix);
                std::memcpy(continentalRay.vp[eye],&relativeVP,64);
                XMStoreFloat4x4(&relativeVP,XMMatrixInverse(nullptr,matrix));
                std::memcpy(continentalRay.inverseVP[eye],&relativeVP,64);
                const auto& fov=xr.fov[source];
                const float scale=std::max(float(renderWidth)/std::max(.01f,std::tan(fov.angleRight)-std::tan(fov.angleLeft)),
                    float(renderHeight)/std::max(.01f,std::tan(fov.angleUp)-std::tan(fov.angleDown)));
                continentalRay.eyes[eye][0]=local.x;continentalRay.eyes[eye][1]=local.y;
                continentalRay.eyes[eye][2]=local.z;continentalRay.eyes[eye][3]=scale;
            }
            continentalRay.dimensions[0]=renderWidth;continentalRay.dimensions[1]=renderHeight;
            continentalRay.dimensions[2]=xr.viewCount;continentalRay.dimensions[3]=uint32_t(frameNumber+1);
            continentalRay.params[0]=atmosphere.mg2PixelError;continentalRay.params[2]=xr.input.SceneFarZ();
            continentalRay.params[3]=xr.input.SceneNearZ();
            std::memcpy(continentalRay.fogAir,&c.radialAir,sizeof(continentalRay.fogAir));
            continentalRay.fogOptics[0]=c.shuttleWashAxis.w<=0.f?c.forestAtmosphere.x:0.f;
            continentalRay.fogOptics[1]=float(c.forestFogBinding.z)*.01f;
            // Unused lanes of the fog vector. Negative w disables the
            // survey palette for ordinary grass and all benchmark modes.
            continentalRay.fogOptics[2]=float(std::fmod(xr.input.floraTime,6.283185307179586));
            continentalRay.fogOptics[3]=ReceptionHasCrops()?xr.input.cropDormancy:-1.f;
            if(SweniFrame().contains(player-continentalForest->BodyCenter(),1200.)){
                continentalRay.fogOptics[3]=-2.f;
                const auto local=SweniFrame().local(player-continentalForest->BodyCenter());
                const auto wind=[](float* v,WorldPoint a,double d){
                    v[0]=float(a.x);v[1]=float(a.y);v[2]=float(a.z);v[3]=float(d);
                };
                wind(continentalRay.herd[0],SweniFrame().east,local.x);
                wind(continentalRay.herd[1],SweniFrame().north,local.z);
                wind(continentalRay.herd[2],{0.,2.,0.},std::floor(xr.input.faunaTime*24.)/24.);
            }else if(xr.input.lamarActive){
                const LamarValley valley;
                const auto p=valley.Local(player-continentalForest->BodyCenter());
                if(std::abs(p.x)<26000.&&std::abs(p.z)<3500.){
                    const auto axis=[](float* v,WorldPoint a,double d){
                        v[0]=float(a.x);v[1]=float(a.y);v[2]=float(a.z);v[3]=float(d);
                    };
                    axis(continentalRay.herd[0],valley.along,p.x);
                    axis(continentalRay.herd[1],valley.across,p.z);
                    axis(continentalRay.herd[2],{double(Lamar::population),1.,0.},
                         std::floor(xr.input.herdTime*24.)/24.);
                }
            }
            continentalRay.flora[0]=atmosphere.fernReach;continentalRay.flora[1]=atmosphere.fruitReach;
            continentalRay.flora[2]=atmosphere.fernDensity;continentalRay.flora[3]=atmosphere.fruitDensity;
            const auto lightPosition=daylight>0.f?sceneSun:lunarPosition;
            const auto forestLight=RelativeTo({lightPosition.x,lightPosition.y,lightPosition.z},player);
            continentalRay.sunPosition[0]=forestLight.x;continentalRay.sunPosition[1]=forestLight.y;
            continentalRay.sunPosition[2]=forestLight.z;continentalRay.sunPosition[3]=daylight;
            continentalRay.illumination[0]=moon; // lunar visibility independent of twilightcontinentalRay.illumination[1]=f.globalSun.colorPower.y;
            continentalRay.illumination[2]=f.globalSun.colorPower.z;continentalRay.illumination[3]=skyAmbient;
            if(atmosphere.barkSpom>.5f){
                for(unsigned i=0;i<3u;++i){
                    continentalRay.spomNormal[i]=forestSpomNormal[i]==Invalid?Invalid:Physical(textures[forestSpomNormal[i]].descriptor);
                    continentalRay.spomHeight[i]=forestSpomHeight[i]==Invalid?Invalid:Physical(textures[forestSpomHeight[i]].descriptor);
                }
                std::copy(forestSpomHero.begin(),forestSpomHero.end(),continentalRay.spomHero);
                std::copy(forestSpomBlend.begin(),forestSpomBlend.end(),continentalRay.spomBlend);
                continentalRay.spomMaterial[0]=atmosphere.mossReliefMm*.001f;
            }
            WorldPoint destination{};
            if(xr.input.faunaStation){
                const Planet body{continentalForest->BodyCenter()};
                destination=body.center+FaunaFlight::Point(FaunaFlight::Next(FaunaFlight::Leg(xr.input.faunaStation)),body);
            }
            drawContinental=continentalForest->PrepareFrame(f.continentalWork,continentalRay,player,
                xr.input.faunaStation?&destination:nullptr,xr.input.treeFire.get());
        }
        frameGraph.BeginFrame();f.queueFences={};uint32_t params[4]{};
        auto dispatchScene64=[](ID3D12GraphicsCommandList7* list,uint32_t count){
            const uint32_t groups=uint32_t((uint64_t(count)+63u)/64u);
            if(groups)list->Dispatch(std::min(groups,65535u),(groups+65534u)/65535u,1);
        };
        const auto dispatchCameraRanges=[&](ID3D12GraphicsCommandList7* l){
            for(const auto& range:residentBatches.cameraRanges){
                l->SetComputeRoot32BitConstant(1,range.first,0);
                l->SetComputeRoot32BitConstant(1,range.count,2);
                dispatchScene64(l,range.count);
            }
        };
        // One mutable VGA texture; only changed scanlines enter the existing
        // frame transfer arena. No fence wait on the CPU, no graphics capture.
        uint32_t officeUploadNode=UINT32_MAX;
        const bool officeRead=officeVga.resource&&outputFrame.input.controlContext==ControlContext::OfficePc;
        if(officeVga.resource&&!officeVgaPending.empty()){
            constexpr UINT W=1440,H=1080,Row=W*4;
            UINT first=0,last=H;
            while(first<last&&std::memcmp(officeVgaPending.data()+size_t(first)*Row,officeVgaLast.data()+size_t(first)*Row,Row)==0)++first;
            while(last>first&&std::memcmp(officeVgaPending.data()+size_t(last-1)*Row,officeVgaLast.data()+size_t(last-1)*Row,Row)==0)--last;
            if(first<last){
                const UINT pitch=UINT(Align(Row,D3D12_TEXTURE_DATA_PITCH_ALIGNMENT));
                const auto slice=StageFrameTransfer(f,UINT64(pitch)*(last-first)+D3D12_TEXTURE_DATA_PLACEMENT_ALIGNMENT);
                const auto offset=Align(slice.offset,D3D12_TEXTURE_DATA_PLACEMENT_ALIGNMENT);
                for(UINT y=first;y<last;++y)std::memcpy(slice.data+(offset-slice.offset)+UINT64(y-first)*pitch,
                    officeVgaPending.data()+size_t(y)*Row,Row);
                officeUploadNode=frameGraph.AddPass("PC02.VGA",GraphQueue::Direct,8,
                    [&,slice,offset,pitch,first,last](const CompiledNode&,ID3D12GraphicsCommandList7* l){
                        D3D12_TEXTURE_COPY_LOCATION src{},dst{};
                        src.pResource=slice.resource;src.Type=D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
                        src.PlacedFootprint.Offset=offset;src.PlacedFootprint.Footprint={DXGI_FORMAT_R8G8B8A8_UNORM_SRGB,1440,last-first,1,pitch};
                        dst.pResource=officeVga.resource.Get();dst.Type=D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
                        l->CopyTextureRegion(&dst,0,first,0,&src,nullptr);
                    });
                frameGraph.Texture(officeUploadNode,&officeVga,officeVga.resource.Get(),officeVga.layout,GraphMode::Write,
                    D3D12_BARRIER_LAYOUT_COPY_DEST,D3D12_BARRIER_SYNC_COPY,D3D12_BARRIER_ACCESS_COPY_DEST);
                frameGraph.TransitionTexture(officeUploadNode,officeVga,D3D12_BARRIER_LAYOUT_SHADER_RESOURCE,
                    D3D12_BARRIER_SYNC_ALL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
                if(compute.serial)frameGraph.ExternalWait(officeUploadNode,compute.fence.Get(),compute.serial);
            }
        }
        std::set<uint32_t> officeReaders;
        auto useBuffer=[&](uint32_t node,ID3D12Resource* resource,GraphMode mode,D3D12_BARRIER_SYNC firstSync,D3D12_BARRIER_ACCESS firstAccess,D3D12_BARRIER_SYNC finalSync,D3D12_BARRIER_ACCESS finalAccess){
            frameGraph.Buffer(node,resource,mode,firstSync,firstAccess,finalSync,finalAccess);
            if((officeRead||officeUploadNode!=UINT32_MAX)&&resource==materials.Get()&&mode==GraphMode::Read&&officeReaders.insert(node).second){
                frameGraph.Texture(node,&officeVga,officeVga.resource.Get(),officeVga.layout,GraphMode::Read,
                    D3D12_BARRIER_LAYOUT_SHADER_RESOURCE,firstSync,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
                if(officeUploadNode!=UINT32_MAX)frameGraph.Dependency(officeUploadNode,node);
            }
        };
        auto useCutMesh=[&](uint32_t node,bool indirectDraw=true){
            if(!drawCut)return;
            useBuffer(node,cutState.Get(),GraphMode::Read,D3D12_BARRIER_SYNC_ALL_SHADING,
                D3D12_BARRIER_ACCESS_SHADER_RESOURCE,D3D12_BARRIER_SYNC_ALL_SHADING,
                D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
            if(!drawCutBlocks)return;
            for(auto* resource:{cutOriginal.Get(),cutSpatialNodes.Get(),cutCacheState.Get(),
                                cutCacheBlocks[0].Get(),cutCacheBlocks[1].Get(),cutCachePool.Get()})
                useBuffer(node,resource,GraphMode::Read,D3D12_BARRIER_SYNC_ALL_SHADING,
                    D3D12_BARRIER_ACCESS_SHADER_RESOURCE,D3D12_BARRIER_SYNC_ALL_SHADING,
                    D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
            if(indirectDraw)for(auto* resource:{cutDrawCount.Get(),cutCacheDrawArguments.Get()})
                useBuffer(node,resource,GraphMode::Read,D3D12_BARRIER_SYNC_EXECUTE_INDIRECT,
                    D3D12_BARRIER_ACCESS_INDIRECT_ARGUMENT,D3D12_BARRIER_SYNC_EXECUTE_INDIRECT,
                    D3D12_BARRIER_ACCESS_INDIRECT_ARGUMENT);
        };
        auto useTexture=[&](uint32_t node,TextureResource& resource,GraphMode mode,D3D12_BARRIER_LAYOUT layout,D3D12_BARRIER_SYNC sync,D3D12_BARRIER_ACCESS access){frameGraph.Texture(node,&resource,resource.resource.Get(),resource.layout,mode,layout,sync,access);};
        auto useVrs=[&](uint32_t node){
            if(shadingRateImage)useTexture(node,vrsImage,GraphMode::Read,
                D3D12_BARRIER_LAYOUT_SHADING_RATE_SOURCE,D3D12_BARRIER_SYNC_PIXEL_SHADING,
                D3D12_BARRIER_ACCESS_SHADING_RATE_SOURCE);
        };
        auto useTileSources=[&](uint32_t node,D3D12_BARRIER_SYNC sync){
            for(const auto& tile:f.heldTileSources)
                useBuffer(node,tile.Get(),GraphMode::Read,sync,
                    D3D12_BARRIER_ACCESS_SHADER_RESOURCE,sync,
                    D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
        };

        uint32_t lampRetirementNode=UINT32_MAX;
        if(lampRetirementParameters){
            lampRetirementNode=frameGraph.AddPass("Cut.RetireLampSource",GraphQueue::Direct,18,
                [&](const CompiledNode&,ID3D12GraphicsCommandList7* l){
                    BindCutPipeline(l,CutKernel::RetireLampSource,lampRetirementParameters);
                    l->Dispatch(1,1,1);
                });
            useBuffer(lampRetirementNode,cutCacheState.Get(),GraphMode::ReadWrite,
                D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,
                D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS);
        }
        if(previousPool){
            const auto node=frameGraph.AddPass("Cut.GrowPool",GraphQueue::Direct,19,
                [&](const CompiledNode&,ID3D12GraphicsCommandList7* l){
                    l->CopyBufferRegion(cutCachePool.Get(),0,previousPool.Get(),0,
                                        previousPool->GetDesc().Width);
                });
            useBuffer(node,previousPool.Get(),GraphMode::Read,D3D12_BARRIER_SYNC_COPY,
                D3D12_BARRIER_ACCESS_COPY_SOURCE,D3D12_BARRIER_SYNC_COPY,D3D12_BARRIER_ACCESS_COPY_SOURCE);
            useBuffer(node,cutCachePool.Get(),GraphMode::Write,D3D12_BARRIER_SYNC_COPY,
                D3D12_BARRIER_ACCESS_COPY_DEST,D3D12_BARRIER_SYNC_COPY,D3D12_BARRIER_ACCESS_COPY_DEST);
        }
        if(previousBrushes){
            const auto node=frameGraph.AddPass("Cut.GrowHistory",GraphQueue::Direct,43,
                [&](const CompiledNode&,ID3D12GraphicsCommandList7* l){
                    l->CopyBufferRegion(cutBrushes.Get(),0,previousBrushes.Get(),0,
                                        previousBrushes->GetDesc().Width);
                });
            useBuffer(node,previousBrushes.Get(),GraphMode::Read,D3D12_BARRIER_SYNC_COPY,
                D3D12_BARRIER_ACCESS_COPY_SOURCE,D3D12_BARRIER_SYNC_COPY,D3D12_BARRIER_ACCESS_COPY_SOURCE);
            useBuffer(node,cutBrushes.Get(),GraphMode::Write,D3D12_BARRIER_SYNC_COPY,
                D3D12_BARRIER_ACCESS_COPY_DEST,D3D12_BARRIER_SYNC_COPY,D3D12_BARRIER_ACCESS_COPY_DEST);
        }
        uint32_t cutBrushReadNode=UINT32_MAX;
        uint32_t cutBrushAttempts=0;

        if(resetDebris){
            const auto node=frameGraph.AddPass("Debris.Reset",GraphQueue::Direct,43,
                [&](const CompiledNode&,ID3D12GraphicsCommandList7* l){
                    Bind(l,f,false);
                    const uint32_t bindings[]{Physical(debris.eventUAV),Physical(debris.floorUAV)};
                    l->SetComputeRoot32BitConstants(1,2,bindings,0);
                    l->SetPipelineState(debrisResetPSO.Get());
                    l->Dispatch((DEBRIS_FLOOR_CELLS+63u)/64u,1,1);
                });
            for(auto* buffer:{debris.events.Get(),debris.floor.Get()})
                useBuffer(node,buffer,GraphMode::Write,
                    D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,
                    D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS);
        }

        if(resetMembrane){
            const auto offset=Reserve(f,sizeof(XMUINT4),16);
            std::memset(f.uploadGeneration->mapped+offset,0,sizeof(XMUINT4));
            const auto node=frameGraph.AddPass("Membrane.Reset",GraphQueue::Direct,43,
                [&,offset](const CompiledNode&,ID3D12GraphicsCommandList7* l){
                    l->CopyBufferRegion(membrane.events.Get(),0,f.uploadGeneration->resource.Get(),
                                        offset,sizeof(XMUINT4));
                });
            useBuffer(node,membrane.events.Get(),GraphMode::Write,D3D12_BARRIER_SYNC_COPY,
                D3D12_BARRIER_ACCESS_COPY_DEST,D3D12_BARRIER_SYNC_COPY,D3D12_BARRIER_ACCESS_COPY_DEST);
        }

        if(!dirtySurfaces.empty()&&materials){
            uint64_t count=0;
            for(const auto& range:dirtySurfaces)count+=range.count;
            const auto full=uint32_t(surfaceData.size());
            const bool denseCopy=count*2u>=full;
            const auto slice=StageFrameTransfer(f,(denseCopy?full:count)*sizeof(Surface));
            if(denseCopy)std::memcpy(slice.data,surfaceData.data(),size_t(slice.bytes));
            else{
                UINT64 offset=0;
                for(const auto& range:dirtySurfaces){
                    const UINT64 bytes=uint64_t(range.count)*sizeof(Surface);
                    std::memcpy(slice.data+offset,surfaceData.data()+range.first,size_t(bytes));
                    offset+=bytes;
                }
            }
            auto node=frameGraph.AddPass("Materials.Update",GraphQueue::Direct,9,
                [&,slice,denseCopy](const CompiledNode&,ID3D12GraphicsCommandList7* l){
                    if(denseCopy)l->CopyBufferRegion(materials.Get(),0,slice.resource,slice.offset,slice.bytes);
                    else{
                        UINT64 offset=slice.offset;
                        for(const auto& range:dirtySurfaces){
                            const UINT64 bytes=uint64_t(range.count)*sizeof(Surface);
                            l->CopyBufferRegion(materials.Get(),uint64_t(range.first)*sizeof(Surface),
                                               slice.resource,offset,bytes);
                            offset+=bytes;
                        }
                    }
                });
            useBuffer(node,materials.Get(),GraphMode::Write,D3D12_BARRIER_SYNC_COPY,
                D3D12_BARRIER_ACCESS_COPY_DEST,D3D12_BARRIER_SYNC_ALL_SHADING,
                D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
            if(compute.serial)frameGraph.ExternalWait(node,compute.fence.Get(),compute.serial);
        }
        GpuBatchTimer timer{};
        // Preserve the diagnostic pass IDs when their execution queue changes.
        auto timeGpuPass=[&](ID3D12GraphicsCommandList7* list,GraphQueue executionQueue,DirectGpuPass pass,bool end=false){
            const auto bit=DirectGpuPassBit(pass),mask=timer.PassMask(executionQueue);
            if(!(mask&bit))return;
            const auto queue=QI(executionQueue);
            const auto offset=GpuBatchTimer::DirectPassQueries(mask&(bit-1u));
            const auto query=timer.slot*GpuBatchTimer::QueriesPerSlot+2u*timer.counts[queue]+offset+uint32_t(end);
            list->EndQuery(timer.queries[queue],D3D12_QUERY_TYPE_TIMESTAMP,query);
        };
        auto timeDirectPass=[&](ID3D12GraphicsCommandList7* list,DirectGpuPass pass,bool end=false){
            timeGpuPass(list,GraphQueue::Direct,pass,end);
        };

        uint32_t coreColorNode=UINT32_MAX,smokeNode=UINT32_MAX;
        if(coreSceneWork){
            auto uploadNode=frameGraph.AddPass("Upload",GraphQueue::Copy,10,[&](const CompiledNode&,ID3D12GraphicsCommandList7* l){
                if(smokeActive)for(unsigned i=0;i<2;++i){
                    const auto& slice=f.smokeStaging[i];
                    l->CopyBufferRegion(f.smokeDevice[i].Get(),0,slice.resource,slice.offset,slice.bytes);
                }
                if(!f.uploadGeneration)Fail("frame upload generation missing");auto uploadResource=f.uploadGeneration->resource.Get();
                for(auto c:f.motionCopies)l->CopyBufferRegion(f.motionBuffer.Get(),c.start,uploadResource,f.motionOffset+c.start,c.bytes);
                for(auto c:f.boneCopies)l->CopyBufferRegion(f.boneBuffer.Get(),c.start,uploadResource,f.boneOffset+c.start,c.bytes);
                l->CopyBufferRegion(f.weightBuffer.Get(),0,uploadResource,f.weightOffset,f.weightBuffer->GetDesc().Width);
                if(f.lightCount)l->CopyBufferRegion(f.lights.Get(),0,uploadResource,f.lightsOffset,UINT64(f.lightCount)*sizeof(Light));
                if(copyStatic){if(!residentStaticInstances)Fail("persistent static scene source missing");for(const auto& range:pendingStatic){UINT64 offset=UINT64(range.first)*sizeof(GpuInstance),bytes=UINT64(range.count)*sizeof(GpuInstance);l->CopyBufferRegion(f.worldInstances.Get(),offset,residentStaticInstances.Get(),offset,bytes);}}if(f.snapshotCount)l->CopyBufferRegion(f.worldInstances.Get(),UINT64(staticCount)*sizeof(GpuInstance),uploadResource,f.objectsOffset,UINT64(f.snapshotCount)*sizeof(GpuInstance));


                for(const auto& transfer:f.tileTransfers){
                    UINT64 sourceOffset=transfer.staging.offset;
                    for(const auto& range:transfer.ranges){
                        const UINT64 destinationOffset=(UINT64(transfer.firstElement)+range.first)*
                            sizeof(GpuResidentTileGpuInstance);
                        const UINT64 bytes=UINT64(range.count)*
                            sizeof(GpuResidentTileGpuInstance);
                        l->CopyBufferRegion(transfer.buffer.Get(),destinationOffset,
                            transfer.staging.resource,sourceOffset,bytes);
                        sourceOffset+=bytes;
                    }
                }

            });
            for(auto* resource:{f.motionBuffer.Get(),f.boneBuffer.Get(),f.weightBuffer.Get()})if(resource)useBuffer(uploadNode,resource,GraphMode::Write,D3D12_BARRIER_SYNC_COPY,D3D12_BARRIER_ACCESS_COPY_DEST,D3D12_BARRIER_SYNC_COPY,D3D12_BARRIER_ACCESS_COPY_DEST);if(copyStatic||f.snapshotCount)useBuffer(uploadNode,f.worldInstances.Get(),GraphMode::Write,D3D12_BARRIER_SYNC_COPY,D3D12_BARRIER_ACCESS_COPY_DEST,D3D12_BARRIER_SYNC_COPY,D3D12_BARRIER_ACCESS_COPY_DEST);if(copyStatic)useBuffer(uploadNode,residentStaticInstances.Get(),GraphMode::Read,D3D12_BARRIER_SYNC_COPY,D3D12_BARRIER_ACCESS_COPY_SOURCE,D3D12_BARRIER_SYNC_COPY,D3D12_BARRIER_ACCESS_COPY_SOURCE);
            std::set<ID3D12Resource*> writtenResidentPages;
            for(const auto& transfer:f.tileTransfers)
                if(writtenResidentPages.insert(transfer.buffer.Get()).second)
                    useBuffer(uploadNode,transfer.buffer.Get(),GraphMode::Write,
                        D3D12_BARRIER_SYNC_COPY,D3D12_BARRIER_ACCESS_COPY_DEST,
                        D3D12_BARRIER_SYNC_COPY,D3D12_BARRIER_ACCESS_COPY_DEST);
            if(smokeActive){
                for(unsigned i=0;i<2;++i)
                    useBuffer(uploadNode,f.smokeDevice[i].Get(),GraphMode::Write,
                        D3D12_BARRIER_SYNC_COPY,D3D12_BARRIER_ACCESS_COPY_DEST,
                        D3D12_BARRIER_SYNC_COPY,D3D12_BARRIER_ACCESS_COPY_DEST);
                smokeNode=uploadNode;
            }
            if(smokeActive&&!smokeIndex.compact){
                smokeNode=frameGraph.AddPass("Smoke.Visibility",GraphQueue::Direct,57,
                    [&](const CompiledNode&,ID3D12GraphicsCommandList7* l){
                        Bind(l,f,false);
                        timeDirectPass(l,DirectGpuPass::SmokeVisibility);
                        l->SetPipelineState(smokeVisibilityPSO.Get());
                        const unsigned jobs=smokeIndex.jobs;
                        l->Dispatch(std::min(65535u,jobs),(jobs+65534u)/65535u,1);
                        timeDirectPass(l,DirectGpuPass::SmokeVisibility,true);
                    });
                frameGraph.Dependency(uploadNode,smokeNode);
                useBuffer(smokeNode,f.smokeDevice[1].Get(),GraphMode::Read,
                    D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE,
                    D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
                useBuffer(smokeNode,f.smokeDevice[2].Get(),GraphMode::Write,
                    D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,
                    D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS);
            }
            if(f.lightCount)useBuffer(uploadNode,f.lights.Get(),GraphMode::Write,D3D12_BARRIER_SYNC_COPY,D3D12_BARRIER_ACCESS_COPY_DEST,D3D12_BARRIER_SYNC_COPY,D3D12_BARRIER_ACCESS_COPY_DEST);
        }

        const auto useSmoke=[&](uint32_t node){
            if(!smokeActive)return;
            frameGraph.Dependency(smokeNode,node);
            for(unsigned i=0;i<(smokeIndex.compact?2u:3u);++i)
                useBuffer(node,f.smokeDevice[i].Get(),GraphMode::Read,
                    D3D12_BARRIER_SYNC_PIXEL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE,
                    D3D12_BARRIER_SYNC_PIXEL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
        };
        frameResources.Clear();auto frameAddress=f.uploadGeneration->resource->GetGPUVirtualAddress()+f.constantsOffset;
        frameResources.Set({GpuFrameResourceId::SceneDepth,depth.resource.Get(),GpuPublishedResourceType::Texture2D,DXGI_FORMAT_R32_FLOAT,depth.layout,depthSRV,{}, {},Dsv(depthDSV),0,0,0,renderWidth,renderHeight,viewCount});
        frameResources.Set({GpuFrameResourceId::DepthResolved,hierarchy.resource.Get(),GpuPublishedResourceType::Texture2D,DXGI_FORMAT_R32_FLOAT,hierarchy.layout,hierarchySRV,{}, {},{},0,0,0,renderWidth,renderHeight,viewCount});
        frameResources.Set({GpuFrameResourceId::HdrColor,hdr.resource.Get(),GpuPublishedResourceType::Texture2D,DXGI_FORMAT_R16G16B16A16_FLOAT,hdr.layout,MsaaSamples==1?hdrResolvedSRV:GpuResourceHandle{},MsaaSamples==1?hdrResolvedUAV:GpuResourceHandle{},Rtv(hdrRTV),{},0,0,0,renderWidth,renderHeight,viewCount});
        auto& resolvedColor=MsaaSamples>1?hdrResolved:hdr;frameResources.Set({GpuFrameResourceId::ResolvedColor,resolvedColor.resource.Get(),GpuPublishedResourceType::Texture2D,DXGI_FORMAT_R16G16B16A16_FLOAT,resolvedColor.layout,hdrResolvedSRV,hdrResolvedUAV,MsaaSamples==1?Rtv(hdrRTV):Rtv(hdrResolvedRTV), {},0,0,0,renderWidth,renderHeight,viewCount});
        auto& resolvedReflection=MsaaSamples>1?reflectionsResolved:reflections;frameResources.Set({GpuFrameResourceId::Reflections,resolvedReflection.resource.Get(),GpuPublishedResourceType::Texture2D,DXGI_FORMAT_R16G16B16A16_FLOAT,resolvedReflection.layout,reflectionsResolvedSRV,{}, {},{},0,0,0,renderWidth,renderHeight,viewCount});
        frameResources.Set({GpuFrameResourceId::ShadowAtlas,shadow.resource.Get(),GpuPublishedResourceType::Texture2D,DXGI_FORMAT_R32_FLOAT,shadow.layout,shadowSRV,{}, {},Dsv(shadowDSV),0,0,0,3072,2048,1});
        frameResources.Set({GpuFrameResourceId::Lighting,f.lights.Get(),GpuPublishedResourceType::Buffer,DXGI_FORMAT_UNKNOWN,D3D12_BARRIER_LAYOUT_COMMON,f.lightsSRV,{}, {},{},0,f.lights?f.lights->GetDesc().Width:0,0,0,0,0});
        frameResources.Set({GpuFrameResourceId::Clusters,f.clusters.Get(),GpuPublishedResourceType::Buffer,DXGI_FORMAT_UNKNOWN,D3D12_BARRIER_LAYOUT_COMMON,f.clusterSRV,f.clusterUAV,{}, {},0,f.clusters?f.clusters->GetDesc().Width:0,0,0,0,0});
        frameResources.Set({GpuFrameResourceId::ClusterIndices,f.clusterIndices.Get(),GpuPublishedResourceType::Buffer,DXGI_FORMAT_UNKNOWN,D3D12_BARRIER_LAYOUT_COMMON,f.clusterIndicesSRV,f.clusterIndicesUAV,{}, {},0,f.clusterIndices?f.clusterIndices->GetDesc().Width:0,0,0,0,0});
        frameResources.Set({GpuFrameResourceId::LightBvhNodes,f.lightBvhNodes.Get(),GpuPublishedResourceType::Buffer,DXGI_FORMAT_UNKNOWN,D3D12_BARRIER_LAYOUT_COMMON,f.lightBvhNodesSRV,f.lightBvhNodesUAV,{}, {},0,f.lightBvhNodes?f.lightBvhNodes->GetDesc().Width:0,0,0,0,0});
        frameResources.Set({GpuFrameResourceId::TLAS,f.tlas.Get(),GpuPublishedResourceType::Buffer,DXGI_FORMAT_UNKNOWN,D3D12_BARRIER_LAYOUT_COMMON,f.tlasSRV,{}, {},{},0,f.tlas?f.tlas->GetDesc().Width:0,f.tlas?f.tlas->GetGPUVirtualAddress():0,0,0,0});
        GpuFrameResource constants{GpuFrameResourceId::FrameConstants,f.uploadGeneration->resource.Get(),GpuPublishedResourceType::Buffer,DXGI_FORMAT_UNKNOWN,D3D12_BARRIER_LAYOUT_COMMON,{}, {}, {},{},f.constantsOffset,sizeof(Constants),frameAddress,0,0,0};frameResources.Set(constants);constants.id=GpuFrameResourceId::ViewConstants;frameResources.Set(constants);
        for(const auto& bound:publications)publicationCatalog.Add(bound.publication);
        GpuFrameContext domainContext{&frameResources,xr.input.frameId,renderWidth,renderHeight,xr.viewCount,frameAddress,&publicationCatalog,frameSlot,uint32_t(frames.size()),f.simulationTime};


        const bool sampleForestRay=passPlan.rayWork&&rayFrame.forestProofSlot!=Invalid;
        if(sampleForestRay&&!f.forestRayProofReadback)
            f.forestRayProofReadback=Host(sizeof(D3D12_RAYTRACING_INSTANCE_DESC)+sizeof(UINT64),D3D12_HEAP_TYPE_READBACK);
        const bool updateTlas=f.tlasBuilt&&(f.tlasPartitioned||
            (f.lastTlasCount==f.rayInstanceCount&&!rayFrame.forestAddressesChanged));
        std::vector<GpuRayDirtyRange> ptlasWrites;
        uint32_t ptlasWriteCount=0,ptlasUpdateCount=0;
        PtlasDispatch ptlasDispatch{};
        if(passPlan.rayWork&&f.tlasPartitioned){
            if(updateTlas)ptlasWrites=rayCpuDirty;
            else {
                // A source-less PTLAS build starts with inactive slots.
                // Write the used stable-slot span (including its holes),
                // not the unleased capacity reserved for future growth.
                ptlasWrites.push_back({0u,f.rayInstanceCount});
                char line[256];
                std::snprintf(line,sizeof(line),
                    "mg2_a16 ptlas_full render=%llu frame_slot=%u slots=%u capacity=%u writes=%u spare_skipped=%u\r\n",
                    static_cast<unsigned long long>(frameNumber),frameSlot,f.rayInstanceCount,
                    f.ptlasCapacity,f.rayInstanceCount,f.ptlasCapacity-f.rayInstanceCount);
                DiagnosticLine(line);
            }
            for(const auto& range:ptlasWrites)ptlasWriteCount+=range.count;
            if(updateTlas)for(const auto& range:rayFrame.blasDirty)ptlasUpdateCount+=range.count;
            ptlasDispatch=PreparePtlasDispatch(f,ptlasWriteCount,ptlasUpdateCount);
        }
        const uint32_t ptlasOpCount=ptlasWriteCount+ptlasUpdateCount;
        const auto tlasPass=updateTlas?DirectGpuPass::TlasUpdate:DirectGpuPass::TlasBuild;
        if(coreSceneWork&&!f.deformationWork.Empty()){
            auto deformNode=frameGraph.AddPass("Deform",GraphQueue::Compute,15,[&](const CompiledNode&,ID3D12GraphicsCommandList7* l){
                Bind(l,f,false);l->SetComputeRoot32BitConstants(1,4,params,0);
                l->SetPipelineState(deformPSO.Get());
                for(uint32_t dynamicIndex:f.deformationWork.Active()){uint32_t mesh=dynamicMeshes[dynamicIndex];l->SetComputeRoot32BitConstant(1,mesh,2);l->Dispatch((meshes.ranges[mesh].vertexCount+63)/64,1,1);}
                BBarrier(l,f.dynamicVertices.Get(),D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
                l->SetPipelineState(deformBoundsPSO.Get());
                for(uint32_t dynamicIndex:f.deformationWork.Active()){uint32_t mesh=dynamicMeshes[dynamicIndex];l->SetComputeRoot32BitConstant(1,mesh,2);l->Dispatch(1,1,1);}
                BBarrier(l,f.deformedBounds.Get(),D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
            });
            for(auto* resource:{f.motionBuffer.Get(),f.boneBuffer.Get(),f.weightBuffer.Get()})useBuffer(deformNode,resource,GraphMode::Read,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
            for(auto* resource:{f.dynamicVertices.Get(),f.deformedBounds.Get()})useBuffer(deformNode,resource,GraphMode::Write,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
        }


        if(coreSceneWork&&f.cpuCount){
            auto cpuVisibilityNode=frameGraph.AddPass("CpuScene.Visibility",GraphQueue::Compute,20,[&](const CompiledNode&,ID3D12GraphicsCommandList7* l){
                Bind(l,f,false);
                l->SetComputeRoot32BitConstants(1,4,params,0);
                l->SetPipelineState(hotDataPSO.Get());
                dispatchCameraRanges(l);
                for(auto* resource:{f.hotBounds.Get(),f.hotMeshes.Get()})
                    BBarrier(l,resource,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
                ClearCount(l,f.cpuVisibility.depthCount.Get(),f.cpuVisibility.depthCountUAV);
                if(depthSample&&!splitDepth)ClearCount(l,f.depthStats.Get(),f.depthStatsUAV);
                l->SetPipelineState(cullPSO.Get());
                l->SetComputeRoot32BitConstant(1,splitDepth?8u:3u,1);
                dispatchCameraRanges(l);
                ArgumentsReady(l,f.cpuVisibility.depthArguments.Get(),f.cpuVisibility.depthCount.Get());
                if(depthSample&&!splitDepth){
                    BBarrier(l,f.depthStats.Get(),D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_SYNC_COPY,
                        D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,D3D12_BARRIER_ACCESS_COPY_SOURCE);
                    l->CopyBufferRegion(f.depthStatsReadback.Get(),0,f.depthStats.Get(),0,
                        uint64_t(DepthStatWords)*sizeof(uint32_t));
                }
            });
            if(depthSample&&!splitDepth){
                depthSampleNode=cpuVisibilityNode;
                useBuffer(cpuVisibilityNode,f.depthStats.Get(),GraphMode::Write,
                    D3D12_BARRIER_SYNC_CLEAR_UNORDERED_ACCESS_VIEW,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,
                    D3D12_BARRIER_SYNC_COPY,D3D12_BARRIER_ACCESS_COPY_SOURCE);
            }
            useTileSources(cpuVisibilityNode,D3D12_BARRIER_SYNC_COMPUTE_SHADING);
            if(splitDepth)useBuffer(cpuVisibilityNode,materials.Get(),GraphMode::Read,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
            useBuffer(cpuVisibilityNode,f.worldInstances.Get(),GraphMode::Read,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
            useBuffer(cpuVisibilityNode,f.deformedBounds.Get(),GraphMode::Read,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
            for(auto* resource:{f.hotBounds.Get(),f.hotMeshes.Get()})
                useBuffer(cpuVisibilityNode,resource,GraphMode::Write,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
            for(auto* resource:{f.cpuVisibility.depthArguments.Get(),f.cpuVisibility.depthCount.Get()})
                useBuffer(cpuVisibilityNode,resource,GraphMode::Write,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,D3D12_BARRIER_SYNC_EXECUTE_INDIRECT,D3D12_BARRIER_ACCESS_INDIRECT_ARGUMENT);
            useBuffer(cpuVisibilityNode,f.cpuVisibility.batchVisibility.Get(),GraphMode::Write,
                D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,
                D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
        }


        if(splitDepth){
            // Draw exact opaque seeds, then prove occlusion against this frame,
            // never against stale depth or an approximated occluder volume.
            const auto seedNode=frameGraph.AddPass("CpuScene.DepthOccluders",GraphQueue::Direct,21,[&](const CompiledNode&,ID3D12GraphicsCommandList7* l){
                timeDirectPass(l,DirectGpuPass::CpuDepth);
                timeDirectPass(l,DirectGpuPass::DepthOccluders);
                Bind(l,f,true);Viewport(l,renderWidth,renderHeight);
                auto handle=Dsv(depthDSV);
                l->ClearDepthStencilView(handle,D3D12_CLEAR_FLAG_DEPTH,0,0,0,nullptr);
                if(solarSamplesActive){
                    const auto target=Rtv(solarReceiversRTV);const float zero[4]{};
                    l->ClearRenderTargetView(target,zero,0,nullptr);
                    l->OMSetRenderTargets(1,&target,FALSE,&handle);
                }else l->OMSetRenderTargets(0,nullptr,FALSE,&handle);
                l->SetPipelineState(solarSamplesActive?solarDepthSeedPSO.Get():depthSeedPSO.Get());
                l->SetGraphicsRoot32BitConstants(1,4,params,0);
                l->SetGraphicsRoot32BitConstant(1,0,4);
                l->ExecuteIndirect(indirect.Get(),f.cpuCount,f.cpuVisibility.depthArguments.Get(),0,f.cpuVisibility.depthCount.Get(),0);
                timeDirectPass(l,DirectGpuPass::DepthOccluders,true);
            });
            useCutMesh(seedNode,false);
            useTileSources(seedNode,D3D12_BARRIER_SYNC_ALL_SHADING);
            for(auto* resource:{materials.Get(),f.worldInstances.Get(),f.dynamicVertices.Get(),f.hotMeshes.Get()})
                useBuffer(seedNode,resource,GraphMode::Read,D3D12_BARRIER_SYNC_ALL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE,D3D12_BARRIER_SYNC_ALL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
            for(auto* resource:{f.cpuVisibility.depthArguments.Get(),f.cpuVisibility.depthCount.Get()})
                useBuffer(seedNode,resource,GraphMode::Read,D3D12_BARRIER_SYNC_EXECUTE_INDIRECT,D3D12_BARRIER_ACCESS_INDIRECT_ARGUMENT,D3D12_BARRIER_SYNC_EXECUTE_INDIRECT,D3D12_BARRIER_ACCESS_INDIRECT_ARGUMENT);
            useTexture(seedNode,depth,GraphMode::Write,D3D12_BARRIER_LAYOUT_DEPTH_STENCIL_WRITE,D3D12_BARRIER_SYNC_DEPTH_STENCIL,D3D12_BARRIER_ACCESS_DEPTH_STENCIL_WRITE);
            if(solarSamplesActive)useTexture(seedNode,solarReceivers,GraphMode::Write,
                D3D12_BARRIER_LAYOUT_RENDER_TARGET,D3D12_BARRIER_SYNC_RENDER_TARGET,D3D12_BARRIER_ACCESS_RENDER_TARGET);
            frameGraph.TransitionTexture(seedNode,depth,D3D12_BARRIER_LAYOUT_SHADER_RESOURCE,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
            const auto earlyVisibility=frameGraph.AddPass("CpuScene.EarlyVisibility",GraphQueue::Compute,22,[&](const CompiledNode& compiled,ID3D12GraphicsCommandList7* l){
                Bind(l,f,false);l->SetComputeRoot32BitConstants(1,4,params,0);
                l->SetPipelineState(depthResolvePSO.Get());
                l->Dispatch((renderWidth+7)/8,(renderHeight+7)/8,viewCount);
                EmitBarriers(l,compiled.barriersDuring[0]);
                l->SetPipelineState(hizPSO.Get());
                for(uint32_t mip=1;mip<renderMips;++mip){
                    l->SetComputeRoot32BitConstant(1,mip,1);
                    l->Dispatch((std::max(1u,renderWidth>>mip)+7)/8,(std::max(1u,renderHeight>>mip)+7)/8,viewCount);
                    EmitBarriers(l,compiled.barriersDuring[mip]);
                }
                for(uint32_t mip=renderMips;mip<mips;++mip)EmitBarriers(l,compiled.barriersDuring[mip]);
                if(rasterActive)ClearCount(l,f.cpuVisibility.cullCount.Get(),f.cpuVisibility.cullCountUAV);
                ClearCount(l,f.cpuVisibility.depthCount.Get(),f.cpuVisibility.depthCountUAV);
                if(depthSample)ClearCount(l,f.depthStats.Get(),f.depthStatsUAV);
                l->SetPipelineState(cullPSO.Get());
                l->SetComputeRoot32BitConstants(1,4,params,0);
                l->SetComputeRoot32BitConstant(1,9,1);
                l->SetComputeRoot32BitConstant(1,rasterActive?2u:(hybridDepth?1u:0u),3);
                dispatchCameraRanges(l);
                if(!rasterActive)ArgumentsReady(l,f.cpuVisibility.depthArguments.Get(),f.cpuVisibility.depthCount.Get());
                if(depthSample&&!rasterActive){
                    BBarrier(l,f.depthStats.Get(),D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_SYNC_COPY,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,D3D12_BARRIER_ACCESS_COPY_SOURCE);
                    l->CopyBufferRegion(f.depthStatsReadback.Get(),0,f.depthStats.Get(),0,uint64_t(DepthStatWords)*sizeof(uint32_t));
                }
            });
            frameGraph.Dependency(seedNode,earlyVisibility);
            useTexture(earlyVisibility,depth,GraphMode::Read,D3D12_BARRIER_LAYOUT_SHADER_RESOURCE,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
            useTexture(earlyVisibility,hierarchy,GraphMode::Write,D3D12_BARRIER_LAYOUT_UNORDERED_ACCESS,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS);
            for(uint32_t mip=0;mip<mips;++mip){
                D3D12_BARRIER_SUBRESOURCE_RANGE range{};range.IndexOrFirstMipLevel=mip;range.NumMipLevels=1;range.NumArraySlices=viewCount;range.NumPlanes=1;
                frameGraph.TransitionTextureSubresource(earlyVisibility,hierarchy,range,D3D12_BARRIER_LAYOUT_UNORDERED_ACCESS,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,D3D12_BARRIER_LAYOUT_SHADER_RESOURCE,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE,mip+1==mips);
            }
            useTileSources(earlyVisibility,D3D12_BARRIER_SYNC_COMPUTE_SHADING);
            for(auto* resource:{materials.Get(),f.worldInstances.Get(),f.hotBounds.Get(),f.hotMeshes.Get()})
                useBuffer(earlyVisibility,resource,GraphMode::Read,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
            if(rasterActive){
                for(auto* resource:{f.cpuVisibility.cullArguments.Get(),f.cpuVisibility.cullCount.Get()})
                    useBuffer(earlyVisibility,resource,GraphMode::Write,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS);
            }
            for(auto* resource:{f.cpuVisibility.depthArguments.Get(),f.cpuVisibility.depthCount.Get()})
                useBuffer(earlyVisibility,resource,GraphMode::Write,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,
                    rasterActive?D3D12_BARRIER_SYNC_COMPUTE_SHADING:D3D12_BARRIER_SYNC_EXECUTE_INDIRECT,
                    rasterActive?D3D12_BARRIER_ACCESS_UNORDERED_ACCESS:D3D12_BARRIER_ACCESS_INDIRECT_ARGUMENT);
            useBuffer(earlyVisibility,f.cpuVisibility.batchVisibility.Get(),GraphMode::Write,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,D3D12_BARRIER_SYNC_COMPUTE_SHADING,rasterActive?D3D12_BARRIER_ACCESS_UNORDERED_ACCESS:D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
            if(depthSample){
                if(!rasterActive)depthSampleNode=earlyVisibility;
                useBuffer(earlyVisibility,f.depthStats.Get(),GraphMode::Write,D3D12_BARRIER_SYNC_CLEAR_UNORDERED_ACCESS_VIEW,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,
                    rasterActive?D3D12_BARRIER_SYNC_COMPUTE_SHADING:D3D12_BARRIER_SYNC_COPY,
                    rasterActive?D3D12_BARRIER_ACCESS_UNORDERED_ACCESS:D3D12_BARRIER_ACCESS_COPY_SOURCE);
            }
            if(rasterActive){
                // Keep raster and its compute finalization on Direct: no
                // extra cross-queue round trip after the proxy draw.
                const auto rasterNode=frameGraph.AddPass("CpuScene.RasterOcclusion",GraphQueue::Direct,22,[&](const CompiledNode&,ID3D12GraphicsCommandList7* l){
                    timeDirectPass(l,DirectGpuPass::RasterTotal);
                    Bind(l,f,false);
                    l->SetPipelineState(cullPSO.Get());
                    l->SetComputeRoot32BitConstants(1,4,params,0);
                    l->SetComputeRoot32BitConstant(1,11u,1);
                    l->Dispatch(1,1,1);
                    BBarrier(l,f.cpuVisibility.cullArguments.Get(),D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_SYNC_ALL_SHADING,
                        D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS);
                    BBarrier(l,f.cpuVisibility.cullCount.Get(),D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_SYNC_EXECUTE_INDIRECT,
                        D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,D3D12_BARRIER_ACCESS_INDIRECT_ARGUMENT);
                    timeDirectPass(l,DirectGpuPass::RasterCull);
                    Bind(l,f,true);Viewport(l,renderWidth,renderHeight);bindVrs(l,true);
                    const auto dsv=Dsv(depthReadDSV);
                    l->OMSetRenderTargets(0,nullptr,FALSE,&dsv);
                    l->SetPipelineState(rasterOcclusionPSO.Get());
                    l->SetGraphicsRoot32BitConstants(1,4,params,0);
                    l->ExecuteIndirect(indirect.Get(),1u,f.cpuVisibility.cullCount.Get(),0,nullptr,0);
                    timeDirectPass(l,DirectGpuPass::RasterCull,true);
                    BBarrier(l,f.cpuVisibility.batchVisibility.Get(),D3D12_BARRIER_SYNC_PIXEL_SHADING,D3D12_BARRIER_SYNC_COMPUTE_SHADING,
                        D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS);
                    Bind(l,f,false);
                    l->SetPipelineState(cullPSO.Get());
                    l->SetComputeRoot32BitConstants(1,4,params,0);
                    l->SetComputeRoot32BitConstant(1,10u,1);
                    l->ExecuteIndirect(dispatchIndirect.Get(),1u,f.cpuVisibility.cullCount.Get(),16u,nullptr,0);
                    ArgumentsReady(l,f.cpuVisibility.depthArguments.Get(),f.cpuVisibility.depthCount.Get());
                    if(depthSample){
                        BBarrier(l,f.depthStats.Get(),D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_SYNC_COPY,
                            D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,D3D12_BARRIER_ACCESS_COPY_SOURCE);
                        l->CopyBufferRegion(f.depthStatsReadback.Get(),0,f.depthStats.Get(),0,uint64_t(DepthStatWords)*sizeof(uint32_t));
                    }
                    timeDirectPass(l,DirectGpuPass::RasterTotal,true);
                });
                frameGraph.Dependency(earlyVisibility,rasterNode);
                useTileSources(rasterNode,D3D12_BARRIER_SYNC_ALL_SHADING);
                for(auto* resource:{f.worldInstances.Get(),f.hotBounds.Get(),f.hotMeshes.Get()})
                    useBuffer(rasterNode,resource,GraphMode::Read,D3D12_BARRIER_SYNC_ALL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE,D3D12_BARRIER_SYNC_ALL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
                useBuffer(rasterNode,f.cpuVisibility.cullArguments.Get(),GraphMode::ReadWrite,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,D3D12_BARRIER_SYNC_ALL_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS);
                useBuffer(rasterNode,f.cpuVisibility.cullCount.Get(),GraphMode::ReadWrite,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,D3D12_BARRIER_SYNC_EXECUTE_INDIRECT,D3D12_BARRIER_ACCESS_INDIRECT_ARGUMENT);
                useBuffer(rasterNode,f.cpuVisibility.batchVisibility.Get(),GraphMode::ReadWrite,D3D12_BARRIER_SYNC_ALL_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS);
                for(auto* resource:{f.cpuVisibility.depthArguments.Get(),f.cpuVisibility.depthCount.Get()})
                    useBuffer(rasterNode,resource,GraphMode::ReadWrite,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,D3D12_BARRIER_SYNC_EXECUTE_INDIRECT,D3D12_BARRIER_ACCESS_INDIRECT_ARGUMENT);
                useTexture(rasterNode,depth,GraphMode::Read,D3D12_BARRIER_LAYOUT_DEPTH_STENCIL_READ,D3D12_BARRIER_SYNC_DEPTH_STENCIL,D3D12_BARRIER_ACCESS_DEPTH_STENCIL_READ);
                if(depthSample){
                    depthSampleNode=rasterNode;
                    useBuffer(rasterNode,f.depthStats.Get(),GraphMode::ReadWrite,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,D3D12_BARRIER_SYNC_COPY,D3D12_BARRIER_ACCESS_COPY_SOURCE);
                }
            }
        }

        if(coreSceneWork&&f.cpuCount){
            auto cpuDepthNode=frameGraph.AddPass("CpuScene.Depth",GraphQueue::Direct,23,[&](const CompiledNode&,ID3D12GraphicsCommandList7* l){
                if(!splitDepth)timeDirectPass(l,DirectGpuPass::CpuDepth);
                Bind(l,f,true);
                Viewport(l,renderWidth,renderHeight);
                auto depthHandle=Dsv(depthDSV);
                if(!splitDepth)l->ClearDepthStencilView(depthHandle,D3D12_CLEAR_FLAG_DEPTH,0,0,0,nullptr);
                if(solarSamplesActive){
                    const auto target=Rtv(solarReceiversRTV);const float zero[4]{};
                    if(!splitDepth)l->ClearRenderTargetView(target,zero,0,nullptr);
                    l->OMSetRenderTargets(1,&target,FALSE,&depthHandle);
                }else l->OMSetRenderTargets(0,nullptr,FALSE,&depthHandle);
                l->SetPipelineState(solarSamplesActive?solarDepthPSO.Get():depthPSO.Get());
                l->SetGraphicsRoot32BitConstants(1,4,params,0);
                l->SetGraphicsRoot32BitConstant(1,0,4);
                l->SetGraphicsRoot32BitConstant(1,splitDepth?9u:0u,1);
                timeDirectPass(l,DirectGpuPass::DepthRemaining);
                l->ExecuteIndirect(indirect.Get(),f.cpuCount,f.cpuVisibility.depthArguments.Get(),0,f.cpuVisibility.depthCount.Get(),0);
                timeDirectPass(l,DirectGpuPass::DepthRemaining,true);
                if(drawCutBlocks){
                    timeDirectPass(l,DirectGpuPass::DepthCut);
                    // CutDepth has no receiver MRT; regular samples remain valid only
                    // where their depth/owner checks and local cut-ray bounds allow reuse.
                    if(solarSamplesActive)l->OMSetRenderTargets(0,nullptr,FALSE,&depthHandle);
                    l->SetPipelineState(cutDepthPSO.Get());
                    l->SetGraphicsRoot32BitConstant(1,2,4);
                    l->ExecuteIndirect(cutBlockIndirect.Get(),cutRange.count,
                        cutCacheDrawArguments.Get(),cutDrawOffset,cutDrawCount.Get(),0);
                    l->SetGraphicsRoot32BitConstant(1,0,4);
                    timeDirectPass(l,DirectGpuPass::DepthCut,true);
                }
                timeDirectPass(l,DirectGpuPass::CpuDepth,true);
            });
            useCutMesh(cpuDepthNode);
            useBuffer(cpuDepthNode,f.hotMeshes.Get(),GraphMode::Read,D3D12_BARRIER_SYNC_ALL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE,D3D12_BARRIER_SYNC_ALL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
            if(splitDepth)useTexture(cpuDepthNode,hierarchy,GraphMode::Read,D3D12_BARRIER_LAYOUT_SHADER_RESOURCE,D3D12_BARRIER_SYNC_ALL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
            useTileSources(cpuDepthNode,D3D12_BARRIER_SYNC_ALL_SHADING);
            useBuffer(cpuDepthNode,materials.Get(),GraphMode::Read,D3D12_BARRIER_SYNC_ALL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE,D3D12_BARRIER_SYNC_ALL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
            useBuffer(cpuDepthNode,f.worldInstances.Get(),GraphMode::Read,D3D12_BARRIER_SYNC_ALL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE,D3D12_BARRIER_SYNC_ALL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
            useBuffer(cpuDepthNode,f.dynamicVertices.Get(),GraphMode::Read,D3D12_BARRIER_SYNC_ALL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE,D3D12_BARRIER_SYNC_ALL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
            for(auto* resource:{f.cpuVisibility.depthArguments.Get(),f.cpuVisibility.depthCount.Get()})
                useBuffer(cpuDepthNode,resource,GraphMode::Read,D3D12_BARRIER_SYNC_EXECUTE_INDIRECT,D3D12_BARRIER_ACCESS_INDIRECT_ARGUMENT,D3D12_BARRIER_SYNC_EXECUTE_INDIRECT,D3D12_BARRIER_ACCESS_INDIRECT_ARGUMENT);
            if(solarSamplesActive)useTexture(cpuDepthNode,solarReceivers,splitDepth?GraphMode::ReadWrite:GraphMode::Write,
                D3D12_BARRIER_LAYOUT_RENDER_TARGET,D3D12_BARRIER_SYNC_RENDER_TARGET,D3D12_BARRIER_ACCESS_RENDER_TARGET);
            useTexture(cpuDepthNode,depth,splitDepth?GraphMode::ReadWrite:GraphMode::Write,D3D12_BARRIER_LAYOUT_DEPTH_STENCIL_WRITE,D3D12_BARRIER_SYNC_DEPTH_STENCIL,D3D12_BARRIER_ACCESS_DEPTH_STENCIL_READ|D3D12_BARRIER_ACCESS_DEPTH_STENCIL_WRITE);
        }


        DomainPassBuilder domainBuilder(*this);domainBuilder.SetDomain(meshDomain->Identity());meshDomain->BuildPasses(domainBuilder,domainContext);domainBuilder.SetDomain(GpuDomainId::Invalid);




        f.lightBvhRefitEligible=false;
        f.lightBvhRefitReused=false;
        const bool bvhSortNeeded=useLightBvh&&AddLightBvhPass(f,coreSceneWork);

        if(coreSceneWork){


            if(f.instanceCount>f.cpuCount){
                auto publishedNode=frameGraph.AddPass("MeshSolid.Visibility",GraphQueue::Compute,25,[&](const CompiledNode&,ID3D12GraphicsCommandList7* l){
                    Bind(l,f,false);
                    l->SetComputeRoot32BitConstants(1,4,params,0);
                    auto dispatchGpu=[&](uint32_t passIndex){
                        l->SetComputeRoot32BitConstant(1,passIndex,1);
                        for(const auto& bound:meshDomain->Bindings()){
                            l->SetComputeRoot32BitConstant(1,bound.base,0);
                            l->SetComputeRoot32BitConstant(1,Invalid,2);
                            uint64_t controlBase=uint64_t(bound.controlSlot)*GpuMeshPublicationAbi::ControlBytes+GpuMeshPublicationAbi::MetadataBytes;
                            l->ExecuteIndirect(dispatchIndirect.Get(),1,f.streamControl.Get(),controlBase+GpuMeshPublicationAbi::ActiveDispatchOffset,nullptr,0);
                        }
                        l->SetComputeRoot32BitConstants(1,4,params,0);
                    };
                    l->SetPipelineState(hotDataPSO.Get());
                    dispatchGpu(0);
                    for(auto* resource:{f.hotBounds.Get(),f.hotMeshes.Get()})
                        BBarrier(l,resource,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
                    ClearCount(l,f.publishedVisibility.depthCount.Get(),f.publishedVisibility.depthCountUAV);
                    l->SetPipelineState(cullPSO.Get());
                    dispatchGpu(4);
                    ArgumentsReady(l,f.publishedVisibility.depthArguments.Get(),f.publishedVisibility.depthCount.Get());
                });
                useBuffer(publishedNode,f.streamControl.Get(),GraphMode::Read,D3D12_BARRIER_SYNC_EXECUTE_INDIRECT,D3D12_BARRIER_ACCESS_INDIRECT_ARGUMENT,D3D12_BARRIER_SYNC_EXECUTE_INDIRECT,D3D12_BARRIER_ACCESS_INDIRECT_ARGUMENT);
                useBuffer(publishedNode,f.publishedInstances.Get(),GraphMode::Read,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
                useBuffer(publishedNode,f.deformedBounds.Get(),GraphMode::Read,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
                for(auto* resource:{f.hotBounds.Get(),f.hotMeshes.Get()})
                    useBuffer(publishedNode,resource,GraphMode::ReadWrite,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
                for(auto* resource:{f.publishedVisibility.depthArguments.Get(),f.publishedVisibility.depthCount.Get()})
                    useBuffer(publishedNode,resource,GraphMode::Write,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,D3D12_BARRIER_SYNC_EXECUTE_INDIRECT,D3D12_BARRIER_ACCESS_INDIRECT_ARGUMENT);
            }

            if(passPlan.rayWork||passPlan.rayMapWork){
            auto computeNode=frameGraph.AddPass("DeformCull",GraphQueue::Compute,30,[&](const CompiledNode&,ID3D12GraphicsCommandList7* l){
                Bind(l,f,false);
                l->SetComputeRoot32BitConstants(1,4,params,0);
                if(passPlan.rayMapWork){
                    l->SetPipelineState(rayMapFillPSO.Get());
                    for(const auto& segment:f.dirtyRayMapSegments){
                        uint32_t mapArgs[4]{
                            segment.compactFirst,segment.renderFirst,segment.count,
                            Physical(f.rayMapUAV)};
                        l->SetComputeRoot32BitConstants(1,4,mapArgs,0);
                        const uint32_t groups=(segment.count+63u)/64u;
                        l->Dispatch(std::min(groups,65535u),
                                    (groups+65534u)/65535u,1);
                    }
                    if(passPlan.rayWork)BBarrier(l,f.rayInstanceMap.Get(),
                        D3D12_BARRIER_SYNC_COMPUTE_SHADING,
                        D3D12_BARRIER_SYNC_COMPUTE_SHADING,
                        D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,
                        D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
                }
                if(!passPlan.rayWork)return;
                l->SetPipelineState(rayBuildPSO.Get());
                const auto buildRanges=[&](const auto& ranges){
                    for(const auto& range:ranges){
                        l->SetComputeRoot32BitConstant(1,range.first,0);l->SetComputeRoot32BitConstant(1,range.count,2);
                        const uint32_t groups=(range.count+63u)/64u;
                        l->Dispatch(std::min(groups,65535u),(groups+65534u)/65535u,1);
                    }
                };
                if(nativeEarthTlas&&moveTraceBase){
                    // All descriptors must agree with the new origin, even
                    // immutable terrain and slots not in the dirty delta.
                    const std::array<GpuRayDirtyRange,1> all{{{0u,f.rayInstanceCount}}};
                    buildRanges(all);
                }else{buildRanges(rayCpuDirty);buildRanges(rayFrame.blasDirty);}
                if(f.tlasPartitioned&&ptlasOpCount){
                    BBarrier(l,f.rayDescriptors.Get(),D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS);
                    l->SetPipelineState(ptlasPackPSO.Get());
                    uint32_t base=0;
                    const auto packRanges=[&](const auto& ranges,bool addressOnly){
                        for(const auto& range:ranges){
                            const uint32_t args[5]{range.first,base,range.count|(addressOnly?0x80000000u:0u),
                                Physical(f.ptlasWriteUAV),Physical(f.ptlasCentersSRV)};
                            l->SetComputeRoot32BitConstants(1,5,args,0);
                            const uint32_t groups=(range.count+63u)/64u;
                            l->Dispatch(std::min(groups,65535u),(groups+65534u)/65535u,1);
                            base+=range.count*(addressOnly?16u:104u);
                        }
                    };
                    packRanges(ptlasWrites,false);
                    if(ptlasUpdateCount){
                        base=(base+15u)&~15u;
                        packRanges(rayFrame.blasDirty,true);
                    }
                }
                l->SetComputeRoot32BitConstants(1,4,params,0);
            });
            useBuffer(computeNode,f.rayInstanceMap.Get(),
                passPlan.rayMapWork?(passPlan.rayWork?GraphMode::ReadWrite:GraphMode::Write):GraphMode::Read,
                D3D12_BARRIER_SYNC_COMPUTE_SHADING,
                passPlan.rayMapWork?(passPlan.rayWork?
                    D3D12_BARRIER_ACCESS_UNORDERED_ACCESS|D3D12_BARRIER_ACCESS_SHADER_RESOURCE:
                    D3D12_BARRIER_ACCESS_UNORDERED_ACCESS):D3D12_BARRIER_ACCESS_SHADER_RESOURCE,
                D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
            if(passPlan.rayWork)useBuffer(computeNode,materials.Get(),GraphMode::Read,
                D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE,
                D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
            if(passPlan.rayWork)useTileSources(computeNode,D3D12_BARRIER_SYNC_COMPUTE_SHADING);
            if(passPlan.rayWork&&f.cpuCount)
                useBuffer(computeNode,f.worldInstances.Get(),GraphMode::Read,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
            if(passPlan.rayWork&&f.instanceCount>f.cpuCount)
                useBuffer(computeNode,f.publishedInstances.Get(),GraphMode::Read,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);if(passPlan.rayWork)useBuffer(computeNode,f.rayDescriptors.Get(),f.tlasPartitioned?GraphMode::ReadWrite:GraphMode::Write,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS);
            if(ptlasOpCount)useBuffer(computeNode,f.ptlasWriteArgs.Get(),GraphMode::Write,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS);
            }

            const bool dynamicRayWork=passPlan.rayQueries&&!f.blasWork.Empty();
            uint32_t rayBuildNode=Invalid;
            if(dynamicRayWork||passPlan.rayWork){
                rayBuildNode=frameGraph.AddPass("DXR.Acceleration",GraphQueue::Compute,31,[&,dynamicRayWork](const CompiledNode&,ID3D12GraphicsCommandList7* l){
                if(dynamicRayWork){
                    timeGpuPass(l,GraphQueue::Compute,DirectGpuPass::DynamicBlas);
                    BuildDynamic(l,f);
                    timeGpuPass(l,GraphQueue::Compute,DirectGpuPass::DynamicBlas,true);
                }
                if(passPlan.rayWork){
                    timeGpuPass(l,GraphQueue::Compute,tlasPass);
                    if(f.tlasPartitioned){
                        BuildPtlas(f,l,updateTlas,ptlasDispatch);
                    }else{
                    D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_DESC build{};
                    build.Inputs.Type=D3D12_RAYTRACING_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL;
                    build.Inputs.Flags=D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_ALLOW_UPDATE|D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_PREFER_FAST_TRACE;
                    build.Inputs.DescsLayout=D3D12_ELEMENTS_LAYOUT_ARRAY;
                    build.Inputs.NumDescs=f.rayInstanceCount;
                    build.Inputs.InstanceDescs=f.rayDescriptors->GetGPUVirtualAddress();
                    build.DestAccelerationStructureData=f.tlas->GetGPUVirtualAddress();
                    build.ScratchAccelerationStructureData=f.scratch->GetGPUVirtualAddress();
                    if(updateTlas){
                        build.SourceAccelerationStructureData=build.DestAccelerationStructureData;
                        build.Inputs.Flags|=D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_PERFORM_UPDATE;
                    }
                    l->BuildRaytracingAccelerationStructure(&build,0,nullptr);
                    }
                    BBarrier(l,f.tlas.Get(),D3D12_BARRIER_SYNC_BUILD_RAYTRACING_ACCELERATION_STRUCTURE,D3D12_BARRIER_SYNC_ALL_SHADING,D3D12_BARRIER_ACCESS_RAYTRACING_ACCELERATION_STRUCTURE_WRITE,D3D12_BARRIER_ACCESS_RAYTRACING_ACCELERATION_STRUCTURE_READ);
                    timeGpuPass(l,GraphQueue::Compute,tlasPass,true);
                }
                });
                constexpr auto buildSync=D3D12_BARRIER_SYNC_BUILD_RAYTRACING_ACCELERATION_STRUCTURE;
                constexpr auto inputRead=D3D12_BARRIER_ACCESS_SHADER_RESOURCE;
                // BLAS results and both scratch buffers are private to this
                // retired frame slot; BuildDynamic publishes the BLAS writes
                // together before the dependent top-level build.
                if(dynamicRayWork){
                    useBuffer(rayBuildNode,f.dynamicVertices.Get(),GraphMode::Read,buildSync,inputRead,buildSync,inputRead);
                    useBuffer(rayBuildNode,indices.Get(),GraphMode::Read,buildSync,inputRead,buildSync,inputRead);
                }
                if(passPlan.rayWork){
                    useBuffer(rayBuildNode,f.rayDescriptors.Get(),GraphMode::Read,buildSync,inputRead,buildSync,inputRead);
                    if(ptlasOpCount)useBuffer(rayBuildNode,f.ptlasWriteArgs.Get(),GraphMode::Read,buildSync,inputRead,buildSync,inputRead);
                    useBuffer(rayBuildNode,f.tlas.Get(),GraphMode::ReadWrite,buildSync,
                        D3D12_BARRIER_ACCESS_RAYTRACING_ACCELERATION_STRUCTURE_READ|D3D12_BARRIER_ACCESS_RAYTRACING_ACCELERATION_STRUCTURE_WRITE,
                        D3D12_BARRIER_SYNC_ALL_SHADING,D3D12_BARRIER_ACCESS_RAYTRACING_ACCELERATION_STRUCTURE_READ);
                }
            }
            // A BLAS-only update can change traversal without rewriting TLAS.
            // In that case the TLAS buffer declaration alone cannot carry
            // the publication dependency to its consumers.
            auto waitRayBuild=[&](uint32_t node){
                if(rayBuildNode!=Invalid&&!passPlan.rayWork)frameGraph.Dependency(rayBuildNode,node);
            };
            auto depthNode=frameGraph.AddPass("Depth",GraphQueue::Direct,40,[&](const CompiledNode& compiled,ID3D12GraphicsCommandList7* l){
                Bind(l,f,true);
                l->SetGraphicsRoot32BitConstants(1,4,params,0);
                if(shadowWork){
                    timeDirectPass(l,DirectGpuPass::ReviewShadows);
                    auto dsv=Dsv(shadowDSV);l->OMSetRenderTargets(0,nullptr,FALSE,&dsv);
                    if(f.cpuCount)Bind(l,f,false);
                    bool firstShadow=true;
                    for(uint32_t slot=0;slot<ShadowSlots;++slot){
                        const uint32_t slotBit=1u<<slot;
                        if(!(shadowWork&slotBit))continue;
                        const bool predicated=(predicatedShadowSlots&slotBit)!=0;
                        const UINT64 predicateBase=UINT64(slot)*CutShadowPredicatesPerSlot*sizeof(uint64_t);
                        uint32_t x=(slot%2)*1536,y=(slot/2)*1024;
                        if(!predicated){
                            D3D12_RECT rectangle{LONG(x),LONG(y),LONG(x+1536),LONG(y+1024)};
                            l->ClearDepthStencilView(dsv,D3D12_CLEAR_FLAG_DEPTH,0.f,0,1,&rectangle);
                        }
                        if(!f.cpuCount)continue;
                        if(!firstShadow)for(auto* resource:{f.cpuVisibility.shadowArguments.Get(),f.cpuVisibility.shadowCount.Get()})
                            BBarrier(l,resource,D3D12_BARRIER_SYNC_EXECUTE_INDIRECT,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_INDIRECT_ARGUMENT,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS);
                        firstShadow=false;
                        if(predicated)
                            l->SetPredication(cutShadowPredicates.Get(),predicateBase+6u*sizeof(uint64_t),
                                D3D12_PREDICATION_OP_EQUAL_ZERO);
                        ClearCount(l,f.cpuVisibility.shadowCount.Get(),f.cpuVisibility.shadowCountUAV);
                        const uint32_t shadowParams[4]={0,7,f.cpuCount,slot};
                        l->SetComputeRoot32BitConstants(1,4,shadowParams,0);
                        l->SetPipelineState(cullPSO.Get());
                        dispatchScene64(l,f.cpuCount);
                        ArgumentsReady(l,f.cpuVisibility.shadowArguments.Get(),f.cpuVisibility.shadowCount.Get());
                        l->SetPipelineState(shadowPSO.Get());
                        l->SetGraphicsRoot32BitConstant(1,0,4);
                        for(uint32_t face=0;face<6;face++){
                            const uint32_t faceX=x+(face%3)*ShadowFace;
                            const uint32_t faceY=y+(face/3)*ShadowFace;
                            if(predicated){
                                l->SetPredication(cutShadowPredicates.Get(),predicateBase+face*sizeof(uint64_t),
                                    D3D12_PREDICATION_OP_EQUAL_ZERO);
                                D3D12_RECT rectangle{LONG(faceX),LONG(faceY),
                                    LONG(faceX+ShadowFace),LONG(faceY+ShadowFace)};
                                l->ClearDepthStencilView(dsv,D3D12_CLEAR_FLAG_DEPTH,0.f,0,1,&rectangle);
                            }
                            Viewport(l,ShadowFace,ShadowFace,faceX,faceY);
                            l->SetGraphicsRoot32BitConstant(1,slot*6+face,1);
                            l->ExecuteIndirect(indirect.Get(),f.cpuCount,f.cpuVisibility.shadowArguments.Get(),
                                uint64_t(face)*f.cpuCount*16u,f.cpuVisibility.shadowCount.Get(),uint64_t(face)*4u);
                            if(drawCutBlocks){
                                l->SetPipelineState(cutShadowPSO.Get());
                                l->SetGraphicsRoot32BitConstant(1,2,4);
                                l->ExecuteIndirect(cutBlockIndirect.Get(),cutRange.count,
                                    cutCacheDrawArguments.Get(),cutDrawOffset,cutDrawCount.Get(),0);
                                l->SetPipelineState(shadowPSO.Get());
                                l->SetGraphicsRoot32BitConstant(1,0,4);
                            }
                        }
                        if(predicated)l->SetPredication(nullptr,0,D3D12_PREDICATION_OP_EQUAL_ZERO);
                    }
                    EmitBarriers(l,compiled.barriersDuring[0]);
                    timeDirectPass(l,DirectGpuPass::ReviewShadows,true);
                }
                Viewport(l,renderWidth,renderHeight);
                auto depthHandle=Dsv(depthDSV);
                if(!f.cpuCount)l->ClearDepthStencilView(depthHandle,D3D12_CLEAR_FLAG_DEPTH,0,0,0,nullptr);
                if(solarSamplesActive){
                    const auto target=Rtv(solarReceiversRTV);const float zero[4]{};
                    if(!f.cpuCount)l->ClearRenderTargetView(target,zero,0,nullptr);
                    l->OMSetRenderTargets(1,&target,FALSE,&depthHandle);
                }else l->OMSetRenderTargets(0,nullptr,FALSE,&depthHandle);
                l->SetPipelineState(solarSamplesActive?solarDepthPSO.Get():depthPSO.Get());
                l->SetGraphicsRoot32BitConstants(1,4,params,0);
                l->SetGraphicsRoot32BitConstant(1,0,4);
                if(f.instanceCount>f.cpuCount)l->ExecuteIndirect(indirect.Get(),f.instanceCount-f.cpuCount,f.publishedVisibility.depthArguments.Get(),0,f.publishedVisibility.depthCount.Get(),0);
                if(drawContinental){
                    continentalForest->BeginFrame(direct.queue.Get(),l,f.continentalWork,continentalRay);
                    if(shadingRateImage)l->RSSetShadingRateImage(nullptr);
                    l->RSSetShadingRate(D3D12_SHADING_RATE_1X1,nullptr);
                    // Same depth visibility as before, but write the final
                    // forest HDR colour in this very draw, as Vulkan does.
                    // Solar consumers retain the original receiver marker.
                    const D3D12_CPU_DESCRIPTOR_HANDLE targets[]{Rtv(hdrRTV),Rtv(solarReceiversRTV)};
                    const float clear[]{.008f,.013f,.021f,1.f},black[]{0,0,0,0};
                    l->ClearRenderTargetView(targets[0],blendSky?black:clear,0,nullptr);
                    l->OMSetRenderTargets(solarSamplesActive?2u:1u,targets,FALSE,&depthHandle);
                    continentalForest->BindRay(l,f.continentalWork,continentalRayRoot.Get(),materials.Get(),Gpu(Physical(continentalNvUAV)));
                    const auto& forestPipelines=atmosphere.barkSpom>.5f?continentalRaySpomPSO:continentalRayPSO;
                    l->SetPipelineState(forestPipelines[solarSamplesActive?1:0].Get());
                    l->DrawInstanced(3,1,0,0);
                    D3D12_RESOURCE_BARRIER b{};b.Type=D3D12_RESOURCE_BARRIER_TYPE_UAV;l->ResourceBarrier(1,&b);
                }
            });
            useCutMesh(depthNode);
            if(f.instanceCount>f.cpuCount)useBuffer(depthNode,f.hotMeshes.Get(),GraphMode::Read,D3D12_BARRIER_SYNC_ALL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE,D3D12_BARRIER_SYNC_ALL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
            useTileSources(depthNode,D3D12_BARRIER_SYNC_ALL_SHADING);
            useBuffer(depthNode,materials.Get(),GraphMode::Read,D3D12_BARRIER_SYNC_ALL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE,D3D12_BARRIER_SYNC_ALL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
            if(predicatedShadowSlots)
                useBuffer(depthNode,cutShadowPredicates.Get(),GraphMode::Read,
                    D3D12_BARRIER_SYNC_PREDICATION,D3D12_BARRIER_ACCESS_PREDICATION,
                    D3D12_BARRIER_SYNC_PREDICATION,D3D12_BARRIER_ACCESS_PREDICATION);
            if(shadowWork&&f.cpuCount)useBuffer(depthNode,f.worldInstances.Get(),GraphMode::Read,D3D12_BARRIER_SYNC_ALL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE,D3D12_BARRIER_SYNC_ALL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
            if(f.instanceCount>f.cpuCount)useBuffer(depthNode,f.publishedInstances.Get(),GraphMode::Read,D3D12_BARRIER_SYNC_ALL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE,D3D12_BARRIER_SYNC_ALL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);useBuffer(depthNode,f.dynamicVertices.Get(),GraphMode::Read,D3D12_BARRIER_SYNC_ALL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE,D3D12_BARRIER_SYNC_ALL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);if(f.instanceCount>f.cpuCount)for(auto* resource:{f.publishedVisibility.depthArguments.Get(),f.publishedVisibility.depthCount.Get()})useBuffer(depthNode,resource,GraphMode::Read,D3D12_BARRIER_SYNC_EXECUTE_INDIRECT,D3D12_BARRIER_ACCESS_INDIRECT_ARGUMENT,D3D12_BARRIER_SYNC_EXECUTE_INDIRECT,D3D12_BARRIER_ACCESS_INDIRECT_ARGUMENT);if(shadowWork&&f.cpuCount)for(auto* resource:{f.cpuVisibility.shadowArguments.Get(),f.cpuVisibility.shadowCount.Get()})useBuffer(depthNode,resource,GraphMode::ReadWrite,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,D3D12_BARRIER_SYNC_EXECUTE_INDIRECT,D3D12_BARRIER_ACCESS_INDIRECT_ARGUMENT);useTexture(depthNode,depth,f.cpuCount?GraphMode::ReadWrite:GraphMode::Write,D3D12_BARRIER_LAYOUT_DEPTH_STENCIL_WRITE,D3D12_BARRIER_SYNC_DEPTH_STENCIL,D3D12_BARRIER_ACCESS_DEPTH_STENCIL_WRITE);if(shadowWork)useTexture(depthNode,shadow,GraphMode::Write,D3D12_BARRIER_LAYOUT_DEPTH_STENCIL_WRITE,D3D12_BARRIER_SYNC_DEPTH_STENCIL,D3D12_BARRIER_ACCESS_DEPTH_STENCIL_WRITE);

            if(drawContinental)
                useTexture(depthNode,hdr,GraphMode::Write,D3D12_BARRIER_LAYOUT_RENDER_TARGET,
                    D3D12_BARRIER_SYNC_RENDER_TARGET,D3D12_BARRIER_ACCESS_RENDER_TARGET);
            if(solarSamplesActive)
                useTexture(depthNode,solarReceivers,f.cpuCount?GraphMode::ReadWrite:GraphMode::Write,
                    D3D12_BARRIER_LAYOUT_RENDER_TARGET,D3D12_BARRIER_SYNC_RENDER_TARGET,D3D12_BARRIER_ACCESS_RENDER_TARGET);
            if(shadowWork)frameGraph.TransitionTexture(depthNode,shadow,D3D12_BARRIER_LAYOUT_SHADER_RESOURCE,D3D12_BARRIER_SYNC_PIXEL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE,true);
            frameGraph.TransitionTexture(depthNode,depth,D3D12_BARRIER_LAYOUT_SHADER_RESOURCE,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
            if(sampleForestRay){
                const auto proof=frameGraph.AddPass("Forest.RayRoute",GraphQueue::Direct,41,
                    [&](const CompiledNode&,ID3D12GraphicsCommandList7* l){
                        constexpr UINT64 bytes=sizeof(D3D12_RAYTRACING_INSTANCE_DESC);
                        l->CopyBufferRegion(f.forestRayProofReadback.Get(),0,f.rayDescriptors.Get(),
                            UINT64(rayFrame.forestProofSlot)*bytes,bytes);
                         // Immutable COPY_SOURCE slot, owned by the retained MG2 generation.
                         l->CopyBufferRegion(f.forestRayProofReadback.Get(),bytes,
                             rayFrame.forestProofAddressBuffer,rayFrame.forestProofAddressOffset,sizeof(UINT64));
                    });
                useBuffer(proof,f.rayDescriptors.Get(),GraphMode::Read,
                    D3D12_BARRIER_SYNC_COPY,D3D12_BARRIER_ACCESS_COPY_SOURCE,
                    D3D12_BARRIER_SYNC_COPY,D3D12_BARRIER_ACCESS_COPY_SOURCE);
            }
            if(roomProbe.dispatchCount){
                auto probeNode=frameGraph.AddPass("Lighting.RoomProbes",GraphQueue::Direct,42,
                    [&,roomProbe](const CompiledNode&,ID3D12GraphicsCommandList7* l){
                        Bind(l,f,false);
                        l->SetPipelineState(roomProbesPSO.Get());
                        for(const auto& [first,count]:roomProbe.runs){
                            const uint32_t params[]{first,0u,0u,0u};
                            l->SetComputeRoot32BitConstants(1,4,params,0);
                            l->Dispatch(count,1,1);
                        }
                    });
                waitRayBuild(probeNode);
                const auto computeSync=D3D12_BARRIER_SYNC_COMPUTE_SHADING;
                const auto srvRead=D3D12_BARRIER_ACCESS_SHADER_RESOURCE;
                useBuffer(probeNode,f.tlas.Get(),GraphMode::Read,computeSync,
                    D3D12_BARRIER_ACCESS_RAYTRACING_ACCELERATION_STRUCTURE_READ,computeSync,
                    D3D12_BARRIER_ACCESS_RAYTRACING_ACCELERATION_STRUCTURE_READ);
                useBuffer(probeNode,roomProbes.Get(),GraphMode::Write,computeSync,
                    D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,computeSync,
                    D3D12_BARRIER_ACCESS_UNORDERED_ACCESS);
                for(auto* resource:{f.lights.Get(),f.rayInstanceMap.Get(),materials.Get(),f.dynamicVertices.Get(),
                                     vertices.Get(),indices.Get(),ranges.Get()})
                    useBuffer(probeNode,resource,GraphMode::Read,computeSync,srvRead,computeSync,srvRead);
                if(f.cpuCount)useBuffer(probeNode,f.worldInstances.Get(),GraphMode::Read,
                    computeSync,srvRead,computeSync,srvRead);
                if(f.instanceCount>f.cpuCount)useBuffer(probeNode,f.publishedInstances.Get(),GraphMode::Read,
                    computeSync,srvRead,computeSync,srvRead);
                useTileSources(probeNode,computeSync);
                useCutMesh(probeNode,false);
            }
            if(stepProjectiles){
                auto& cf=cutFrames[frameSlot];
                auto stepNode=frameGraph.AddPass("Projectile.Step",GraphQueue::Direct,44,[&](const CompiledNode&,ID3D12GraphicsCommandList7* l){
                    ID3D12DescriptorHeap* heaps[]{descriptors.Get(),samplers.Get()};l->SetDescriptorHeaps(2,heaps);
                    const UINT cleared[4]{};
                    l->ClearUnorderedAccessViewUint(Gpu(Physical(cf.controlUAV)),Cpu(Physical(cf.controlUAV)),cf.control.Get(),cleared,0,nullptr);
                    BBarrier(l,cf.control.Get(),D3D12_BARRIER_SYNC_CLEAR_UNORDERED_ACCESS_VIEW,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS);
                    BindCutPipeline(l,CutKernel::ProjectileBounds,cutDispatch.step);
                    dispatchScene64(l,cf.collisionLeaves);
                    auto* bounds=cf.collisionBounds.Get();
                    for(uint32_t level=cf.collisionLeaves/2u;level;level/=2u){
                        BBarrier(l,bounds,D3D12_BARRIER_SYNC_COMPUTE_SHADING,
                            D3D12_BARRIER_SYNC_COMPUTE_SHADING,
                            D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,
                            D3D12_BARRIER_ACCESS_UNORDERED_ACCESS);
                        BindCutPipeline(l,CutKernel::ProjectileRefit,cutDispatch.step);
                        l->SetComputeRoot32BitConstant(1,level,0);
                        dispatchScene64(l,level);
                    }
                    BBarrier(l,bounds,D3D12_BARRIER_SYNC_COMPUTE_SHADING,
                        D3D12_BARRIER_SYNC_COMPUTE_SHADING,
                        D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,
                        D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
                    BindCutPipeline(l,CutKernel::Projectile,cutDispatch.step);
                    l->Dispatch(CutProjectileCapacity,1,1);
                    BBarrier(l,cf.control.Get(),D3D12_BARRIER_SYNC_COMPUTE_SHADING,
                        D3D12_BARRIER_SYNC_COMPUTE_SHADING,
                        D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,
                        D3D12_BARRIER_ACCESS_UNORDERED_ACCESS);
                });
                projectileStepNode=stepNode;
                frameGraph.Dependency(depthNode,stepNode);
                if(cutDispatch.buildingReadback)
                    useBuffer(stepNode,cf.buildingHits.Get(),GraphMode::Write,
                        D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,
                        D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS);
                useBuffer(stepNode,cf.collisionBounds.Get(),GraphMode::ReadWrite,
                    D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,
                    D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
                useTileSources(stepNode,D3D12_BARRIER_SYNC_COMPUTE_SHADING);
                for(auto* resource:{ranges.Get(),vertices.Get(),indices.Get(),
                                    f.worldInstances.Get(),f.publishedInstances.Get()})
                    useBuffer(stepNode,resource,GraphMode::Read,D3D12_BARRIER_SYNC_COMPUTE_SHADING,
                        D3D12_BARRIER_ACCESS_SHADER_RESOURCE,D3D12_BARRIER_SYNC_COMPUTE_SHADING,
                        D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
                if(drawCut)
                    // 4c reads both the cut's authoritative generation and
                    // the 4b cache generation as one already-published frame.
                    // Both producers execute later on this same Direct queue.
                    for(auto* resource:{cutState.Get(),
                                       cutOriginal.Get(),cutSpatialNodes.Get(),cutSpatialBlocks.Get(),
                                       cutCacheState.Get(),cutCacheBlocks[0].Get(),
                                       cutCacheBlocks[1].Get(),cutCachePool.Get()})
                        useBuffer(stepNode,resource,GraphMode::Read,
                            D3D12_BARRIER_SYNC_COMPUTE_SHADING,
                            D3D12_BARRIER_ACCESS_SHADER_RESOURCE,
                            D3D12_BARRIER_SYNC_COMPUTE_SHADING,
                            D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
                if(f.rayInstanceCount){
                    waitRayBuild(stepNode);
                    useBuffer(stepNode,f.rayInstanceMap.Get(),GraphMode::Read,
                        D3D12_BARRIER_SYNC_COMPUTE_SHADING,
                        D3D12_BARRIER_ACCESS_SHADER_RESOURCE,
                        D3D12_BARRIER_SYNC_COMPUTE_SHADING,
                        D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
                    useBuffer(stepNode,f.tlas.Get(),GraphMode::Read,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_RAYTRACING_ACCELERATION_STRUCTURE_READ,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_RAYTRACING_ACCELERATION_STRUCTURE_READ);
                }
                useBuffer(stepNode,cutProjectiles[cutDispatch.source].Get(),GraphMode::Read,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
                useBuffer(stepNode,cutProjectiles[cutDispatch.destination].Get(),GraphMode::Write,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS);
                if(drawMembrane)
                    useBuffer(stepNode,membrane.events.Get(),GraphMode::ReadWrite,
                        D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,
                        D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS);
                useBuffer(stepNode,cf.control.Get(),GraphMode::Write,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS);
                if(cutPendingImpacts)useBuffer(stepNode,cutPendingImpacts.Get(),GraphMode::ReadWrite,
                    D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,
                    D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS);
            }

            uint32_t visibilityNode=UINT32_MAX;
            if((passPlan.depthHierarchy&&!hybridDepth)||passPlan.clusteredLights){
                visibilityNode=frameGraph.AddPass("Visibility",GraphQueue::Compute,50,[&](const CompiledNode& compiled,ID3D12GraphicsCommandList7* l){
                    timeGpuPass(l,GraphQueue::Compute,DirectGpuPass::ReviewVisibility);
                    Bind(l,f,false);l->SetComputeRoot32BitConstants(1,4,params,0);
                    if(passPlan.depthHierarchy&&!hybridDepth){
                        l->SetPipelineState(depthResolvePSO.Get());l->Dispatch((renderWidth+7)/8,(renderHeight+7)/8,viewCount);
                        if(passPlan.occlusion&&!hybridDepth){
                            auto mipReady=[&](uint32_t mip){EmitBarriers(l,compiled.barriersDuring[mip]);};
                            mipReady(0);l->SetPipelineState(hizPSO.Get());for(uint32_t mip=1;mip<renderMips;mip++){l->SetComputeRoot32BitConstant(1,mip,1);l->Dispatch((std::max(1u,renderWidth>>mip)+7)/8,(std::max(1u,renderHeight>>mip)+7)/8,viewCount);mipReady(mip);}for(uint32_t mip=renderMips;mip<mips;mip++)mipReady(mip);
                            // CPU opaque batches consume visibility marks, not
                            // the legacy per-instance indirect color commands.
                            if(f.instanceCount>f.cpuCount)
                                ClearCount(l,f.publishedVisibility.cullCount.Get(),f.publishedVisibility.cullCountUAV);
                            l->SetPipelineState(cullPSO.Get());
                            if(f.cpuCount){
                                l->SetComputeRoot32BitConstant(1,5,1);
                                l->SetComputeRoot32BitConstant(1,rasterActive?2u:0u,3);
                                dispatchCameraRanges(l);
                                l->SetComputeRoot32BitConstant(1,0u,3);
                            }
                            if(f.instanceCount>f.cpuCount){
                                l->SetComputeRoot32BitConstant(1,6,1);
                                for(const auto& bound:meshDomain->Bindings()){
                                    l->SetComputeRoot32BitConstant(1,bound.base,0);
                                    l->SetComputeRoot32BitConstant(1,Invalid,2);
                                    uint64_t controlBase=uint64_t(bound.controlSlot)*GpuMeshPublicationAbi::ControlBytes+GpuMeshPublicationAbi::MetadataBytes;
                                    l->ExecuteIndirect(dispatchIndirect.Get(),1,f.streamControl.Get(),controlBase+GpuMeshPublicationAbi::ActiveDispatchOffset,nullptr,0);
                                }
                            }
                            l->SetComputeRoot32BitConstants(1,4,params,0);
                            if(f.instanceCount>f.cpuCount)
                                ArgumentsReady(l,f.publishedVisibility.cullArguments.Get(),f.publishedVisibility.cullCount.Get());
                        }else EmitBarriers(l,compiled.barriersDuring[0]);
                    }
                    timeGpuPass(l,GraphQueue::Compute,DirectGpuPass::ReviewVisibility,true);
                });
                if(passPlan.depthHierarchy&&!hybridDepth){useTexture(visibilityNode,depth,GraphMode::Read,D3D12_BARRIER_LAYOUT_SHADER_RESOURCE,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);useTexture(visibilityNode,hierarchy,GraphMode::Write,D3D12_BARRIER_LAYOUT_UNORDERED_ACCESS,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS);}
                if(passPlan.occlusion&&!hybridDepth){useTileSources(visibilityNode,D3D12_BARRIER_SYNC_COMPUTE_SHADING);
                if(f.cpuCount)useBuffer(visibilityNode,f.worldInstances.Get(),GraphMode::Read,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
                if(f.instanceCount>f.cpuCount)useBuffer(visibilityNode,f.publishedInstances.Get(),GraphMode::Read,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);if(f.streamControl)useBuffer(visibilityNode,f.streamControl.Get(),GraphMode::Read,D3D12_BARRIER_SYNC_EXECUTE_INDIRECT,D3D12_BARRIER_ACCESS_INDIRECT_ARGUMENT,D3D12_BARRIER_SYNC_EXECUTE_INDIRECT,D3D12_BARRIER_ACCESS_INDIRECT_ARGUMENT);if(f.instanceCount>f.cpuCount)for(auto* resource:{f.publishedVisibility.cullArguments.Get(),f.publishedVisibility.cullCount.Get()})useBuffer(visibilityNode,resource,GraphMode::Write,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,D3D12_BARRIER_SYNC_EXECUTE_INDIRECT,D3D12_BARRIER_ACCESS_INDIRECT_ARGUMENT);}
                if(passPlan.occlusion&&!hybridDepth)for(auto* resource:{f.hotBounds.Get(),f.hotMeshes.Get()})
                    useBuffer(visibilityNode,resource,GraphMode::Read,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
                if(passPlan.occlusion&&!hybridDepth&&f.cpuCount)
                    useBuffer(visibilityNode,f.cpuVisibility.batchVisibility.Get(),rasterActive?GraphMode::ReadWrite:GraphMode::Write,
                        D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,
                        D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
                if(passPlan.clusteredLights){


                    const uint64_t groups=(uint64_t(clustersCount)+63u)/64u;
                    if(groups>65535u)
                        Fail("Light spatial clusters exceed DX12 dispatch X");
                    const auto clusterNode=frameGraph.AddPass(
                        "Light.Clusters",GraphQueue::Compute,35,
                        [&,groups](const CompiledNode&,
                                   ID3D12GraphicsCommandList7* l){
                            Bind(l,f,false);
                            const uint32_t clusterParams[]{0u,0u,f.clusterIndexCapacity,uint32_t(groups)};
                            l->SetComputeRoot32BitConstants(1,4,clusterParams,0);
                            auto written=[&](ID3D12Resource* resource){
                                BBarrier(l,resource,D3D12_BARRIER_SYNC_COMPUTE_SHADING,
                                    D3D12_BARRIER_SYNC_COMPUTE_SHADING,
                                    D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,
                                    D3D12_BARRIER_ACCESS_SHADER_RESOURCE|D3D12_BARRIER_ACCESS_UNORDERED_ACCESS);
                            };
                            l->SetPipelineState(clusterCountPSO.Get());
                            l->Dispatch(uint32_t(groups),1u,1u);
                            written(f.clusterGroupCounts.Get());
                            written(f.clusters.Get());
                            written(f.clusterBounds.Get());
                            l->SetPipelineState(clusterOffsetsPSO.Get());
                            l->Dispatch(1u,1u,1u);
                            written(f.clusterGroupOffsets.Get());
                            l->SetPipelineState(clusterFillPSO.Get());
                            l->Dispatch(uint32_t(groups),1u,1u);
                        });
                    for(auto* resource:{f.lights.Get(),f.lightBvhNodes.Get()})
                        useBuffer(clusterNode,resource,GraphMode::Read,
                            D3D12_BARRIER_SYNC_COMPUTE_SHADING,
                            D3D12_BARRIER_ACCESS_SHADER_RESOURCE,
                            D3D12_BARRIER_SYNC_COMPUTE_SHADING,
                            D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
                    for(auto* resource:{f.clusterGroupCounts.Get(),f.clusterGroupOffsets.Get()})
                        useBuffer(clusterNode,resource,GraphMode::ReadWrite,
                            D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,
                            D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
                    useBuffer(clusterNode,f.clusterBounds.Get(),GraphMode::ReadWrite,
                        D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,
                        D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
                    for(auto* resource:{f.clusters.Get(),f.clusterIndices.Get(),
                        f.clusterDirectionalIndices.Get(),
                        f.clusterDirectionalCount.Get()})
                        useBuffer(clusterNode,resource,GraphMode::Write,
                            D3D12_BARRIER_SYNC_COMPUTE_SHADING,
                            D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,
                            D3D12_BARRIER_SYNC_COMPUTE_SHADING,
                            D3D12_BARRIER_ACCESS_UNORDERED_ACCESS);
                }
                if(passPlan.depthHierarchy&&!hybridDepth){
                    if(passPlan.occlusion&&!hybridDepth)for(uint32_t mip=0;mip<mips;++mip){
                        D3D12_BARRIER_SUBRESOURCE_RANGE range{};range.IndexOrFirstMipLevel=mip;range.NumMipLevels=1;range.NumArraySlices=viewCount;range.NumPlanes=1;
                        frameGraph.TransitionTextureSubresource(visibilityNode,hierarchy,range,D3D12_BARRIER_LAYOUT_UNORDERED_ACCESS,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,D3D12_BARRIER_LAYOUT_SHADER_RESOURCE,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE,mip+1==mips);
                    }
                    else frameGraph.TransitionTexture(visibilityNode,hierarchy,D3D12_BARRIER_LAYOUT_SHADER_RESOURCE,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE,true);
                }
            }


            if(f.cpuCount&&prismProfile!=6u){
                auto batchNode=frameGraph.AddPass("CpuScene.BatchOpaque",GraphQueue::Compute,36,
                    [&](const CompiledNode&,ID3D12GraphicsCommandList7* l){
                        Bind(l,f,false);
                        ClearCount(l,f.cpuVisibility.batchCount.Get(),f.cpuVisibility.batchCountUAV);
                        l->SetPipelineState(batchOpaquePSO.Get());
                        for(uint32_t runIndex=0;runIndex<opaqueRuns.size();++runIndex){
                            const auto& run=opaqueRuns[runIndex];
                            const uint32_t batchParams[4]{run.first,0u,run.count,runIndex};
                            l->SetComputeRoot32BitConstants(1,4,batchParams,0);
                            const uint32_t groups=uint32_t((uint64_t(run.count)+1023u)/1024u);
                            l->Dispatch(std::min(groups,65535u),(groups+65534u)/65535u,1);
                        }


                        auto uavBarrier=[&](ID3D12Resource* resource){
                            BBarrier(l,resource,
                                D3D12_BARRIER_SYNC_COMPUTE_SHADING,
                                D3D12_BARRIER_SYNC_COMPUTE_SHADING,
                                D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,
                                D3D12_BARRIER_ACCESS_SHADER_RESOURCE|
                                    D3D12_BARRIER_ACCESS_UNORDERED_ACCESS);
                        };
                        // Dispatch independent workgroups together, keeping
                        // the existing barriers at algorithmic stage boundaries.
                        const auto dispatchResident=[&](uint32_t stage,ID3D12PipelineState* pso){
                            const auto& range=residentWorkRanges[stage];
                            if(!range.groups)return;
                            const uint32_t args[]{residentWorkDescriptor,range.first,range.groups};
                            l->SetComputeRoot32BitConstants(1,3,args,0);
                            l->SetPipelineState(pso);
                            l->Dispatch(std::min(range.groups,65535u),
                                uint32_t((uint64_t(range.groups)+65534u)/65535u),1u);
                            ++residentCompactionDispatches;
                        };
                        if(tileBatchBlocks){
                            dispatchResident(0u,tileBatchMarkPSO.Get());
                            uavBarrier(f.cpuVisibility.tileBatchMarks.Get());
                            dispatchResident(1u,tileBatchScanPSO.Get());
                            uavBarrier(f.cpuVisibility.tileBatchPrefixes.Get());
                            uavBarrier(f.cpuVisibility.tileBatchTotals.Get());
                            dispatchResident(2u,tileBatchOffsetScanPSO.Get());
                            uavBarrier(f.cpuVisibility.tileBatchTotals.Get());
                            uavBarrier(f.cpuVisibility.tileBatchOffsets.Get());
                            dispatchResident(3u,tileBatchOffsetFinalizePSO.Get());
                            uavBarrier(f.cpuVisibility.tileBatchOffsets.Get());
                            dispatchResident(0u,tileBatchEmitPSO.Get());
                        }
                        dispatchResident(4u,residentBatchPSO.Get());
                        ArgumentsReady(l,f.cpuVisibility.batchArguments.Get(),f.cpuVisibility.batchCount.Get());
                    });
                useTileSources(batchNode,D3D12_BARRIER_SYNC_COMPUTE_SHADING);
                useBuffer(batchNode,f.worldInstances.Get(),GraphMode::Read,
                    D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE,
                    D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
                useBuffer(batchNode,f.hotMeshes.Get(),GraphMode::Read,
                    D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE,
                    D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
                useBuffer(batchNode,f.cpuVisibility.batchVisibility.Get(),GraphMode::Read,
                    D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE,
                    D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
                for(auto* resource:{f.cpuVisibility.tileBatchMarks.Get(),
                    f.cpuVisibility.tileBatchPrefixes.Get(),
                    f.cpuVisibility.tileBatchTotals.Get(),
                    f.cpuVisibility.tileBatchOffsets.Get()})
                    useBuffer(batchNode,resource,GraphMode::ReadWrite,
                        D3D12_BARRIER_SYNC_COMPUTE_SHADING,
                        D3D12_BARRIER_ACCESS_UNORDERED_ACCESS|
                            D3D12_BARRIER_ACCESS_SHADER_RESOURCE,
                        D3D12_BARRIER_SYNC_COMPUTE_SHADING,
                        D3D12_BARRIER_ACCESS_UNORDERED_ACCESS|
                            D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
                for(auto* resource:{f.cpuVisibility.batchArguments.Get(),f.cpuVisibility.batchCount.Get()})
                    useBuffer(batchNode,resource,GraphMode::Write,
                        D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,
                        D3D12_BARRIER_SYNC_EXECUTE_INDIRECT,D3D12_BARRIER_ACCESS_INDIRECT_ARGUMENT);
            }
            ID3D12Resource* cpuOpaqueArguments=f.cpuVisibility.batchArguments.Get();
            ID3D12Resource* cpuOpaqueCount=f.cpuVisibility.batchCount.Get();
            ID3D12Resource* publishedOpaqueArguments=passPlan.occlusion?f.publishedVisibility.cullArguments.Get():f.publishedVisibility.depthArguments.Get();
            ID3D12Resource* publishedOpaqueCount=passPlan.occlusion?f.publishedVisibility.cullCount.Get():f.publishedVisibility.depthCount.Get();


            if(refreshVrs){
                struct VrsParameters {
                    uint32_t width,height,tileSize,image;
                    XMFLOAT4 tanFov[2];
                } parameters{renderWidth,renderHeight,vrsTileSize,Physical(vrsImageUAV),{}};
                static_assert(sizeof(VrsParameters)==48u);
                for(uint32_t eye=0;eye<2u;++eye){
                    const auto& fov=xr.fov[eye];
                    parameters.tanFov[eye]={std::tan(fov.angleLeft),std::tan(fov.angleUp),
                        std::tan(fov.angleRight),std::tan(fov.angleDown)};
                }
                const UINT64 offset=Reserve(f,sizeof(parameters));
                std::memcpy(f.uploadGeneration->mapped+offset,&parameters,sizeof(parameters));
                const auto address=f.uploadGeneration->resource->GetGPUVirtualAddress()+offset;
                const uint32_t tileWidth=(renderWidth+vrsTileSize-1u)/vrsTileSize;
                const uint32_t tileHeight=(renderHeight+vrsTileSize-1u)/vrsTileSize;
                const uint32_t groupsX=(tileWidth+7u)/8u;
                const uint32_t groupsY=(tileHeight+7u)/8u;
                const auto vrsNode=frameGraph.AddPass("VRS.Build",GraphQueue::Direct,59,
                    [this,address,groupsX,groupsY](const CompiledNode&,ID3D12GraphicsCommandList7* l){
                        ID3D12DescriptorHeap* heaps[]{descriptors.Get(),samplers.Get()};
                        l->SetDescriptorHeaps(2,heaps);
                        l->SetComputeRootSignature(root.Get());
                        l->SetComputeRootConstantBufferView(0,address);
                        l->SetPipelineState(vrsPSO.Get());
                        l->Dispatch(groupsX,groupsY,1);
                    });
                useTexture(vrsNode,vrsImage,GraphMode::Write,
                    D3D12_BARRIER_LAYOUT_UNORDERED_ACCESS,D3D12_BARRIER_SYNC_COMPUTE_SHADING,
                    D3D12_BARRIER_ACCESS_UNORDERED_ACCESS);
            }
            const bool reflectedMode=passPlan.reflections;
            const auto& opaquePipelines=hybridDepth?
                (reflectedMode?sceneHybridVariantPSO:sceneDirectHybridVariantPSO):
                (reflectedMode?sceneVariantPSO:sceneDirectVariantPSO);

            auto opaqueNode=frameGraph.AddPass("Opaque",GraphQueue::Direct,60,
                [&,cpuOpaqueArguments,cpuOpaqueCount,publishedOpaqueArguments,publishedOpaqueCount]
                (const CompiledNode&,ID3D12GraphicsCommandList7* l){
                    timeDirectPass(l,DirectGpuPass::Opaque);
                    Bind(l,f,true);
                    l->SetGraphicsRoot32BitConstants(1,4,params,0);
                    l->SetGraphicsRoot32BitConstant(1,3,4);
                    Viewport(l,renderWidth,renderHeight);
                    auto depthHandle=Dsv(depthDSV);
                    D3D12_CPU_DESCRIPTOR_HANDLE targets[]={Rtv(hdrRTV),Rtv(reflectionsRTV)};
                    const float clear[]={.008f,.013f,.021f,1.f},black[]={0,0,0,0};
                    // Continental colour already occupies HDR at its depth.
                    if(!drawContinental)l->ClearRenderTargetView(targets[0],blendSky?black:clear,0,nullptr);
                    if(passPlan.reflections)l->ClearRenderTargetView(targets[1],black,0,nullptr);
                    l->OMSetRenderTargets(passPlan.reflections?2:1,targets,FALSE,&depthHandle);
                    bindVrs(l);
                    bool fullRate=false;
                    if(prismProfile!=6u)for(uint32_t i=0;i<opaqueRuns.size();++i){
                        const auto& run=opaqueRuns[i];
                        const bool nextRate=(run.mask&FullRateCoverageRun)!=0u;
                        if(nextRate!=fullRate){bindVrs(l,nextRate);fullRate=nextRate;}
                        auto* pso=opaquePipelines[run.mask&~FullRateCoverageRun].Get();
                        if(!pso)Fail("Opaque material specialization unavailable");
                        l->SetPipelineState(pso);
                        l->ExecuteIndirect(indirect.Get(),run.count,cpuOpaqueArguments,
                            uint64_t(run.first)*16,cpuOpaqueCount,uint64_t(i)*4);
                    }
                    if(shadingRateImage)l->RSSetShadingRateImage(nullptr);
                    timeDirectPass(l,DirectGpuPass::Opaque,true);
                    timeDirectPass(l,DirectGpuPass::OpaqueResident);
                });
            useVrs(opaqueNode);useSmoke(opaqueNode);
            // Reuse the complete consolidated graphics list, not a list per
            // tile or bucket. The GPU rewrites the indirect arguments/counts
            // each frame; their contents are deliberately not cache keys.
            auto opaqueTileNode=frameGraph.AddPass("Opaque.Resident",GraphQueue::Direct,61);
            if(prismProfile!=6u&&!residentBuckets.empty()){
                const auto recordStart=traceClock();
                auto& cached=f.residentDrawCache;
                std::vector<ID3D12Object*> captured{
                    cpuOpaqueArguments,cpuOpaqueCount,f.uploadGeneration->resource.Get(),
                    hdr.resource.Get(),reflections.resource.Get(),depth.resource.Get(),
                    root.Get(),descriptors.Get(),samplers.Get(),rtvs.Get(),dsvs.Get(),
                    indirect.Get(),shadingRateImage
                };
                for(const auto& pso:opaquePipelines)captured.push_back(pso.Get());
                // Exact key comparison, including every recorded offset and
                // capacity; no hash collisions or reliance on tile revisions.
                std::vector<uint64_t> signature{
                    f.uploadGeneration->resource->GetGPUVirtualAddress()+f.constantsOffset,
                    renderWidth,renderHeight,MsaaSamples,uint64_t(reflectedMode),
                    uint64_t(hybridDepth),hdrRTV,reflectionsRTV,depthDSV,
                    uint64_t(opaqueRuns.size()),uint64_t(residentBuckets.size()),
                    params[0],params[1],params[2],params[3]
                };
                for(auto* object:captured)signature.push_back(reinterpret_cast<uintptr_t>(object));
                signature.reserve(signature.size()+residentBuckets.size()*4u);
                for(const auto& bucket:residentBuckets){
                    signature.push_back(bucket.first);
                    signature.push_back(bucket.count);
                    signature.push_back(bucket.mask);
                    signature.push_back(bucket.ordered);
                }
                if(!cached.commands.list||cached.signature!=signature){
                    ++residentCacheMisses;
                    if(!cached.commands.list)CommandsInit(cached.commands,D3D12_COMMAND_LIST_TYPE_DIRECT);
                    cached.commands.Reset();
                    auto* l=cached.commands.list.Get();
                    l->SetName(L"Opaque.Resident reusable");
                    Bind(l,f,true);
                    l->SetGraphicsRoot32BitConstants(1,4,params,0);
                    Viewport(l,renderWidth,renderHeight);
                    auto dsv=Dsv(depthDSV);
                    D3D12_CPU_DESCRIPTOR_HANDLE targets[]{Rtv(hdrRTV),Rtv(reflectionsRTV)};
                    l->OMSetRenderTargets(reflectedMode?2u:1u,targets,FALSE,&dsv);
                    bindVrs(l);
                    bool fullRate=false;
                    ID3D12PipelineState* current=nullptr;
                    uint32_t drawMode=UINT32_MAX;
                    cached.psoSets=cached.indirectCalls=0;
                    for(uint32_t i=0;i<residentBuckets.size();++i){
                        const auto& bucket=residentBuckets[i];
                        const bool nextRate=(bucket.mask&FullRateCoverageRun)!=0u;
                        if(nextRate!=fullRate){bindVrs(l,nextRate);fullRate=nextRate;}
                        auto* pso=opaquePipelines[bucket.mask&~FullRateCoverageRun].Get();
                        if(!pso)Fail("Resident opaque material specialization missing");
                        if(current!=pso){l->SetPipelineState(pso);current=pso;++cached.psoSets;}
                        const uint32_t mode=bucket.ordered?3u:4u;
                        if(mode!=drawMode){l->SetGraphicsRoot32BitConstant(1,mode,4);drawMode=mode;}
                        l->ExecuteIndirect(indirect.Get(),bucket.count,cpuOpaqueArguments,
                            uint64_t(bucket.first)*16,cpuOpaqueCount,
                            uint64_t(uint32_t(opaqueRuns.size())+i)*4);
                        ++cached.indirectCalls;
                    }
                    if(shadingRateImage)l->RSSetShadingRateImage(nullptr);
                    cached.commands.Close();
                    cached.signature=std::move(signature);
                    cached.references.clear();
                    for(auto* object:captured)if(object)cached.references.emplace_back(object);
                }else ++residentCacheHits;
                residentPsoSets=cached.psoSets;
                residentIndirectCalls=cached.indirectCalls;
                frameGraph.Node(opaqueTileNode).reusableDirectLists.push_back(cached.commands.list.Get());
                residentRecordMs=traceMs(recordStart);
            }
            if(prismProfile!=6u&&!residentBuckets.empty()){
                useVrs(opaqueTileNode);useSmoke(opaqueTileNode);
                useBuffer(opaqueTileNode,f.cpuVisibility.tileBatchMarks.Get(),GraphMode::Read,
                    D3D12_BARRIER_SYNC_ALL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE,
                    D3D12_BARRIER_SYNC_ALL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
            }
            frameGraph.Dependency(opaqueNode,opaqueTileNode);
            useCutMesh(opaqueNode);
            useCutMesh(opaqueTileNode);
            auto opaqueTailNode=frameGraph.AddPass("Opaque.Tail",GraphQueue::Direct,62,
                [&,publishedOpaqueArguments,publishedOpaqueCount]
                (const CompiledNode&,ID3D12GraphicsCommandList7* l){
                    timeDirectPass(l,DirectGpuPass::OpaqueResident,true);
                    timeDirectPass(l,DirectGpuPass::OpaqueTail);
                    Bind(l,f,true);
                    l->SetGraphicsRoot32BitConstants(1,4,params,0);
                    l->SetGraphicsRoot32BitConstant(1,0,4);
                    Viewport(l,renderWidth,renderHeight);
                    auto depthHandle=Dsv(depthDSV);
                    D3D12_CPU_DESCRIPTOR_HANDLE targets[]{
                        Rtv(hdrRTV),Rtv(reflectionsRTV)};
                    l->OMSetRenderTargets(passPlan.reflections?2u:1u,targets,
                        FALSE,&depthHandle);
                    bindVrs(l);
                    if(prismProfile!=6u&&f.instanceCount>f.cpuCount){
                        l->SetPipelineState((passPlan.reflections?scenePSO:sceneDirectPSO).Get());
                        l->ExecuteIndirect(indirect.Get(),f.instanceCount-f.cpuCount,
                            publishedOpaqueArguments,0,publishedOpaqueCount,0);
                    }
                    if(prismProfile!=6u&&drawCutBlocks){
                        l->SetPipelineState((passPlan.reflections?cutScenePSO:cutSceneDirectPSO).Get());
                        l->SetGraphicsRoot32BitConstant(1,2,4);
                        l->ExecuteIndirect(cutBlockIndirect.Get(),cutRange.count,
                            cutCacheDrawArguments.Get(),cutDrawOffset,cutDrawCount.Get(),0);
                        l->SetGraphicsRoot32BitConstant(1,0,4);
                    }
                    if(shadingRateImage)l->RSSetShadingRateImage(nullptr);
                    if(drawContinental){
                        l->RSSetShadingRate(D3D12_SHADING_RATE_1X1,nullptr);
                        // Resolve/read back the original hit feedback only.
                        // No second fullscreen draw and no depth equality replay.
                        continentalForest->FinishFrame(l,f.continentalWork);
                        Bind(l,f,true);l->SetGraphicsRoot32BitConstants(1,4,params,0);
                        l->SetGraphicsRoot32BitConstant(1,0,4);
                    }
                    if(prismProfile!=6u&&f.transparentCount){
                        timeDirectPass(l,DirectGpuPass::Transparent);
                        l->SetPipelineState((passPlan.reflections?
                                            transparentPSO:transparentDirectPSO).Get());
                        for(uint32_t index=0;index<f.transparentCount;index++){
                            const auto& object=f.transparent[index];
                            l->SetGraphicsRoot32BitConstant(1,object.index,0);
                            l->DispatchMesh(meshes.ranges[object.mesh].meshletCount,1,1);
                        }
                        timeDirectPass(l,DirectGpuPass::Transparent,true);
                    }
                    timeDirectPass(l,DirectGpuPass::OpaqueTail,true);
                });
            frameGraph.Dependency(opaqueTileNode,opaqueTailNode);
            if(drawContinental)frameGraph.Dependency(depthNode,opaqueTailNode);
            if(sampleForest){
                const auto countNode=frameGraph.AddPass("Forest.DrawCount",GraphQueue::Direct,63,
                    [&,cpuOpaqueCount](const CompiledNode&,ID3D12GraphicsCommandList7* l){
                        l->CopyBufferRegion(f.forestDrawReadback.Get(),0,cpuOpaqueCount,
                            UINT64(residentBatches.forestCounter)*sizeof(uint32_t),sizeof(residentSample));
                    });
                frameGraph.Dependency(opaqueTailNode,countNode);
                useBuffer(countNode,cpuOpaqueCount,GraphMode::Read,
                    D3D12_BARRIER_SYNC_COPY,D3D12_BARRIER_ACCESS_COPY_SOURCE,
                    D3D12_BARRIER_SYNC_COPY,D3D12_BARRIER_ACCESS_COPY_SOURCE);
            }
            useVrs(opaqueTailNode);useSmoke(opaqueTailNode);
            useCutMesh(opaqueTailNode);
            uint32_t clearOptical=Invalid;
            if(opticalSample){
                clearOptical=frameGraph.AddPass("Optical.Initialize",GraphQueue::Direct,58,
                    [&](const CompiledNode&,ID3D12GraphicsCommandList7* l){
                        ID3D12DescriptorHeap* heaps[]{descriptors.Get(),samplers.Get()};l->SetDescriptorHeaps(2,heaps);
                        const UINT zero[4]{};
                        l->ClearUnorderedAccessViewUint(Gpu(Physical(f.opticalStatsUAV)),
                            Cpu(Physical(f.opticalStatsUAV)),f.opticalStats.Get(),zero,0,nullptr);
                    });
                useBuffer(clearOptical,f.opticalStats.Get(),GraphMode::Write,
                    D3D12_BARRIER_SYNC_CLEAR_UNORDERED_ACCESS_VIEW,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,
                    D3D12_BARRIER_SYNC_CLEAR_UNORDERED_ACCESS_VIEW,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS);
                frameGraph.Dependency(clearOptical,opaqueNode);
            }
            if(solarSamplesActive){
                const auto solarNode=frameGraph.AddPass("Solar.Visibility",GraphQueue::Direct,59,
                    [&](const CompiledNode&,ID3D12GraphicsCommandList7* l){
                        timeDirectPass(l,DirectGpuPass::SolarVisibility);
                        Bind(l,f,false);l->SetComputeRoot32BitConstants(1,4,params,0);
                        l->SetPipelineState(solarTileResetPSO.Get());l->Dispatch(1u,1u,1u);
            BBarrier(l,solarTileWork.Get(),D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_SYNC_COMPUTE_SHADING,
                D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS);
            l->SetPipelineState(solarTileCompactPSO.Get());l->Dispatch((renderWidth+7u)/8u,(renderHeight+7u)/8u,viewCount);
            BBarrier(l,solarTileWork.Get(),D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_SYNC_COMPUTE_SHADING,
                D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS);
            l->SetPipelineState(solarTileFinalizePSO.Get());l->Dispatch(1u,1u,1u);
            BBarrier(l,solarTileWork.Get(),D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_SYNC_COMPUTE_SHADING|D3D12_BARRIER_SYNC_EXECUTE_INDIRECT,
                D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,D3D12_BARRIER_ACCESS_SHADER_RESOURCE|D3D12_BARRIER_ACCESS_INDIRECT_ARGUMENT);
            auto solarOutputBarrier=[&]{
                D3D12_TEXTURE_BARRIER barrier{};
                barrier.SyncBefore=barrier.SyncAfter=solarSync;
                barrier.AccessBefore=barrier.AccessAfter=D3D12_BARRIER_ACCESS_UNORDERED_ACCESS;
                barrier.LayoutBefore=barrier.LayoutAfter=D3D12_BARRIER_LAYOUT_UNORDERED_ACCESS;
                barrier.pResource=solarSamples.resource.Get();
                barrier.Subresources.IndexOrFirstMipLevel=0xffffffffu;
                D3D12_BARRIER_GROUP group{};
                group.Type=D3D12_BARRIER_TYPE_TEXTURE;group.NumBarriers=1;group.pTextureBarriers=&barrier;l->Barrier(1,&group);
            };
            solarOutputBarrier();
            auto dispatchEye=[&](uint32_t eye){
                l->SetPipelineState(solarSamplesPSO.Get());
                l->SetComputeRoot32BitConstant(1,eye,1u);
                l->SetComputeRoot32BitConstant(1,serRoute,4u);
                l->ExecuteIndirect(dispatchIndirect.Get(),1u,solarTileWork.Get(),uint64_t(eye)*16u+4u,nullptr,0u);
                if(solarRayGenActive){
                    solarOutputBarrier();
                    if(opticalSample)BBarrier(l,f.opticalStats.Get(),solarSync,solarSync,
                        D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS);
                    l->SetPipelineState1(solarRayGenState.Get());
                    D3D12_DISPATCH_RAYS_DESC rays{};
                    rays.RayGenerationShaderRecord={solarRayGenTable->GetGPUVirtualAddress(),D3D12_SHADER_IDENTIFIER_SIZE_IN_BYTES};
                    rays.Width=renderWidth;rays.Height=renderHeight;rays.Depth=1u;
                    l->DispatchRays(&rays);
                    solarOutputBarrier();
                    if(opticalSample)BBarrier(l,f.opticalStats.Get(),solarSync,solarSync,
                        D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS);
                }
                l->SetComputeRoot32BitConstant(1,0u,4u);
            };
            // Identical policy per eye; no cross-eye visibility witnesses.
            for(uint32_t eye=0u;eye<viewCount;++eye)dispatchEye(eye);
            l->SetComputeRoot32BitConstant(1,0u,1u);
            timeDirectPass(l,DirectGpuPass::SolarVisibility,true);
                    });
                frameGraph.Dependency(depthNode,solarNode);
                waitRayBuild(solarNode);
                frameGraph.Dependency(solarNode,opaqueNode);
                if(solarTemporal)useTexture(solarNode,solarHistory[solarPrevious],GraphMode::Read,
                    D3D12_BARRIER_LAYOUT_SHADER_RESOURCE,solarSync,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
                useTexture(solarNode,solarReceivers,GraphMode::Read,D3D12_BARRIER_LAYOUT_SHADER_RESOURCE,
                    solarSync,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
                useTexture(solarNode,depth,GraphMode::Read,D3D12_BARRIER_LAYOUT_SHADER_RESOURCE,
                    solarSync,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
                useBuffer(solarNode,solarTileWork.Get(),GraphMode::ReadWrite,solarSync,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,solarSync|D3D12_BARRIER_SYNC_EXECUTE_INDIRECT,D3D12_BARRIER_ACCESS_SHADER_RESOURCE|D3D12_BARRIER_ACCESS_INDIRECT_ARGUMENT);
                useTexture(solarNode,solarSamples,GraphMode::ReadWrite,D3D12_BARRIER_LAYOUT_UNORDERED_ACCESS,
                    solarSync,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS);
                useBuffer(solarNode,f.tlas.Get(),GraphMode::Read,solarSync,
                    D3D12_BARRIER_ACCESS_RAYTRACING_ACCELERATION_STRUCTURE_READ,
                    solarSync,D3D12_BARRIER_ACCESS_RAYTRACING_ACCELERATION_STRUCTURE_READ);
                for(auto* source:{materials.Get(),f.rayInstanceMap.Get(),f.worldInstances.Get(),f.publishedInstances.Get()})
                    if(source)useBuffer(solarNode,source,GraphMode::Read,solarSync,
                        D3D12_BARRIER_ACCESS_SHADER_RESOURCE,solarSync,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
                useTileSources(solarNode,solarSync);
                for(auto node:{opaqueNode,opaqueTileNode,opaqueTailNode}){
                    useTexture(node,solarSamples,GraphMode::Read,D3D12_BARRIER_LAYOUT_SHADER_RESOURCE,
                        D3D12_BARRIER_SYNC_PIXEL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
                    useTexture(node,solarReceivers,GraphMode::Read,D3D12_BARRIER_LAYOUT_SHADER_RESOURCE,
                        D3D12_BARRIER_SYNC_PIXEL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
                }
                if(opticalSample){
                    frameGraph.Dependency(clearOptical,solarNode);
                    useBuffer(solarNode,f.opticalStats.Get(),GraphMode::ReadWrite,
                        solarSync,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,
                        solarSync,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS);
                }
            }
            if(opticalSample){
                // Current content versions follow declaration order, not pass
                // priorities. Register the solar UAV producer before opaque
                // read/write users, otherwise WAR/WAW edges reverse the
                // explicit Solar.Visibility -> Opaque dependency.
                for(const auto node:{opaqueNode,opaqueTileNode,opaqueTailNode})
                    useBuffer(node,f.opticalStats.Get(),GraphMode::ReadWrite,
                        D3D12_BARRIER_SYNC_PIXEL_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,
                        D3D12_BARRIER_SYNC_PIXEL_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS);
                opticalReadbackNode=frameGraph.AddPass("Optical.Sample",GraphQueue::Direct,64,
                    [&](const CompiledNode&,ID3D12GraphicsCommandList7* l){
                        l->CopyBufferRegion(f.opticalStatsReadback.Get(),0,f.opticalStats.Get(),0,
                            uint64_t(OpticalStatWords)*sizeof(uint32_t));
                    });
                frameGraph.Dependency(opaqueTailNode,opticalReadbackNode);
                useBuffer(opticalReadbackNode,f.opticalStats.Get(),GraphMode::Read,
                    D3D12_BARRIER_SYNC_COPY,D3D12_BARRIER_ACCESS_COPY_SOURCE,
                    D3D12_BARRIER_SYNC_COPY,D3D12_BARRIER_ACCESS_COPY_SOURCE);
            }
            if(roomProbe.ready)for(const auto node:{opaqueNode,opaqueTileNode,opaqueTailNode})
                useBuffer(node,roomProbes.Get(),GraphMode::Read,
                    D3D12_BARRIER_SYNC_PIXEL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE,
                    D3D12_BARRIER_SYNC_PIXEL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
            if(f.rayInstanceCount)useBuffer(opaqueNode,f.rayInstanceMap.Get(),GraphMode::Read,
                D3D12_BARRIER_SYNC_PIXEL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE,
                D3D12_BARRIER_SYNC_PIXEL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
            if(MsaaSamples==1)coreColorNode=opaqueNode;
            useTileSources(opaqueNode,D3D12_BARRIER_SYNC_ALL_SHADING);
            if(f.cpuCount)useBuffer(opaqueNode,f.hotMeshes.Get(),GraphMode::Read,D3D12_BARRIER_SYNC_ALL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE,D3D12_BARRIER_SYNC_ALL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
            if(f.cpuCount)useBuffer(opaqueNode,f.worldInstances.Get(),GraphMode::Read,
                D3D12_BARRIER_SYNC_ALL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE,
                D3D12_BARRIER_SYNC_ALL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
            if(f.instanceCount>f.cpuCount)useBuffer(opaqueNode,f.publishedInstances.Get(),GraphMode::Read,
                D3D12_BARRIER_SYNC_ALL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE,
                D3D12_BARRIER_SYNC_ALL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
            useBuffer(opaqueNode,materials.Get(),GraphMode::Read,D3D12_BARRIER_SYNC_ALL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE,D3D12_BARRIER_SYNC_ALL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
            if(prismProfile!=6u)for(auto* resource:{cpuOpaqueArguments,cpuOpaqueCount,publishedOpaqueArguments,publishedOpaqueCount})useBuffer(opaqueNode,resource,GraphMode::Read,D3D12_BARRIER_SYNC_EXECUTE_INDIRECT,D3D12_BARRIER_ACCESS_INDIRECT_ARGUMENT,D3D12_BARRIER_SYNC_EXECUTE_INDIRECT,D3D12_BARRIER_ACCESS_INDIRECT_ARGUMENT);if(f.lightCount)useBuffer(opaqueNode,f.lights.Get(),GraphMode::Read,D3D12_BARRIER_SYNC_PIXEL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE,D3D12_BARRIER_SYNC_PIXEL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);if(passPlan.clusteredLights)for(auto* lightIndexResource:{
                f.clusters.Get(),f.clusterIndices.Get(),
                f.clusterDirectionalIndices.Get(),f.clusterDirectionalCount.Get()})
                useBuffer(opaqueNode,lightIndexResource,GraphMode::Read,
                    D3D12_BARRIER_SYNC_PIXEL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE,
                    D3D12_BARRIER_SYNC_PIXEL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);

            if(useLightBvh)
                useBuffer(opaqueNode,f.lightBvhNodes.Get(),GraphMode::Read,
                    D3D12_BARRIER_SYNC_PIXEL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE,
                    D3D12_BARRIER_SYNC_PIXEL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
            if(passPlan.rayQueries&&f.rayInstanceCount)waitRayBuild(opaqueNode);
            if(passPlan.rayQueries&&f.rayInstanceCount)useBuffer(opaqueNode,f.tlas.Get(),GraphMode::Read,D3D12_BARRIER_SYNC_ALL_SHADING,D3D12_BARRIER_ACCESS_RAYTRACING_ACCELERATION_STRUCTURE_READ,D3D12_BARRIER_SYNC_ALL_SHADING,D3D12_BARRIER_ACCESS_RAYTRACING_ACCELERATION_STRUCTURE_READ);if(passPlan.shadowAtlas)useTexture(opaqueNode,shadow,GraphMode::Read,D3D12_BARRIER_LAYOUT_SHADER_RESOURCE,D3D12_BARRIER_SYNC_PIXEL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);useTexture(opaqueNode,depth,hybridDepth?GraphMode::ReadWrite:GraphMode::Read,D3D12_BARRIER_LAYOUT_DEPTH_STENCIL_WRITE,D3D12_BARRIER_SYNC_DEPTH_STENCIL,hybridDepth?(D3D12_BARRIER_ACCESS_DEPTH_STENCIL_READ|D3D12_BARRIER_ACCESS_DEPTH_STENCIL_WRITE):D3D12_BARRIER_ACCESS_DEPTH_STENCIL_READ);useTexture(opaqueNode,hdr,drawContinental?GraphMode::ReadWrite:GraphMode::Write,D3D12_BARRIER_LAYOUT_RENDER_TARGET,D3D12_BARRIER_SYNC_RENDER_TARGET,D3D12_BARRIER_ACCESS_RENDER_TARGET);if(passPlan.reflections)useTexture(opaqueNode,reflections,GraphMode::Write,D3D12_BARRIER_LAYOUT_RENDER_TARGET,D3D12_BARRIER_SYNC_RENDER_TARGET,D3D12_BARRIER_ACCESS_RENDER_TARGET);


            if(f.rayInstanceCount)useBuffer(opaqueTileNode,f.rayInstanceMap.Get(),GraphMode::Read,
                D3D12_BARRIER_SYNC_PIXEL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE,
                D3D12_BARRIER_SYNC_PIXEL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
            if(MsaaSamples==1)coreColorNode=opaqueTileNode;
            useTileSources(opaqueTileNode,D3D12_BARRIER_SYNC_ALL_SHADING);
            if(f.cpuCount)useBuffer(opaqueTileNode,f.hotMeshes.Get(),GraphMode::Read,D3D12_BARRIER_SYNC_ALL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE,D3D12_BARRIER_SYNC_ALL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
            if(f.cpuCount)useBuffer(opaqueTileNode,f.worldInstances.Get(),GraphMode::Read,
                D3D12_BARRIER_SYNC_ALL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE,
                D3D12_BARRIER_SYNC_ALL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
            if(f.instanceCount>f.cpuCount)useBuffer(opaqueTileNode,f.publishedInstances.Get(),GraphMode::Read,
                D3D12_BARRIER_SYNC_ALL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE,
                D3D12_BARRIER_SYNC_ALL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
            useBuffer(opaqueTileNode,materials.Get(),GraphMode::Read,D3D12_BARRIER_SYNC_ALL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE,D3D12_BARRIER_SYNC_ALL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
            if(prismProfile!=6u)for(auto* resource:{cpuOpaqueArguments,cpuOpaqueCount,publishedOpaqueArguments,publishedOpaqueCount})useBuffer(opaqueTileNode,resource,GraphMode::Read,D3D12_BARRIER_SYNC_EXECUTE_INDIRECT,D3D12_BARRIER_ACCESS_INDIRECT_ARGUMENT,D3D12_BARRIER_SYNC_EXECUTE_INDIRECT,D3D12_BARRIER_ACCESS_INDIRECT_ARGUMENT);if(f.lightCount)useBuffer(opaqueTileNode,f.lights.Get(),GraphMode::Read,D3D12_BARRIER_SYNC_PIXEL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE,D3D12_BARRIER_SYNC_PIXEL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);if(passPlan.clusteredLights)for(auto* lightIndexResource:{
                f.clusters.Get(),f.clusterIndices.Get(),
                f.clusterDirectionalIndices.Get(),f.clusterDirectionalCount.Get()})
                useBuffer(opaqueTileNode,lightIndexResource,GraphMode::Read,
                    D3D12_BARRIER_SYNC_PIXEL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE,
                    D3D12_BARRIER_SYNC_PIXEL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);

            if(useLightBvh)
                useBuffer(opaqueTileNode,f.lightBvhNodes.Get(),GraphMode::Read,
                    D3D12_BARRIER_SYNC_PIXEL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE,
                    D3D12_BARRIER_SYNC_PIXEL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
            if(passPlan.rayQueries&&f.rayInstanceCount)waitRayBuild(opaqueTileNode);
            if(passPlan.rayQueries&&f.rayInstanceCount)useBuffer(opaqueTileNode,f.tlas.Get(),GraphMode::Read,D3D12_BARRIER_SYNC_ALL_SHADING,D3D12_BARRIER_ACCESS_RAYTRACING_ACCELERATION_STRUCTURE_READ,D3D12_BARRIER_SYNC_ALL_SHADING,D3D12_BARRIER_ACCESS_RAYTRACING_ACCELERATION_STRUCTURE_READ);if(passPlan.shadowAtlas)useTexture(opaqueTileNode,shadow,GraphMode::Read,D3D12_BARRIER_LAYOUT_SHADER_RESOURCE,D3D12_BARRIER_SYNC_PIXEL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);useTexture(opaqueTileNode,depth,hybridDepth?GraphMode::ReadWrite:GraphMode::Read,D3D12_BARRIER_LAYOUT_DEPTH_STENCIL_WRITE,D3D12_BARRIER_SYNC_DEPTH_STENCIL,hybridDepth?(D3D12_BARRIER_ACCESS_DEPTH_STENCIL_READ|D3D12_BARRIER_ACCESS_DEPTH_STENCIL_WRITE):D3D12_BARRIER_ACCESS_DEPTH_STENCIL_READ);useTexture(opaqueTileNode,hdr,GraphMode::Write,D3D12_BARRIER_LAYOUT_RENDER_TARGET,D3D12_BARRIER_SYNC_RENDER_TARGET,D3D12_BARRIER_ACCESS_RENDER_TARGET);if(passPlan.reflections)useTexture(opaqueTileNode,reflections,GraphMode::Write,D3D12_BARRIER_LAYOUT_RENDER_TARGET,D3D12_BARRIER_SYNC_RENDER_TARGET,D3D12_BARRIER_ACCESS_RENDER_TARGET);

            if(f.rayInstanceCount)useBuffer(opaqueTailNode,f.rayInstanceMap.Get(),GraphMode::Read,
                D3D12_BARRIER_SYNC_PIXEL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE,
                D3D12_BARRIER_SYNC_PIXEL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
            if(MsaaSamples==1)coreColorNode=opaqueTailNode;
            useTileSources(opaqueTailNode,D3D12_BARRIER_SYNC_ALL_SHADING);
            if(f.cpuCount)useBuffer(opaqueTailNode,f.worldInstances.Get(),GraphMode::Read,
                D3D12_BARRIER_SYNC_ALL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE,
                D3D12_BARRIER_SYNC_ALL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
            if(f.instanceCount>f.cpuCount)useBuffer(opaqueTailNode,f.publishedInstances.Get(),GraphMode::Read,
                D3D12_BARRIER_SYNC_ALL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE,
                D3D12_BARRIER_SYNC_ALL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
            useBuffer(opaqueTailNode,materials.Get(),GraphMode::Read,D3D12_BARRIER_SYNC_ALL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE,D3D12_BARRIER_SYNC_ALL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
            if(prismProfile!=6u)for(auto* resource:{cpuOpaqueArguments,cpuOpaqueCount,publishedOpaqueArguments,publishedOpaqueCount})useBuffer(opaqueTailNode,resource,GraphMode::Read,D3D12_BARRIER_SYNC_EXECUTE_INDIRECT,D3D12_BARRIER_ACCESS_INDIRECT_ARGUMENT,D3D12_BARRIER_SYNC_EXECUTE_INDIRECT,D3D12_BARRIER_ACCESS_INDIRECT_ARGUMENT);if(f.lightCount)useBuffer(opaqueTailNode,f.lights.Get(),GraphMode::Read,D3D12_BARRIER_SYNC_PIXEL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE,D3D12_BARRIER_SYNC_PIXEL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);if(passPlan.clusteredLights)for(auto* lightIndexResource:{
                f.clusters.Get(),f.clusterIndices.Get(),
                f.clusterDirectionalIndices.Get(),f.clusterDirectionalCount.Get()})
                useBuffer(opaqueTailNode,lightIndexResource,GraphMode::Read,
                    D3D12_BARRIER_SYNC_PIXEL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE,
                    D3D12_BARRIER_SYNC_PIXEL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);

            if(useLightBvh)
                useBuffer(opaqueTailNode,f.lightBvhNodes.Get(),GraphMode::Read,
                    D3D12_BARRIER_SYNC_PIXEL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE,
                    D3D12_BARRIER_SYNC_PIXEL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
            if(passPlan.rayQueries&&f.rayInstanceCount)waitRayBuild(opaqueTailNode);
            if(passPlan.rayQueries&&f.rayInstanceCount)useBuffer(opaqueTailNode,f.tlas.Get(),GraphMode::Read,D3D12_BARRIER_SYNC_ALL_SHADING,D3D12_BARRIER_ACCESS_RAYTRACING_ACCELERATION_STRUCTURE_READ,D3D12_BARRIER_SYNC_ALL_SHADING,D3D12_BARRIER_ACCESS_RAYTRACING_ACCELERATION_STRUCTURE_READ);if(passPlan.shadowAtlas)useTexture(opaqueTailNode,shadow,GraphMode::Read,D3D12_BARRIER_LAYOUT_SHADER_RESOURCE,D3D12_BARRIER_SYNC_PIXEL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);useTexture(opaqueTailNode,depth,GraphMode::Read,D3D12_BARRIER_LAYOUT_DEPTH_STENCIL_WRITE,D3D12_BARRIER_SYNC_DEPTH_STENCIL,D3D12_BARRIER_ACCESS_DEPTH_STENCIL_READ);useTexture(opaqueTailNode,hdr,GraphMode::Write,D3D12_BARRIER_LAYOUT_RENDER_TARGET,D3D12_BARRIER_SYNC_RENDER_TARGET,D3D12_BARRIER_ACCESS_RENDER_TARGET);if(passPlan.reflections)useTexture(opaqueTailNode,reflections,GraphMode::Write,D3D12_BARRIER_LAYOUT_RENDER_TARGET,D3D12_BARRIER_SYNC_RENDER_TARGET,D3D12_BARRIER_ACCESS_RENDER_TARGET);

            if(MsaaSamples>1){frameGraph.TransitionTexture(opaqueTailNode,hdr,D3D12_BARRIER_LAYOUT_RESOLVE_SOURCE,D3D12_BARRIER_SYNC_RESOLVE,D3D12_BARRIER_ACCESS_RESOLVE_SOURCE);if(passPlan.reflections)frameGraph.TransitionTexture(opaqueTailNode,reflections,D3D12_BARRIER_LAYOUT_RESOLVE_SOURCE,D3D12_BARRIER_SYNC_RESOLVE,D3D12_BARRIER_ACCESS_RESOLVE_SOURCE);}else{frameGraph.TransitionTexture(opaqueTailNode,hdr,D3D12_BARRIER_LAYOUT_SHADER_RESOURCE,D3D12_BARRIER_SYNC_ALL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);if(passPlan.reflections)frameGraph.TransitionTexture(opaqueTailNode,reflections,D3D12_BARRIER_LAYOUT_SHADER_RESOURCE,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);}frameGraph.TransitionTexture(opaqueTailNode,depth,D3D12_BARRIER_LAYOUT_SHADER_RESOURCE,D3D12_BARRIER_SYNC_ALL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);

            if(hybridDepth){
                // Complete the exact hierarchy after color wrote the remaining
                // opaque depth. Reflection post, DLSS and later users see the
                // same final depth resource, never the seed-only hierarchy.
                const auto finalDepthNode=frameGraph.AddPass("Depth.ResolveFinal",GraphQueue::Compute,65,[&](const CompiledNode& compiled,ID3D12GraphicsCommandList7* l){
                    Bind(l,f,false);l->SetComputeRoot32BitConstants(1,4,params,0);
                    l->SetPipelineState(depthResolvePSO.Get());
                    l->Dispatch((renderWidth+7)/8,(renderHeight+7)/8,viewCount);
                    EmitBarriers(l,compiled.barriersDuring[0]);
                    l->SetPipelineState(hizPSO.Get());
                    for(uint32_t mip=1;mip<renderMips;++mip){
                        l->SetComputeRoot32BitConstant(1,mip,1);
                        l->Dispatch((std::max(1u,renderWidth>>mip)+7)/8,(std::max(1u,renderHeight>>mip)+7)/8,viewCount);
                        EmitBarriers(l,compiled.barriersDuring[mip]);
                    }
                    for(uint32_t mip=renderMips;mip<mips;++mip)EmitBarriers(l,compiled.barriersDuring[mip]);
                });
                frameGraph.Dependency(opaqueTailNode,finalDepthNode);
                useTexture(finalDepthNode,depth,GraphMode::Read,D3D12_BARRIER_LAYOUT_SHADER_RESOURCE,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
                useTexture(finalDepthNode,hierarchy,GraphMode::Write,D3D12_BARRIER_LAYOUT_UNORDERED_ACCESS,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS);
                for(uint32_t mip=0;mip<mips;++mip){
                    D3D12_BARRIER_SUBRESOURCE_RANGE range{};range.IndexOrFirstMipLevel=mip;range.NumMipLevels=1;range.NumArraySlices=viewCount;range.NumPlanes=1;
                    frameGraph.TransitionTextureSubresource(finalDepthNode,hierarchy,range,D3D12_BARRIER_LAYOUT_UNORDERED_ACCESS,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,D3D12_BARRIER_LAYOUT_SHADER_RESOURCE,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE,mip+1==mips);
                }
            }

            if(MsaaSamples>1){
                auto resolveNode=frameGraph.AddPass("ResolveColor",GraphQueue::Direct,70,
                    [&](const CompiledNode&,ID3D12GraphicsCommandList7* l){
                        timeDirectPass(l,DirectGpuPass::ResolveColor);
                        for(uint32_t view=0;view<viewCount;view++){
                            l->ResolveSubresource(hdrResolved.resource.Get(),view,
                                hdr.resource.Get(),view,DXGI_FORMAT_R16G16B16A16_FLOAT);
                            if(passPlan.reflections)
                                l->ResolveSubresource(reflectionsResolved.resource.Get(),view,
                                    reflections.resource.Get(),view,DXGI_FORMAT_R16G16B16A16_FLOAT);
                        }
                        timeDirectPass(l,DirectGpuPass::ResolveColor,true);
                    });
                coreColorNode=resolveNode;
                useTexture(resolveNode,hdr,GraphMode::Read,D3D12_BARRIER_LAYOUT_RESOLVE_SOURCE,D3D12_BARRIER_SYNC_RESOLVE,D3D12_BARRIER_ACCESS_RESOLVE_SOURCE);useTexture(resolveNode,hdrResolved,GraphMode::Write,D3D12_BARRIER_LAYOUT_RESOLVE_DEST,D3D12_BARRIER_SYNC_RESOLVE,D3D12_BARRIER_ACCESS_RESOLVE_DEST);if(passPlan.reflections){useTexture(resolveNode,reflections,GraphMode::Read,D3D12_BARRIER_LAYOUT_RESOLVE_SOURCE,D3D12_BARRIER_SYNC_RESOLVE,D3D12_BARRIER_ACCESS_RESOLVE_SOURCE);useTexture(resolveNode,reflectionsResolved,GraphMode::Write,D3D12_BARRIER_LAYOUT_RESOLVE_DEST,D3D12_BARRIER_SYNC_RESOLVE,D3D12_BARRIER_ACCESS_RESOLVE_DEST);}
                frameGraph.TransitionTexture(resolveNode,hdrResolved,D3D12_BARRIER_LAYOUT_SHADER_RESOURCE,D3D12_BARRIER_SYNC_ALL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);if(passPlan.reflections)frameGraph.TransitionTexture(resolveNode,reflectionsResolved,D3D12_BARRIER_LAYOUT_SHADER_RESOURCE,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
            }

            if(temporalReflections){
                auto postNode=frameGraph.AddPass("Post",GraphQueue::Direct,90,
                    [&](const CompiledNode&,ID3D12GraphicsCommandList7* l){
                        timeDirectPass(l,DirectGpuPass::ReflectionPost);
                        Bind(l,f,false);
                        l->SetComputeRoot32BitConstants(1,4,params,0);
                        l->SetPipelineState(denoisePSO.Get());
                        l->Dispatch((renderWidth+7)/8,(renderHeight+7)/8,viewCount);
                        timeDirectPass(l,DirectGpuPass::ReflectionPost,true);
                    });
                useTexture(postNode,resolvedReflection,GraphMode::Read,D3D12_BARRIER_LAYOUT_SHADER_RESOURCE,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);useTexture(postNode,hierarchy,GraphMode::Read,D3D12_BARRIER_LAYOUT_SHADER_RESOURCE,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);if(reflectionHistoryReady){useTexture(postNode,history[previous],GraphMode::Read,D3D12_BARRIER_LAYOUT_SHADER_RESOURCE,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);useTexture(postNode,historyDepth[previous],GraphMode::Read,D3D12_BARRIER_LAYOUT_SHADER_RESOURCE,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);}useTexture(postNode,history[output],GraphMode::Write,D3D12_BARRIER_LAYOUT_UNORDERED_ACCESS,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS);useTexture(postNode,historyDepth[output],GraphMode::Write,D3D12_BARRIER_LAYOUT_UNORDERED_ACCESS,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS);
                frameGraph.TransitionTexture(postNode,history[output],D3D12_BARRIER_LAYOUT_SHADER_RESOURCE,D3D12_BARRIER_SYNC_PIXEL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);frameGraph.TransitionTexture(postNode,historyDepth[output],D3D12_BARRIER_LAYOUT_SHADER_RESOURCE,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
            }
            auto& reflectionColor=temporalReflections?history[output]:resolvedReflection;
            if(mergeReflections){
                auto mergeNode=frameGraph.AddPass("Reflection.Composite",GraphQueue::Direct,91,
                    [&](const CompiledNode&,ID3D12GraphicsCommandList7* l){
                        timeDirectPass(l,DirectGpuPass::ReflectionComposite);
                        Bind(l,f,false);
                        const uint32_t mergeParams[]{0,0,Physical(hdrResolvedUAV),0};
                        l->SetComputeRoot32BitConstants(1,4,mergeParams,0);
                        l->SetPipelineState(mergeReflectionPSO.Get());
                        l->Dispatch((renderWidth+7)/8,(renderHeight+7)/8,viewCount);
                        timeDirectPass(l,DirectGpuPass::ReflectionComposite,true);
                    });
                useTexture(mergeNode,reflectionColor,GraphMode::Read,D3D12_BARRIER_LAYOUT_SHADER_RESOURCE,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
                useTexture(mergeNode,resolvedColor,GraphMode::ReadWrite,D3D12_BARRIER_LAYOUT_UNORDERED_ACCESS,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS);coreColorNode=mergeNode;
            }

        }else if(!sphereProxy){
            auto clearNode=frameGraph.AddPass("Core.ClearVisualTarget",GraphQueue::Direct,60,[&](const CompiledNode& compiled,ID3D12GraphicsCommandList7* l){
                Viewport(l,renderWidth,renderHeight);
                const float color[]={.008f,.013f,.021f,1.f},black[]={0,0,0,0};
                auto rtv=Rtv(hdrRTV);auto dsv=Dsv(depthDSV);
                l->ClearRenderTargetView(rtv,blendSky?black:color,0,nullptr);
                l->ClearDepthStencilView(dsv,D3D12_CLEAR_FLAG_DEPTH,0.0f,0,0,nullptr);
                EmitBarriers(l,compiled.barriersDuring[0]);
                EmitBarriers(l,compiled.barriersDuring[1]);
                if(MsaaSamples>1){
                    EmitBarriers(l,compiled.barriersDuring[2]);
                    for(uint32_t view=0;view<viewCount;++view)l->ResolveSubresource(hdrResolved.resource.Get(),view,hdr.resource.Get(),view,DXGI_FORMAT_R16G16B16A16_FLOAT);
                }
            });
            useTexture(clearNode,hdr,GraphMode::Write,D3D12_BARRIER_LAYOUT_RENDER_TARGET,D3D12_BARRIER_SYNC_RENDER_TARGET,D3D12_BARRIER_ACCESS_RENDER_TARGET);
            useTexture(clearNode,depth,GraphMode::Write,D3D12_BARRIER_LAYOUT_DEPTH_STENCIL_WRITE,D3D12_BARRIER_SYNC_DEPTH_STENCIL,D3D12_BARRIER_ACCESS_DEPTH_STENCIL_READ|D3D12_BARRIER_ACCESS_DEPTH_STENCIL_WRITE);
            if(MsaaSamples>1)useTexture(clearNode,hdrResolved,GraphMode::Write,D3D12_BARRIER_LAYOUT_RESOLVE_DEST,D3D12_BARRIER_SYNC_RESOLVE,D3D12_BARRIER_ACCESS_RESOLVE_DEST);
            frameGraph.TransitionTexture(clearNode,hdr,D3D12_BARRIER_LAYOUT_RENDER_TARGET,D3D12_BARRIER_SYNC_RENDER_TARGET,D3D12_BARRIER_ACCESS_RENDER_TARGET,true);
            frameGraph.TransitionTexture(clearNode,depth,D3D12_BARRIER_LAYOUT_DEPTH_STENCIL_WRITE,D3D12_BARRIER_SYNC_DEPTH_STENCIL,D3D12_BARRIER_ACCESS_DEPTH_STENCIL_READ|D3D12_BARRIER_ACCESS_DEPTH_STENCIL_WRITE,true);
            if(MsaaSamples>1){
                frameGraph.TransitionTexture(clearNode,hdr,D3D12_BARRIER_LAYOUT_RESOLVE_SOURCE,D3D12_BARRIER_SYNC_RESOLVE,D3D12_BARRIER_ACCESS_RESOLVE_SOURCE,true);
                frameGraph.TransitionTexture(clearNode,hdrResolved,D3D12_BARRIER_LAYOUT_SHADER_RESOURCE,D3D12_BARRIER_SYNC_PIXEL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
            }
            coreColorNode=clearNode;
        }


        if(useFxaa){
            if(!aaSourceLease){GpuTextureDesc d{};d.width=renderWidth;d.height=renderHeight;d.depthOrArraySize=viewCount;d.format=DXGI_FORMAT_R16G16B16A16_FLOAT;d.uav=false;d.name=L"FXAA.SpatialSource";aaSourceLease=CreateManagedTexture2D(d);if(!aaSourceLease)Fail("FXAA source allocation");aaSource.resource=aaSourceLease->resource;aaSourceArraySrv=TextureSrv(aaSource.resource.Get(),d.format,{},true);aaSource.layout=D3D12_BARRIER_LAYOUT_COMMON;}
            auto copy=frameGraph.AddPass("FXAA.Snapshot",GraphQueue::Direct,92,[&](const CompiledNode&,ID3D12GraphicsCommandList7* l){l->CopyResource(aaSource.resource.Get(),resolvedColor.resource.Get());});
            useTexture(copy,resolvedColor,GraphMode::Read,D3D12_BARRIER_LAYOUT_COPY_SOURCE,D3D12_BARRIER_SYNC_COPY,D3D12_BARRIER_ACCESS_COPY_SOURCE);useTexture(copy,aaSource,GraphMode::Write,D3D12_BARRIER_LAYOUT_COPY_DEST,D3D12_BARRIER_SYNC_COPY,D3D12_BARRIER_ACCESS_COPY_DEST);
            auto filter=frameGraph.AddPass("FXAA.Spatial",GraphQueue::Direct,93,[&](const CompiledNode&,ID3D12GraphicsCommandList7* l){Bind(l,f,false);uint32_t p[]{DescriptorIndex(aaSourceArraySrv),Physical(hdrResolvedUAV),aaMode,0};l->SetComputeRoot32BitConstants(1,4,p,0);l->SetPipelineState(fxaaPSO.Get());l->Dispatch((renderWidth+7)/8,(renderHeight+7)/8,viewCount);});
            useTexture(filter,aaSource,GraphMode::Read,D3D12_BARRIER_LAYOUT_SHADER_RESOURCE,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);useTexture(filter,resolvedColor,GraphMode::Write,D3D12_BARRIER_LAYOUT_UNORDERED_ACCESS,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS);
            coreColorNode=filter;
        }
        for(auto& domain:externalDomains){domainBuilder.SetDomain(domain->Identity());domain->BuildPasses(domainBuilder,domainContext);}domainBuilder.SetDomain(GpuDomainId::Invalid);

        uint32_t dlssOverlayNode=UINT32_MAX;
        if(runOverlay){
            // The overlay is shared across XR frame slots; the direct queue and
            // the graph hazards serialize mask/list recycling without a CPU wait.
            const uint32_t current=cutDispatch.overlayCurrent,previous=cutDispatch.overlayPrevious;
            const bool reset=cutDispatch.overlayReset;
            auto clearMarks=frameGraph.AddPass("Projectile.ClearPreviousTiles",GraphQueue::Direct,94,[&,current,previous,reset](const CompiledNode&,ID3D12GraphicsCommandList7* l){
                const UINT zeros[4]{};
                ID3D12DescriptorHeap* heaps[]{descriptors.Get(),samplers.Get()};
                l->SetDescriptorHeaps(2,heaps);
                if(reset){
                    l->ClearUnorderedAccessViewUint(Gpu(Physical(cutOverlayUAV)),Cpu(Physical(cutOverlayUAV)),cutOverlayMask.resource.Get(),zeros,0,nullptr);
                    l->ClearUnorderedAccessViewUint(Gpu(Physical(cutOverlayTileLastSeenUAV)),Cpu(Physical(cutOverlayTileLastSeenUAV)),cutOverlayTileLastSeen.Get(),zeros,0,nullptr);
                    for(uint32_t i=0;i<2;++i)
                        l->ClearUnorderedAccessViewUint(Gpu(Physical(cutOverlayActiveCountUAVs[i])),Cpu(Physical(cutOverlayActiveCountUAVs[i])),cutOverlayActiveCounts[i].Get(),zeros,0,nullptr);
                }else{
                    BindCutPipeline(l,CutKernel::ClearTiles,cutDispatch.overlay);
                    l->ExecuteIndirect(dispatchIndirect.Get(),1,cutOverlayTileDispatchArgs.Get(),
                                       UINT64(previous)*sizeof(D3D12_DISPATCH_ARGUMENTS),nullptr,0);
                    // The opposite list is now vacant for this frame.
                    l->ClearUnorderedAccessViewUint(Gpu(Physical(cutOverlayActiveCountUAVs[current])),Cpu(Physical(cutOverlayActiveCountUAVs[current])),cutOverlayActiveCounts[current].Get(),zeros,0,nullptr);
                }
            });
            useTexture(clearMarks,cutOverlayMask,GraphMode::Write,D3D12_BARRIER_LAYOUT_UNORDERED_ACCESS,
                D3D12_BARRIER_SYNC_ALL,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS);
            useBuffer(clearMarks,cutOverlayActiveCounts[current].Get(),GraphMode::Write,
                D3D12_BARRIER_SYNC_CLEAR_UNORDERED_ACCESS_VIEW,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,
                D3D12_BARRIER_SYNC_CLEAR_UNORDERED_ACCESS_VIEW,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS);
            if(reset){
                useBuffer(clearMarks,cutOverlayTileLastSeen.Get(),GraphMode::Write,
                    D3D12_BARRIER_SYNC_CLEAR_UNORDERED_ACCESS_VIEW,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,
                    D3D12_BARRIER_SYNC_CLEAR_UNORDERED_ACCESS_VIEW,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS);
                useBuffer(clearMarks,cutOverlayActiveCounts[previous].Get(),GraphMode::Write,
                    D3D12_BARRIER_SYNC_CLEAR_UNORDERED_ACCESS_VIEW,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,
                    D3D12_BARRIER_SYNC_CLEAR_UNORDERED_ACCESS_VIEW,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS);
            }else{
                useBuffer(clearMarks,cutOverlayActiveTiles[previous].Get(),GraphMode::Read,
                    D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,
                    D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS);
                useBuffer(clearMarks,cutOverlayTileDispatchArgs.Get(),GraphMode::Read,
                    D3D12_BARRIER_SYNC_EXECUTE_INDIRECT,D3D12_BARRIER_ACCESS_INDIRECT_ARGUMENT,
                    D3D12_BARRIER_SYNC_EXECUTE_INDIRECT,D3D12_BARRIER_ACCESS_INDIRECT_ARGUMENT);
            }
            auto markBuffers=[&](uint32_t node){
                for(auto* buffer:{cutOverlayTileLastSeen.Get(),cutOverlayActiveTiles[current].Get(),
                                  cutOverlayActiveCounts[current].Get()})
                    useBuffer(node,buffer,GraphMode::ReadWrite,
                        D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,
                        D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS);
            };
            uint32_t marksProducer=clearMarks;
            if(stepProjectiles){
                auto stamp=frameGraph.AddPass("Projectile.Stamp",GraphQueue::Direct,95,
                    [&](const CompiledNode&,ID3D12GraphicsCommandList7* l){
                        BindCutPipeline(l,CutKernel::Stamp,cutDispatch.overlay);
                        l->Dispatch(CutProjectileCapacity,xr.viewCount,1);
                    });
                frameGraph.Dependency(clearMarks,stamp);
                useBuffer(stamp,cutProjectiles[cutDispatch.destination].Get(),GraphMode::Read,
                    D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE,
                    D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
                useTexture(stamp,cutOverlayMask,GraphMode::ReadWrite,D3D12_BARRIER_LAYOUT_UNORDERED_ACCESS,
                    D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS);
                markBuffers(stamp);
                marksProducer=stamp;
            }
            if(aimVisible){
                auto laser=frameGraph.AddPass("Projectile.Laser",GraphQueue::Direct,95,[&](const CompiledNode&,ID3D12GraphicsCommandList7* l){
                    BindCutPipeline(l,CutKernel::Laser,cutDispatch.overlay);
                    l->Dispatch((width+height+63u)/64u,cutDispatch.laserLines,xr.viewCount);
                });
                frameGraph.Dependency(marksProducer,laser);
                useTexture(laser,cutOverlayMask,GraphMode::ReadWrite,D3D12_BARRIER_LAYOUT_UNORDERED_ACCESS,
                    D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS);
                if(!sphereProxy&&(xr.basaltRay||xr.laserAfterimageCount))
                    useTexture(laser,depth,GraphMode::Read,D3D12_BARRIER_LAYOUT_SHADER_RESOURCE,
                        D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
                markBuffers(laser);
                marksProducer=laser;
            }
            auto args=frameGraph.AddPass("Projectile.BuildTileArgs",GraphQueue::Direct,95,[&](const CompiledNode&,ID3D12GraphicsCommandList7* l){
                BindCutPipeline(l,CutKernel::BuildTileArgs,cutDispatch.overlay);
                l->Dispatch(1,1,1);
            });
            frameGraph.Dependency(marksProducer,args);
            useBuffer(args,cutOverlayActiveCounts[current].Get(),GraphMode::Read,
                D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,
                D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS);
            useBuffer(args,cutOverlayTileDispatchArgs.Get(),GraphMode::Write,
                D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,
                D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS);
            if(!hdrProjectileComposite)dlssOverlayNode=args;
            else{
                auto composite=frameGraph.AddPass("Projectile.Composite",GraphQueue::Direct,96,[&,current](const CompiledNode&,ID3D12GraphicsCommandList7* l){
                    BindCutPipeline(l,CutKernel::Composite,cutDispatch.overlay);
                    l->ExecuteIndirect(dispatchIndirect.Get(),1,cutOverlayTileDispatchArgs.Get(),
                                       UINT64(current)*sizeof(D3D12_DISPATCH_ARGUMENTS),nullptr,0);
                });
                frameGraph.Dependency(coreColorNode,composite);
                frameGraph.Dependency(args,composite);
                useBuffer(composite,cutOverlayTileDispatchArgs.Get(),GraphMode::Read,
                    D3D12_BARRIER_SYNC_EXECUTE_INDIRECT,D3D12_BARRIER_ACCESS_INDIRECT_ARGUMENT,
                    D3D12_BARRIER_SYNC_EXECUTE_INDIRECT,D3D12_BARRIER_ACCESS_INDIRECT_ARGUMENT);
                useBuffer(composite,cutOverlayActiveTiles[current].Get(),GraphMode::Read,
                    D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,
                    D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS);
                useTexture(composite,cutOverlayMask,GraphMode::Read,D3D12_BARRIER_LAYOUT_SHADER_RESOURCE,
                    D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
                useTexture(composite,resolvedColor,GraphMode::ReadWrite,D3D12_BARRIER_LAYOUT_UNORDERED_ACCESS,
                    D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS);
                coreColorNode=composite;
            }
        }
        // 4e: raster/collision read the previously committed block ranges.
        // The current frame clips only BVH-selected blocks after all readers,
        // then publishes their new cache generation atomically for next frame.
        uint32_t cutStageNode=UINT32_MAX;
        const uint32_t cutToolMask=drawCut?
            uint32_t(cutDispatch.projectileCut!=0)+2u*uint32_t(cutDispatch.laserCut!=0):0u;
        const uint32_t cutTraceMask=cutDiagnosticEnabled&&!f.cutDiagnosticFence?cutToolMask:0u;
        const uint32_t cutCacheMask=!f.cutCacheReadbackFence?cutToolMask:0u;
        if(cutCacheMask&&!f.cutCacheReadback)
            f.cutCacheReadback=Host(2u*sizeof(uint32_t),D3D12_HEAP_TYPE_READBACK);
        if(cutTraceMask&&!f.cutDiagnosticReadback)
            f.cutDiagnosticReadback=Host(2u*CutDiagnosticStride,D3D12_HEAP_TYPE_READBACK);
        const bool samplePendingImpacts=cutDispatch.projectileCut&&!stepProjectiles&&
            !f.cutImpactReadbackFence;
        if(samplePendingImpacts&&!f.cutImpactReadback)
            f.cutImpactReadback=Host(sizeof(uint32_t),D3D12_HEAP_TYPE_READBACK);
        if(drawCut&&(cutDispatch.projectileCut||cutDispatch.laserCut)){
            auto stage=frameGraph.AddPass("Cut.LocalBlocks",GraphQueue::Direct,97,
                [&](const CompiledNode&,ID3D12GraphicsCommandList7* l){
                    timeDirectPass(l,DirectGpuPass::CutLocal);
                    auto cacheBarrier=[&](ID3D12Resource* r){
                        BBarrier(l,r,D3D12_BARRIER_SYNC_COMPUTE_SHADING,
                            D3D12_BARRIER_SYNC_COMPUTE_SHADING,
                            D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,
                            D3D12_BARRIER_ACCESS_UNORDERED_ACCESS|
                                D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
                    };
                    // Both operations may finish on the same frame if SCORIA
                    // was already in flight. The second reads the first commit.
                    for(const auto parameters:{cutDispatch.projectileCut,cutDispatch.laserCut}){
                        if(!parameters)continue;
                        const bool laser=parameters==cutDispatch.laserCut;
                        if(laser&&cutDispatch.projectileCut){
                            for(auto* arguments:{cutDispatchArguments.Get(),cutCacheDispatch.Get()})
                                BBarrier(l,arguments,D3D12_BARRIER_SYNC_EXECUTE_INDIRECT,
                                    D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_INDIRECT_ARGUMENT,
                                    D3D12_BARRIER_ACCESS_UNORDERED_ACCESS);
                            for(auto* resource:{cutState.Get(),cutCandidateSelection.Get(),
                                               cutScratch.Get(),cutCacheWork.Get()})
                                BBarrier(l,resource,D3D12_BARRIER_SYNC_COMPUTE_SHADING,
                                    D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE|
                                    D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS|
                                    D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
                            cacheBarrier(cutControl.Get());
                            cacheBarrier(cutBrushes.Get());
                            cacheBarrier(cutBrushCells.Get());
                            if(drawDebris)cacheBarrier(debris.events.Get());
                        }
                        BindCutPipeline(l,CutKernel::Begin,parameters);
                        l->Dispatch(1,1,1);
                        if(!laser&&cutDispatch.buildingReadback)
                            cacheBarrier(cutFrames[frameSlot].buildingHits.Get());
                        if(drawDebris)cacheBarrier(debris.events.Get());
                        BBarrier(l,cutControl.Get(),D3D12_BARRIER_SYNC_COMPUTE_SHADING,
                            D3D12_BARRIER_SYNC_COMPUTE_SHADING,
                            D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,
                            D3D12_BARRIER_ACCESS_UNORDERED_ACCESS);
                        BBarrier(l,cutDispatchArguments.Get(),D3D12_BARRIER_SYNC_COMPUTE_SHADING,
                            D3D12_BARRIER_SYNC_EXECUTE_INDIRECT,
                            D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,
                            D3D12_BARRIER_ACCESS_INDIRECT_ARGUMENT);
                        // BeginCut also advances the unique attempt stamp in
                        // cutState.w. Publish it alongside BVH candidate marks.
                        BBarrier(l,cutState.Get(),
                            D3D12_BARRIER_SYNC_COMPUTE_SHADING,
                            D3D12_BARRIER_SYNC_COMPUTE_SHADING,
                            D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,
                            D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
                        BBarrier(l,cutCandidateSelection.Get(),D3D12_BARRIER_SYNC_COMPUTE_SHADING,
                            D3D12_BARRIER_SYNC_COMPUTE_SHADING,
                            D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,
                            D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
                        BindCutPipeline(l,CutKernel::CacheClear,parameters);
                        l->ExecuteIndirect(dispatchIndirect.Get(),1,cutDispatchArguments.Get(),0,nullptr,0);
                        cacheBarrier(cutCacheBlocks[1].Get());
                        cacheBarrier(cutCacheResults.Get());
                        BindCutPipeline(l,CutKernel::Clip,parameters);
                        l->ExecuteIndirect(dispatchIndirect.Get(),1,cutDispatchArguments.Get(),0,nullptr,0);
                        if(laser){
                            cacheBarrier(cutScratch.Get());
                            cacheBarrier(cutWallCounts.Get());
                            cacheBarrier(cutControl.Get());
                            cacheBarrier(cutBrushCandidates.Get());
                            BindCutPipeline(l,CutKernel::GatherLaserSections,parameters);
                            l->Dispatch(LaserSweep::MaxPlanes,1,1);
                            cacheBarrier(cutWallCounts.Get());
                            cacheBarrier(cutWallSegments.Get());
                            cacheBarrier(cutBrushCandidates.Get());
                            BindCutPipeline(l,CutKernel::BuildLaserWallArgs,parameters);
                            l->Dispatch(1,1,1);
                            cacheBarrier(cutBrushCandidates.Get());
                            BBarrier(l,cutWallDispatch.Get(),D3D12_BARRIER_SYNC_COMPUTE_SHADING,
                                D3D12_BARRIER_SYNC_EXECUTE_INDIRECT,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,
                                D3D12_BARRIER_ACCESS_INDIRECT_ARGUMENT);
                            BindCutPipeline(l,CutKernel::EmitLaserWalls,parameters);
                            l->ExecuteIndirect(dispatchIndirect.Get(),1,cutWallDispatch.Get(),0,nullptr,0);
                        }
                        BBarrier(l,cutControl.Get(),D3D12_BARRIER_SYNC_COMPUTE_SHADING,
                            D3D12_BARRIER_SYNC_COMPUTE_SHADING,
                            D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,
                            D3D12_BARRIER_ACCESS_UNORDERED_ACCESS);
                        // Only selected blocks populate temporary triangle scratch.
                        // CacheCount and CacheScatter read that local scratch.
                        BBarrier(l,cutScratch.Get(),D3D12_BARRIER_SYNC_COMPUTE_SHADING,
                                D3D12_BARRIER_SYNC_COMPUTE_SHADING,
                                D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,
                                D3D12_BARRIER_ACCESS_UNORDERED_ACCESS|
                                    D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
                        // The persistent block cache is the authoritative source
                        // for collision and raster after the first successful cut.
                        // Scratch is never published as a complete world mesh.
                        BindCutPipeline(l,CutKernel::CacheBegin,parameters);
                        l->Dispatch(1,1,1);
                        cacheBarrier(cutCacheResults.Get());
                        cacheBarrier(cutCacheWork.Get());
                        BBarrier(l,cutCacheDispatch.Get(),
                            D3D12_BARRIER_SYNC_COMPUTE_SHADING,
                            D3D12_BARRIER_SYNC_EXECUTE_INDIRECT,
                            D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,
                            D3D12_BARRIER_ACCESS_INDIRECT_ARGUMENT);
                        auto dispatchCache=[&](CutKernel kernel,UINT64 offset){
                            BindCutPipeline(l,kernel,parameters);
                            l->ExecuteIndirect(dispatchIndirect.Get(),1,cutCacheDispatch.Get(),
                                               offset,nullptr,0);
                        };
                        cacheBarrier(cutCacheResults.Get());
                        BindCutPipeline(l,CutKernel::CacheCount,parameters);
                        l->ExecuteIndirect(dispatchIndirect.Get(),1,
                            cutCacheDispatch.Get(),0,nullptr,0);
                        cacheBarrier(cutCacheResults.Get());
                        cacheBarrier(cutCacheWork.Get());
                        // All prior readers of these ranges ran before the late Direct pass.
                        BBarrier(l,cutCachePool.Get(),D3D12_BARRIER_SYNC_COMPUTE_SHADING,
                            D3D12_BARRIER_SYNC_COMPUTE_SHADING,
                            D3D12_BARRIER_ACCESS_SHADER_RESOURCE,
                            D3D12_BARRIER_ACCESS_UNORDERED_ACCESS);
                        dispatchCache(CutKernel::CacheReserve,12u);
                        for(auto* r:{cutCachePool.Get(),cutCacheBlocks[1].Get(),
                                     cutCacheAllocator.Get(),cutCacheWork.Get()})cacheBarrier(r);
                        dispatchCache(CutKernel::CacheScatter,0u);
                        for(auto* r:{cutCachePool.Get(),cutCacheResults.Get(),
                                     cutCacheWork.Get()})cacheBarrier(r);
                        dispatchCache(CutKernel::CacheValidate,12u);
                        cacheBarrier(cutCacheWork.Get());
                        BBarrier(l,cutCacheBlocks[0].Get(),D3D12_BARRIER_SYNC_COMPUTE_SHADING,
                            D3D12_BARRIER_SYNC_COMPUTE_SHADING,
                            D3D12_BARRIER_ACCESS_SHADER_RESOURCE,
                            D3D12_BARRIER_ACCESS_UNORDERED_ACCESS);
                        dispatchCache(CutKernel::CachePublish,12u);
                        for(auto* r:{cutCacheBlocks[0].Get(),cutCachePool.Get(),
                                     cutCacheAllocator.Get(),cutCacheDrawArguments.Get()})cacheBarrier(r);
                        BindCutPipeline(l,CutKernel::CacheCommit,parameters);
                        l->Dispatch(1,1,1);
                        cacheBarrier(cutCacheState.Get());
                        // Advance the cut revision ONLY after its local ranges
                        // have been validated. A failed impact leaves both
                        // generations and the previous visible mesh untouched.
                        // The local clipping and counting passes read cutState
                        // as SRV between selection and final publication.
                        BBarrier(l,cutState.Get(),
                            D3D12_BARRIER_SYNC_COMPUTE_SHADING,
                            D3D12_BARRIER_SYNC_COMPUTE_SHADING,
                            D3D12_BARRIER_ACCESS_SHADER_RESOURCE,
                            D3D12_BARRIER_ACCESS_SHADER_RESOURCE|
                                D3D12_BARRIER_ACCESS_UNORDERED_ACCESS);
                        BBarrier(l,cutShadowPredicates.Get(),
                            D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_SYNC_COMPUTE_SHADING,
                            D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS);
                        if(drawDebris)cacheBarrier(debris.events.Get());
                        BindCutPipeline(l,CutKernel::Commit,parameters);
                        l->Dispatch(1,1,1);
                        BBarrier(l,cutState.Get(),D3D12_BARRIER_SYNC_COMPUTE_SHADING,
                            D3D12_BARRIER_SYNC_COMPUTE_SHADING,
                            D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,
                            D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
                        BBarrier(l,cutDrawCount.Get(),D3D12_BARRIER_SYNC_COMPUTE_SHADING,
                            D3D12_BARRIER_SYNC_COMPUTE_SHADING,
                            D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,
                            D3D12_BARRIER_ACCESS_UNORDERED_ACCESS);
                        if(!laser){
                            cacheBarrier(cutControl.Get());
                            BindCutPipeline(l,CutKernel::FinishImpact,parameters);
                            l->Dispatch(1,1,1);
                            if(samplePendingImpacts){
                                BBarrier(l,cutControl.Get(),D3D12_BARRIER_SYNC_COMPUTE_SHADING,
                                    D3D12_BARRIER_SYNC_COPY,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,
                                    D3D12_BARRIER_ACCESS_COPY_SOURCE);
                                l->CopyBufferRegion(f.cutImpactReadback.Get(),0,cutControl.Get(),
                                                    24u,sizeof(uint32_t));
                                BBarrier(l,cutControl.Get(),D3D12_BARRIER_SYNC_COPY,
                                    D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_COPY_SOURCE,
                                    D3D12_BARRIER_ACCESS_UNORDERED_ACCESS);
                            }
                        }
                        if(cutTraceMask){
                            const UINT64 offset=laser?CutDiagnosticStride:0u;
                            const auto snapshot=[&](ID3D12Resource* resource,UINT64 destination,
                                                    UINT64 bytes,D3D12_BARRIER_ACCESS access){
                                BBarrier(l,resource,D3D12_BARRIER_SYNC_COMPUTE_SHADING,
                                    D3D12_BARRIER_SYNC_COPY,access,D3D12_BARRIER_ACCESS_COPY_SOURCE);
                                l->CopyBufferRegion(f.cutDiagnosticReadback.Get(),offset+destination,
                                                    resource,0,bytes);
                                BBarrier(l,resource,D3D12_BARRIER_SYNC_COPY,
                                    D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_COPY_SOURCE,access);
                            };
                            snapshot(cutControl.Get(),0,20,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS);
                            snapshot(cutCacheWork.Get(),32,32,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS);
                            snapshot(cutState.Get(),64,16,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
                        }
                        if(cutCacheMask){
                            auto* work=cutCacheWork.Get();
                            BBarrier(l,work,D3D12_BARRIER_SYNC_COMPUTE_SHADING,
                                D3D12_BARRIER_SYNC_COPY,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,
                                D3D12_BARRIER_ACCESS_COPY_SOURCE);
                            l->CopyBufferRegion(f.cutCacheReadback.Get(),laser?sizeof(uint32_t):0u,
                                                work,sizeof(uint32_t),sizeof(uint32_t));
                            BBarrier(l,work,D3D12_BARRIER_SYNC_COPY,D3D12_BARRIER_SYNC_COMPUTE_SHADING,
                                D3D12_BARRIER_ACCESS_COPY_SOURCE,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS);
                        }
                    }
                    for(auto* r:{cutCacheDrawArguments.Get(),cutDrawCount.Get()})
                        BBarrier(l,r,D3D12_BARRIER_SYNC_COMPUTE_SHADING,
                            D3D12_BARRIER_SYNC_EXECUTE_INDIRECT,
                            D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,
                            D3D12_BARRIER_ACCESS_INDIRECT_ARGUMENT);
                    timeDirectPass(l,DirectGpuPass::CutLocal,true);
                });
            cutStageNode=stage;
            frameGraph.Dependency(coreColorNode,stage);
            if(projectileStepNode!=UINT32_MAX)frameGraph.Dependency(projectileStepNode,stage);
            if(cutDispatch.buildingReadback)
                useBuffer(stage,cutFrames[frameSlot].buildingHits.Get(),GraphMode::ReadWrite,
                    D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,
                    D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS);
            if(drawDebris)
                useBuffer(stage,debris.events.Get(),GraphMode::ReadWrite,
                    D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,
                    D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS);
            if(cutDispatch.projectileCut)
                useBuffer(stage,cutPendingImpacts.Get(),GraphMode::ReadWrite,
                    D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,
                    D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS);
            if(cutDispatch.laserCut){
                for(auto* buffer:{cutWallCounts.Get(),cutWallSegments.Get(),cutBrushCandidates.Get()})
                    useBuffer(stage,buffer,GraphMode::ReadWrite,
                        D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,
                        D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS);
                useBuffer(stage,cutWallDispatch.Get(),GraphMode::Write,
                    D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,
                    D3D12_BARRIER_SYNC_EXECUTE_INDIRECT,D3D12_BARRIER_ACCESS_INDIRECT_ARGUMENT);
            }
            if(cutBrushes)for(auto* resource:{cutBrushes.Get(),cutBrushCells.Get()})
                useBuffer(stage,resource,GraphMode::ReadWrite,
                    D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,
                    D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS);
            for(auto* resource:{cutOriginal.Get(),cutSpatialNodes.Get(),cutSpatialBlocks.Get()})
                useBuffer(stage,resource,GraphMode::Read,
                    D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE,
                    D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
            useBuffer(stage,cutCandidateSelection.Get(),GraphMode::ReadWrite,
                D3D12_BARRIER_SYNC_COMPUTE_SHADING,
                D3D12_BARRIER_ACCESS_UNORDERED_ACCESS|D3D12_BARRIER_ACCESS_SHADER_RESOURCE,
                D3D12_BARRIER_SYNC_COMPUTE_SHADING,
                D3D12_BARRIER_ACCESS_UNORDERED_ACCESS|D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
            for(auto* resource:{cutState.Get(),cutScratch.Get(),cutControl.Get()})
                useBuffer(stage,resource,GraphMode::ReadWrite,D3D12_BARRIER_SYNC_COMPUTE_SHADING,
                    D3D12_BARRIER_ACCESS_UNORDERED_ACCESS|
                        D3D12_BARRIER_ACCESS_SHADER_RESOURCE,
                    D3D12_BARRIER_SYNC_COMPUTE_SHADING,
                    D3D12_BARRIER_ACCESS_UNORDERED_ACCESS|
                        D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
            if(cutBrushes){
                cutBrushAttempts=uint32_t(cutDispatch.projectileCut!=0)+uint32_t(cutDispatch.laserCut!=0);
                // Reconcile the upper bound with committed cuts near the end
                // of the allocation. Read only once the submission fence is ready.
                if(!cutBrushSampleFence&&cutBrushBound+cutBrushAttempts>=cutBrushCapacity-128u){
                    if(!cutBrushSample)cutBrushSample=Host(sizeof(uint32_t),D3D12_HEAP_TYPE_READBACK);
                    // Register this read after the write that publishes the sampled generation.
                    cutBrushReadNode=frameGraph.AddPass("Cut.ReadGeneration",GraphQueue::Direct,98,
                        [&](const CompiledNode&,ID3D12GraphicsCommandList7* l){
                            l->CopyBufferRegion(cutBrushSample.Get(),0,cutState.Get(),8u,sizeof(uint32_t));
                        });
                    frameGraph.Dependency(stage,cutBrushReadNode);
                    useBuffer(cutBrushReadNode,cutState.Get(),GraphMode::Read,D3D12_BARRIER_SYNC_COPY,
                        D3D12_BARRIER_ACCESS_COPY_SOURCE,D3D12_BARRIER_SYNC_COPY,D3D12_BARRIER_ACCESS_COPY_SOURCE);
                }
            }
            useBuffer(stage,cutDispatchArguments.Get(),GraphMode::Write,
                D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,
                D3D12_BARRIER_SYNC_EXECUTE_INDIRECT,D3D12_BARRIER_ACCESS_INDIRECT_ARGUMENT);
            useBuffer(stage,cutDrawCount.Get(),GraphMode::Write,
                D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,
                D3D12_BARRIER_SYNC_EXECUTE_INDIRECT,D3D12_BARRIER_ACCESS_INDIRECT_ARGUMENT);
            for(auto* r:{cutCachePool.Get(),cutCacheState.Get(),
                         cutCacheBlocks[0].Get(),cutCacheBlocks[1].Get(),
                         cutCacheAllocator.Get(),
                         cutCacheResults.Get(),cutCacheWork.Get()})
                useBuffer(stage,r,GraphMode::ReadWrite,
                    D3D12_BARRIER_SYNC_COMPUTE_SHADING,
                    D3D12_BARRIER_ACCESS_UNORDERED_ACCESS|
                        D3D12_BARRIER_ACCESS_SHADER_RESOURCE,
                    D3D12_BARRIER_SYNC_COMPUTE_SHADING,
                    D3D12_BARRIER_ACCESS_UNORDERED_ACCESS|
                        D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
            useBuffer(stage,cutCacheDispatch.Get(),GraphMode::ReadWrite,
                D3D12_BARRIER_SYNC_COMPUTE_SHADING|
                    D3D12_BARRIER_SYNC_EXECUTE_INDIRECT,
                D3D12_BARRIER_ACCESS_UNORDERED_ACCESS|
                    D3D12_BARRIER_ACCESS_INDIRECT_ARGUMENT,
                D3D12_BARRIER_SYNC_EXECUTE_INDIRECT,
                D3D12_BARRIER_ACCESS_INDIRECT_ARGUMENT);
            useBuffer(stage,cutShadowPredicates.Get(),GraphMode::ReadWrite,
                D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,
                D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS);
            useBuffer(stage,cutCacheDrawArguments.Get(),GraphMode::Write,
                D3D12_BARRIER_SYNC_COMPUTE_SHADING,
                D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,
                D3D12_BARRIER_SYNC_EXECUTE_INDIRECT,
                D3D12_BARRIER_ACCESS_INDIRECT_ARGUMENT);
        }
        uint32_t lampSnapshotReadNode=UINT32_MAX;
        if(lampSnapshotParameters){
            const auto gather=frameGraph.AddPass("Cut.LampSnapshot",GraphQueue::Direct,98,
                [&](const CompiledNode&,ID3D12GraphicsCommandList7* l){
                    timeDirectPass(l,DirectGpuPass::CutSnapshot);
                    BindCutPipeline(l,CutKernel::BeginLampSnapshot,lampSnapshotParameters);
                    l->Dispatch(1,1,1);
                    BBarrier(l,cutLampSnapshotHeader.Get(),D3D12_BARRIER_SYNC_COMPUTE_SHADING,
                        D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,
                        D3D12_BARRIER_ACCESS_UNORDERED_ACCESS);
                    BindCutPipeline(l,CutKernel::GatherLampSnapshot,lampSnapshotParameters);
                    const uint32_t groups=cutLampBlockCount+
                        cutRange.first+cutRange.count-cutRange.firstWall;
                    l->Dispatch(std::min(groups,65535u),(groups+65534u)/65535u,1);
                    timeDirectPass(l,DirectGpuPass::CutSnapshot,true);
                });
            if(cutStageNode!=UINT32_MAX)frameGraph.Dependency(cutStageNode,gather);
            else if(coreColorNode!=UINT32_MAX)frameGraph.Dependency(coreColorNode,gather);
            for(auto* r:{cutOriginal.Get(),cutCacheBlocks[0].Get(),cutCachePool.Get(),cutCacheState.Get()})
                useBuffer(gather,r,GraphMode::Read,D3D12_BARRIER_SYNC_COMPUTE_SHADING,
                    D3D12_BARRIER_ACCESS_SHADER_RESOURCE,D3D12_BARRIER_SYNC_COMPUTE_SHADING,
                    D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
            for(auto* r:{cutLampSnapshotHeader.Get(),cutLampSnapshotTriangles.Get()})
                useBuffer(gather,r,GraphMode::Write,D3D12_BARRIER_SYNC_COMPUTE_SHADING,
                    D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,D3D12_BARRIER_SYNC_COMPUTE_SHADING,
                    D3D12_BARRIER_ACCESS_UNORDERED_ACCESS);
            lampSnapshotReadNode=frameGraph.AddPass("Cut.ReadLampSnapshot",GraphQueue::Direct,98,
                [&](const CompiledNode&,ID3D12GraphicsCommandList7* l){
                    l->CopyBufferRegion(cutLampSnapshotReadback.Get(),0,cutLampSnapshotHeader.Get(),0,16u);
                    l->CopyBufferRegion(cutLampSnapshotReadback.Get(),16u,cutLampSnapshotTriangles.Get(),0,
                        UINT64(cutLampSnapshotCapacity)*sizeof(CutTriangle));
                });
            frameGraph.Dependency(gather,lampSnapshotReadNode);
            for(auto* r:{cutLampSnapshotHeader.Get(),cutLampSnapshotTriangles.Get()})
                useBuffer(lampSnapshotReadNode,r,GraphMode::Read,D3D12_BARRIER_SYNC_COPY,
                    D3D12_BARRIER_ACCESS_COPY_SOURCE,D3D12_BARRIER_SYNC_COPY,D3D12_BARRIER_ACCESS_COPY_SOURCE);
        }
        uint32_t buildingImpactReadNode=UINT32_MAX;
        if(cutDispatch.buildingReadback&&(stepProjectiles||cutStageNode!=UINT32_MAX)){
            auto& cf=cutFrames[frameSlot];
            buildingImpactReadNode=frameGraph.AddPass("Cut.ReadCampusImpacts",GraphQueue::Direct,98,
                [&](const CompiledNode&,ID3D12GraphicsCommandList7* l){
                    l->CopyBufferRegion(cf.buildingReadback.Get(),0,cf.buildingHits.Get(),0,
                        (CutProjectileCapacity+1u)*sizeof(BuildingImpact));
                });
            frameGraph.Dependency(cutStageNode!=UINT32_MAX?cutStageNode:projectileStepNode,buildingImpactReadNode);
            useBuffer(buildingImpactReadNode,cf.buildingHits.Get(),GraphMode::Read,D3D12_BARRIER_SYNC_COPY,
                D3D12_BARRIER_ACCESS_COPY_SOURCE,D3D12_BARRIER_SYNC_COPY,D3D12_BARRIER_ACCESS_COPY_SOURCE);
        }
        uint32_t dlssEvaluationNode=UINT32_MAX;
        if(useDlss){
            const auto inputNode=frameGraph.AddPass("DLSS.Inputs",GraphQueue::Direct,98,
                [&](const CompiledNode&,ID3D12GraphicsCommandList7* l){
                    RecordDlssInputs(l,f);
                });
            frameGraph.Dependency(coreColorNode,inputNode);
            for(auto* source:{&resolvedColor,&depth})
                useTexture(inputNode,*source,GraphMode::Read,D3D12_BARRIER_LAYOUT_SHADER_RESOURCE,
                    D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
            if(!f.dlssEvaluation.list)CommandsInit(f.dlssEvaluation,D3D12_COMMAND_LIST_TYPE_DIRECT);
            dlssEvaluationNode=frameGraph.AddPass("DLSS.Evaluate",GraphQueue::Direct,99);
            frameGraph.Node(dlssEvaluationNode).standaloneDirectList=f.dlssEvaluation.list.Get();
            frameGraph.Dependency(inputNode,dlssEvaluationNode);
        }

        if(drawMembrane){
            const auto node=frameGraph.AddPass("Membrane.Field",GraphQueue::Direct,97,
                [&](const CompiledNode&,ID3D12GraphicsCommandList7* l){
                    Bind(l,f,false);
                    timeDirectPass(l,DirectGpuPass::Membrane);
                    const uint32_t bindings[]{Physical(membrane.eventSRV),Physical(membrane.fieldUAV)};
                    l->SetComputeRoot32BitConstants(1,2,bindings,0);
                    l->SetPipelineState(membranePSO.Get());
                    l->Dispatch((MembraneFieldSize+7u)/8u,(MembraneFieldSize+7u)/8u,1);
                    timeDirectPass(l,DirectGpuPass::Membrane,true);
                });
            useBuffer(node,membrane.events.Get(),GraphMode::Read,
                D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE,
                D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
            useTexture(node,membrane.field,GraphMode::Write,D3D12_BARRIER_LAYOUT_UNORDERED_ACCESS,
                D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS);
        }

        if(drawDebris){
            const auto node=frameGraph.AddPass("Debris.Update",GraphQueue::Direct,98,
                [&](const CompiledNode&,ID3D12GraphicsCommandList7* l){
                    timeDirectPass(l,DirectGpuPass::DebrisUpdate);
                    Bind(l,f,false);
                    const uint32_t bindings[]{Physical(debris.eventUAV),Physical(debris.floorUAV),
                                              Physical(debris.argsUAV)};
                    l->SetComputeRoot32BitConstants(1,3,bindings,0);
                    l->SetPipelineState(debrisBuildPSO.Get());
                    l->Dispatch(1,1,1);
                    timeDirectPass(l,DirectGpuPass::DebrisUpdate,true);
                });
            for(auto* buffer:{debris.events.Get(),debris.floor.Get()})
                useBuffer(node,buffer,GraphMode::ReadWrite,
                    D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,
                    D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS);
            useBuffer(node,debris.drawArgs.Get(),GraphMode::Write,
                D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,
                D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS);
            for(auto* source:{materials.Get(),cutOriginal.Get(),cutSpatialNodes.Get(),
                             cutCacheState.Get(),cutCacheBlocks[0].Get(),cutCacheBlocks[1].Get(),
                             cutCachePool.Get()})
                if(source)useBuffer(node,source,GraphMode::Read,
                    D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE,
                    D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
        }

        const auto viewModels=PrepareVrViewModels(f,xr);
        bool dlssPresented=false;
        auto presentNode=frameGraph.AddPass("Present",GraphQueue::Direct,100,[&](const CompiledNode&,ID3D12GraphicsCommandList7* l){
            timeDirectPass(l,DirectGpuPass::Present);
            uint32_t dlssStatus=dlssUsable?0u:Invalid;
            if(useDlss)dlssStatus=dlssPresented?uint32_t(std::lround(1000.f*float(renderWidth)/float(width))):Invalid;
            if(dlssPresented)TransitionDlssOutputs(l,D3D12_RESOURCE_STATE_UNORDERED_ACCESS,
                                                   D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
            auto* output=xrColorTargets[xr.color].Get();
            D3D12_TEXTURE_BARRIER displayBarrier{};
            D3D12_BARRIER_GROUP displayGroup{};displayGroup.Type=D3D12_BARRIER_TYPE_TEXTURE;displayGroup.NumBarriers=1;displayGroup.pTextureBarriers=&displayBarrier;
            if(outputSurface.desktop){
                const bool simultaneous=(output->GetDesc().Flags&D3D12_RESOURCE_FLAG_ALLOW_SIMULTANEOUS_ACCESS)!=0;
                displayBarrier.SyncBefore=D3D12_BARRIER_SYNC_NONE;displayBarrier.SyncAfter=D3D12_BARRIER_SYNC_RENDER_TARGET;
                displayBarrier.AccessBefore=D3D12_BARRIER_ACCESS_NO_ACCESS;displayBarrier.AccessAfter=D3D12_BARRIER_ACCESS_RENDER_TARGET;
                displayBarrier.LayoutBefore=D3D12_BARRIER_LAYOUT_PRESENT;displayBarrier.LayoutAfter=simultaneous?D3D12_BARRIER_LAYOUT_COMMON:D3D12_BARRIER_LAYOUT_RENDER_TARGET;
                displayBarrier.pResource=output;l->Barrier(1,&displayGroup);
            }
            DrawPresentComposite(l,f,xr,params,{dlssStatus,presentReflections,useDlss});
            if(dlssPresented)TransitionDlssOutputs(l,D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,
                                                   D3D12_RESOURCE_STATE_UNORDERED_ACCESS);

            if(drawDebris){
                timeDirectPass(l,DirectGpuPass::DebrisDraw);
                l->SetPipelineState(debrisDrawPSO.Get());
                l->ExecuteIndirect(debrisDrawSignature.Get(),1,debris.drawArgs.Get(),0,nullptr,0);
                timeDirectPass(l,DirectGpuPass::DebrisDraw,true);
            }
            if(drawSoilSpray){
                l->SetPipelineState(soilSprayPSO.Get());
                l->SetGraphicsRoot32BitConstant(1,Physical(f.soilSpraySRV),0);
                l->DrawInstanced(6u,uint32_t(soilSpray.size())*64u,0u,0u);
            }
            if(viewModels)DrawVrViewModels(l,viewModels);
            timeDirectPass(l,DirectGpuPass::Present,true);
            RecordCapture(l,output);
            if(spectator.mode)RecordSpectator(l,output,xr,viewModels);
            if(outputSurface.desktop){
                displayBarrier.SyncBefore=D3D12_BARRIER_SYNC_ALL;displayBarrier.SyncAfter=D3D12_BARRIER_SYNC_NONE;
                displayBarrier.AccessBefore=D3D12_BARRIER_ACCESS_RENDER_TARGET;displayBarrier.AccessAfter=D3D12_BARRIER_ACCESS_NO_ACCESS;
                displayBarrier.LayoutBefore=displayBarrier.LayoutAfter;displayBarrier.LayoutAfter=D3D12_BARRIER_LAYOUT_PRESENT;
                l->Barrier(1,&displayGroup);
            }
        });
        if(!proxyOnly){
            useTexture(presentNode,resolvedColor,GraphMode::Read,D3D12_BARRIER_LAYOUT_SHADER_RESOURCE,D3D12_BARRIER_SYNC_PIXEL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
            if(presentReflections)useTexture(presentNode,temporalReflections?history[output]:resolvedReflection,GraphMode::Read,D3D12_BARRIER_LAYOUT_SHADER_RESOURCE,D3D12_BARRIER_SYNC_PIXEL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
            useTexture(presentNode,depth,GraphMode::Read,D3D12_BARRIER_LAYOUT_SHADER_RESOURCE,D3D12_BARRIER_SYNC_PIXEL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
        }
        if(!sphereProxy&&atmosphere.radius>0.f&&atmosphere.density>0.f&&c.atmosphereParams.x>=0.f)
            useTexture(presentNode,shadow,GraphMode::Read,D3D12_BARRIER_LAYOUT_SHADER_RESOURCE,
                D3D12_BARRIER_SYNC_PIXEL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
        if(drawMembrane)
            useTexture(presentNode,membrane.field,GraphMode::Read,D3D12_BARRIER_LAYOUT_SHADER_RESOURCE,
                D3D12_BARRIER_SYNC_PIXEL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);

        if(drawDebris){
            useBuffer(presentNode,debris.events.Get(),GraphMode::Read,
                D3D12_BARRIER_SYNC_VERTEX_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE,
                D3D12_BARRIER_SYNC_VERTEX_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
            useBuffer(presentNode,debris.floor.Get(),GraphMode::Read,
                D3D12_BARRIER_SYNC_PIXEL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE,
                D3D12_BARRIER_SYNC_PIXEL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
            useBuffer(presentNode,debris.drawArgs.Get(),GraphMode::Read,
                D3D12_BARRIER_SYNC_EXECUTE_INDIRECT,D3D12_BARRIER_ACCESS_INDIRECT_ARGUMENT,
                D3D12_BARRIER_SYNC_EXECUTE_INDIRECT,D3D12_BARRIER_ACCESS_INDIRECT_ARGUMENT);
        }
        if(viewModels){
            for(auto* buffer:{phosphorOrbit.vertices.Get(),phosphorOrbit.indices.Get()}){
                useBuffer(presentNode,buffer,GraphMode::Read,
                    D3D12_BARRIER_SYNC_VERTEX_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE,
                    D3D12_BARRIER_SYNC_VERTEX_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
            }
        }
        useSmoke(presentNode);
        if(coreColorNode!=Invalid)frameGraph.Dependency(coreColorNode,presentNode);
        if(useDlss)frameGraph.Dependency(dlssEvaluationNode,presentNode);
        if(dlssOverlayNode!=Invalid){
            frameGraph.Dependency(dlssOverlayNode,presentNode);
            useTexture(presentNode,cutOverlayMask,GraphMode::Read,D3D12_BARRIER_LAYOUT_SHADER_RESOURCE,
                D3D12_BARRIER_SYNC_PIXEL_SHADING,D3D12_BARRIER_ACCESS_SHADER_RESOURCE);
        }
        if(cutStageNode!=UINT32_MAX)
            frameGraph.Dependency(cutStageNode,presentNode);
        if(!residency.Prepare(direct.fence->GetCompletedValue(),managedMemory.Budget().headroom)){
            if(previousScratch){
                ReleaseDescriptor(cutScratchSRV);
                ReleaseDescriptor(cutScratchUAV);
                cutScratch=std::move(previousScratch);
                cutScratchSRV=previousScratchSRV;
                cutScratchUAV=previousScratchUAV;
                cutCapacity=previousScratchCapacity;
            }
            if(previousPool){
                ReleaseDescriptor(cutCachePoolSRV);
                ReleaseDescriptor(cutCachePoolUAV);
                cutCachePool=std::move(previousPool);
                cutCachePoolSRV=previousPoolSRV;
                cutCachePoolUAV=previousPoolUAV;
                cutCachePoolCapacity=previousPoolCapacity;
            }
            if(previousBrushes){
                ReleaseDescriptor(cutBrushesUAV);
                ReleaseDescriptor(cutBrushCandidatesUAV);
                cutBrushes=std::move(previousBrushes);
                cutBrushCandidates=std::move(previousCandidates);
                cutBrushesUAV=previousBrushUAV;
                cutBrushCandidatesUAV=previousCandidatesUAV;
                cutBrushCapacity=previousBrushCapacity;
            }
            releasePublications(true);publications.clear();managedMemory.EndFrame(SubmittedFences());
            endDomains();active=nullptr;historyReady=false;outputFrame.presentationFailure=XRFrameFailure::GraphResidency;return;
        }
        for(const auto& bound:publications)frameGraph.PublicationComplete(bound.publication,presentNode);
        // A19: residency is an external GPU dependency of the actual graph
        // consumers, not a queue-wide prologue. COPY has explicit resource uses.
        // Compute/direct also dereference bindless descriptors and GPU-generated
        // addresses, so keep their conservative coverage until those accesses
        // are fully declared. Unmapped placed heaps retain a safe fallback.
        const auto pendingResidency=residency.PendingDependencies();
        uint32_t residencyCopyNodes=0,residencyCopyGated=0;
        uint64_t residencyCopyFence=0;
        if(pendingResidency.latest){
            for(uint32_t index=0;index<frameGraph.NodeCount();++index){
                const auto& node=frameGraph.Node(index);
                uint64_t needed=pendingResidency.latest;
                if(node.queue==GraphQueue::Copy){
                    ++residencyCopyNodes;
                    needed=0;
                    for(const auto& use:node.uses)
                        needed=std::max(needed,pendingResidency.CopyFence(use.resource));
                    // A return-only publication pass has no memory access.
                    if(needed){++residencyCopyGated;residencyCopyFence=std::max(residencyCopyFence,needed);}
                }
                if(needed)frameGraph.ExternalWait(index,residency.Fence(),needed);
            }
        }
        frameGraph.CompileExecutionBatches();
        if(frameNumber%72u==0u||(pendingResidency.latest&&pendingResidency.latest!=residencyDiagnosticFence)){
            std::array<uint32_t,GraphQueueCount> waits{};
            for(const auto& batch:frameGraph.executionBatches)
                for(const auto& wait:batch.pass.externalWaits)
                    if(wait.fence==residency.Fence())++waits[QI(batch.queue)];
            char line[512];
            std::snprintf(line,sizeof(line),
                "mg2_a19 render=%llu completed=%llu pending=%llu shader_only=%u other=%u exact_resources=%zu heap_fence=%llu copy_nodes=%u copy_gated=%u copy_fence=%llu waits_copy=%u waits_compute=%u waits_direct=%u global_waits=0\r\n",
                static_cast<unsigned long long>(frameNumber),
                static_cast<unsigned long long>(pendingResidency.completed),
                static_cast<unsigned long long>(pendingResidency.latest),
                pendingResidency.shaderOnlyCount,pendingResidency.otherCount,pendingResidency.resources.size(),
                static_cast<unsigned long long>(pendingResidency.heapFence),
                residencyCopyNodes,residencyCopyGated,static_cast<unsigned long long>(residencyCopyFence),
                waits[QI(GraphQueue::Copy)],waits[QI(GraphQueue::Compute)],waits[QI(GraphQueue::Direct)]);
            DiagnosticLine(line);
        }
        residencyDiagnosticFence=pendingResidency.latest;
        float dlssCpuMs=-1.f;
        if(useDlss){
            f.dlssEvaluation.Reset();
            const int64_t evaluationStart=dlssDiagnosticEnabled?QpcCounter():0;
            dlssPresented=EvaluateDlss(f.dlssEvaluation.list.Get(),c,resetDlssHistory);
            if(evaluationStart)dlssCpuMs=float(QpcSeconds(QpcCounter()-evaluationStart)*1000.0);
            f.dlssEvaluation.Close();
        }
        auto batchCommands=[&](GraphQueue queue,uint32_t index)->Commands&{
            auto& slots=f.batchCommands[QI(queue)];while(slots.size()<=index){auto commands=std::make_unique<Commands>();CommandsInit(*commands,queue==GraphQueue::Copy?D3D12_COMMAND_LIST_TYPE_COPY:queue==GraphQueue::Compute?D3D12_COMMAND_LIST_TYPE_COMPUTE:D3D12_COMMAND_LIST_TYPE_DIRECT);slots.push_back(std::move(commands));}return *slots[index];
        };
        const auto progress=coordinator.progress?
            coordinator.progress:std::make_shared<GpuSubmissionProgress>();


        for(const auto& bound:publications)if(bound.deferred){
            if(bound.publication.submission)bound.publication.submission->Observe(progress);
            for(const auto& group:bound.publication.groups)
                if(group.submission)group.submission->Observe(progress);
        }
        auto canSubmit=[&](const GraphPass& pass)->bool{
            for(const auto& wait:pass.externalWaits)
                for(const auto& bound:publications)if(bound.deferred){
                    const auto& pub=bound.publication;
                    if(wait.fence==pub.producerFence.Get()){
                        if(wait.value>pub.producerValue)Fail("GPU publication wait exceeds reserved signal");
                        if(pub.submission){
                            if(!pub.submission->Enqueued(wait.value)){
                                if(coordinator.fallbackSubmitted&&coordinator.fallbackSubmitted())
                                    Fail("GPU producer completed without enqueueing publication signal");
                                return false;
                            }
                        }else if(!coordinator.fallbackSubmitted||!coordinator.fallbackSubmitted())return false;
                    }
                    for(const auto& group:pub.groups)
                        if(wait.fence==group.producerFence.Get()){
                            if(wait.value>group.producerValue)Fail("GPU group wait exceeds reserved signal");
                            if(group.submission){
                                if(!group.submission->Enqueued(wait.value)){
                                    if(coordinator.fallbackSubmitted&&coordinator.fallbackSubmitted())
                                        Fail("GPU producer completed without enqueueing group signal");
                                    return false;
                                }
                            }else if(!coordinator.fallbackSubmitted||!coordinator.fallbackSubmitted())return false;
                        }
                }
            return true;
        };
        bool recordTiming=false;
        uint32_t dlssBatch=Invalid;
        if(measureGpu){
            std::array<uint32_t,GraphQueueCount> counts{};
            for(const auto& batch:frameGraph.executionBatches){
                auto& count=counts[QI(batch.queue)];
                if(dlssDiagnosticEnabled&&useDlss&&batch.queue==GraphQueue::Direct&&
                   std::find(batch.nodes.begin(),batch.nodes.end(),dlssEvaluationNode)!=batch.nodes.end())
                    dlssBatch=count;
                ++count;
            }
            const uint32_t slot=uint32_t(frameNumber%GpuBatchTimer::Slots);
            bool supported=!timerSamples[slot].pending;
            for(uint32_t q=0;q<GraphQueueCount;++q)if(counts[q]){
                if(counts[q]>GpuBatchTimer::MaxBatches||!timerQueues[q].queries||!timerQueues[q].readback)supported=false;
            }
            if(supported){
                recordTiming=true;timer.slot=slot;timer.counts=counts;
                if(EmptyCostEnabled())timer.directPassMask|=DirectGpuPassBit(DirectGpuPass::Present);
                if(sphereBaselineTiming){
                    timer.directPassMask=DirectGpuPassBit(DirectGpuPass::Present);
                    if(drawMembrane)timer.directPassMask|=DirectGpuPassBit(DirectGpuPass::Membrane);
                    if(scenePassTiming&&coreSceneWork){
                        if(passPlan.rayWork)timer.computePassMask|=DirectGpuPassBit(tlasPass);
                        if(passPlan.rayQueries&&!f.blasWork.Empty())timer.computePassMask|=DirectGpuPassBit(DirectGpuPass::DynamicBlas);
                        if(solarSamplesActive)timer.directPassMask|=DirectGpuPassBit(DirectGpuPass::SolarVisibility);
                        timer.directPassMask|=DirectGpuPassBit(DirectGpuPass::OpaqueTail)|
                            DirectGpuPassBit(DirectGpuPass::Opaque);
                        if(!tileBatchDispatch.empty())timer.directPassMask|=DirectGpuPassBit(DirectGpuPass::OpaqueResident);
                        if(reviewSun){
                            if(shadowWork)timer.directPassMask|=DirectGpuPassBit(DirectGpuPass::ReviewShadows);
                            if((passPlan.depthHierarchy&&!hybridDepth)||passPlan.clusteredLights)
                                timer.computePassMask|=DirectGpuPassBit(DirectGpuPass::ReviewVisibility);
                        }
                        if(f.transparentCount)timer.directPassMask|=DirectGpuPassBit(DirectGpuPass::Transparent);
                        if(MsaaSamples>1)timer.directPassMask|=DirectGpuPassBit(DirectGpuPass::ResolveColor);
                        if(temporalReflections)timer.directPassMask|=DirectGpuPassBit(DirectGpuPass::ReflectionPost);
                        if(mergeReflections)timer.directPassMask|=DirectGpuPassBit(DirectGpuPass::ReflectionComposite);
                    }
                }
                if(smokeTiming&&smokeActive){
                    timer.directPassMask|=DirectGpuPassBit(DirectGpuPass::Present)|
                        DirectGpuPassBit(DirectGpuPass::Opaque)|DirectGpuPassBit(DirectGpuPass::OpaqueTail);
                    if(!tileBatchDispatch.empty())timer.directPassMask|=DirectGpuPassBit(DirectGpuPass::OpaqueResident);
                    if(!smokeIndex.compact)timer.directPassMask|=DirectGpuPassBit(DirectGpuPass::SmokeVisibility);
                }
                if(basaltTiming){
                    timer.directPassMask|=DirectGpuPassBit(DirectGpuPass::Present);
                    if(cutStageNode!=UINT32_MAX)timer.directPassMask|=DirectGpuPassBit(DirectGpuPass::CutLocal);
                    if(lampSnapshotReadNode!=UINT32_MAX)timer.directPassMask|=DirectGpuPassBit(DirectGpuPass::CutSnapshot);
                    if(drawDebris)timer.directPassMask|=DirectGpuPassBit(DirectGpuPass::DebrisUpdate)|DirectGpuPassBit(DirectGpuPass::DebrisDraw);
                    if(solarSamplesActive)timer.directPassMask|=DirectGpuPassBit(DirectGpuPass::SolarVisibility);
                    if(coreSceneWork){
                        timer.directPassMask|=DirectGpuPassBit(DirectGpuPass::Opaque)|DirectGpuPassBit(DirectGpuPass::OpaqueTail);
                        if(f.cpuCount&&drawCutBlocks)timer.directPassMask|=DirectGpuPassBit(DirectGpuPass::DepthCut);
                    }
                }
                if((depthDiagnosticEnabled||(reviewSun&&scenePassTiming))&&coreSceneWork&&f.cpuCount){
                    timer.directPassMask|=DirectGpuPassBit(DirectGpuPass::CpuDepth)|
                        DirectGpuPassBit(DirectGpuPass::DepthRemaining);
                    if(splitDepth)timer.directPassMask|=DirectGpuPassBit(DirectGpuPass::DepthOccluders);
                    if(rasterActive)timer.directPassMask|=DirectGpuPassBit(DirectGpuPass::RasterCull)|DirectGpuPassBit(DirectGpuPass::RasterTotal);
                    if(drawCutBlocks)timer.directPassMask|=DirectGpuPassBit(DirectGpuPass::DepthCut);
                }
                for(uint32_t q=0;q<GraphQueueCount;++q)if(counts[q]){
                    timer.queries[q]=timerQueues[q].queries.Get();
                    timer.readbacks[q]=timerQueues[q].readback.Get();
                }
            }
        }
        if(startupTrace){
            for(const auto& batch:frameGraph.executionBatches){
                char line[512];
                std::snprintf(line,sizeof(line),"gpu_startup_batch render=%llu queue=%u signal=%llu passes=%zu first=%.100s last=%.100s\r\n",
                    static_cast<unsigned long long>(frameNumber),unsigned(batch.queue),
                    static_cast<unsigned long long>(batch.signalValue),batch.nodes.size(),
                    batch.nodes.empty()?"?":frameGraph.Node(batch.nodes.front()).name.c_str(),
                    batch.nodes.empty()?"?":frameGraph.Node(batch.nodes.back()).name.c_str());
                DiagnosticLine(line);
            }
        }
        startupFences("before_submit");
        const auto graphTraceStart=traceClock();
        frameGraph.Execute(*jobs,batchCommands,canSubmit,progress,recordTiming?&timer:nullptr);
        if(!officeVgaPending.empty()){officeVgaLast=std::move(officeVgaPending);officeVgaPending.clear();}
        forestStatus.traceGraphMs=traceMs(graphTraceStart);
        startupFences("after_submit");
        if(depthSampleNode!=UINT32_MAX){
            f.depthSampleFrame=xr.input.frameId;
            f.depthSampleDirect=rasterActive;
            f.depthSampleFence=frameGraph.Signal(depthSampleNode);
        }
        if(opticalReadbackNode!=UINT32_MAX){
            f.opticalSampleFrame=xr.input.frameId;
            f.opticalSampleFence=frameGraph.Signal(opticalReadbackNode);
        }
        if(materials)dirtySurfaces.clear();
        if(previousPool){
            passGraph.Forget(previousPool.Get());
            ReleaseDescriptor(previousPoolSRV);
            ReleaseDescriptor(previousPoolUAV);
            f.retiredCutResources.push_back(std::move(previousPool));
            cutCacheNeedsGrowth=false;
        }
        if(previousScratch){
            passGraph.Forget(previousScratch.Get());
            ReleaseDescriptor(previousScratchSRV);
            ReleaseDescriptor(previousScratchUAV);
            f.retiredCutResources.push_back(std::move(previousScratch));
            cutScratchNeedsGrowth=false;
        }
        if(lampRetirementNode!=UINT32_MAX)cutLampRetirementPending=false;
        if(cutDustOnly&&!cutLampRetired&&cutDispatch.laserCut&&cutStageNode!=UINT32_MAX){
            cutLampStrokeOpen=true;++cutLampStrokeRevision;
        }
        if(lampSnapshotReadNode!=UINT32_MAX){
            cutLampSnapshotSubmittedRevision=cutLampStrokeRevision;
            cutLampSnapshotFence=frameGraph.Signal(lampSnapshotReadNode);
            cutLampSnapshotPending=false;
            char line[192];std::snprintf(line,sizeof(line),"basalt_gpu_snapshot_schedule revision=%llu fence=%llu\r\n",static_cast<unsigned long long>(cutLampSnapshotSubmittedRevision),static_cast<unsigned long long>(cutLampSnapshotFence));DiagnosticLine(line);
        }
        if(samplePendingImpacts&&cutStageNode!=UINT32_MAX){
            f.cutImpactReadbackFence=frameGraph.Signal(cutStageNode);
            f.cutImpactReadbackEpoch=cutFlightEpoch[renderSphere];
            f.cutImpactReadbackOwner=renderSphere;
        }
        if(buildingImpactReadNode!=UINT32_MAX){
            auto& cf=cutFrames[frameSlot];
            cf.buildingFence=frameGraph.Signal(buildingImpactReadNode);
            cf.buildingFrame=frameNumber;
            cf.buildingGeometryRevision=buildingRevision;
            cf.buildingStepped=stepProjectiles;
        }
        if(cutCacheMask){
            f.cutCacheReadbackMask=cutCacheMask;
            f.cutCacheReadbackCapacity=cutCachePoolCapacity;
            f.cutScratchReadbackCapacity=cutCapacity;
            f.cutCacheReadbackFence=frameGraph.Signal(cutStageNode);
        }
        if(cutTraceMask){
            f.cutDiagnosticPoolCapacity=cutCachePoolCapacity;
            f.cutDiagnosticScratchCapacity=cutCapacity;
            f.cutDiagnosticMask=cutTraceMask;
            f.cutDiagnosticFrame=xr.input.frameId;
            f.cutDiagnosticFence=frameGraph.Signal(cutStageNode);
        }
        cutBrushBound+=cutBrushAttempts;
        if(cutBrushReadNode!=UINT32_MAX){
            cutBrushSampleBound=cutBrushBound;
            cutBrushSampleFence=frameGraph.Signal(cutBrushReadNode);
        }
        if(previousBrushes){
            passGraph.Forget(previousBrushes.Get());
            passGraph.Forget(previousCandidates.Get());
            ReleaseDescriptor(previousBrushUAV);
            ReleaseDescriptor(previousCandidatesUAV);
            f.retiredCutResources.push_back(std::move(previousBrushes));
            f.retiredCutResources.push_back(std::move(previousCandidates));
        }
        if(resetDebris)debris.needsReset=false;
        if(drawMembrane){
            membrane.resetHistory=false;
            membrane.lastTime=f.simulationTime;
            membrane.patternTime=patternTime;
            membrane.waveTime=waveTime;
        }
if(coreSceneWork)for(uint32_t dynamicIndex:f.deformationWork.Active())f.dynamicGeometryRevision[dynamicIndex]=f.pendingDynamicRevision[dynamicIndex];if(passPlan.rayQueries)for(uint32_t dynamicIndex:f.blasWork.Active())f.dynamicBlasRevision[dynamicIndex]=f.pendingDynamicRevision[dynamicIndex];f.queueFences=frameGraph.LastFences();f.fenceValue=frameGraph.Signal(presentNode);if(!f.fenceValue)Fail("Frame graph present pass missing fence");


        if(coreSceneWork&&bvhSortNeeded){
            f.lightBvhSorted=true;
            f.lightBvhPendingSort=false;
            f.lightBvhSortedCount=f.lightCount;
            f.lightBvhSortSnapshot=f.lightData;
            f.lightBvhLastSortFrame=frameNumber;
        }

        // Publish only after graph submission, and never across an unowned path.
        if(useLightBvh&&f.lightBvhRefitEligible){
            if(!f.lightBvhRefitReused)f.lightBvhRefitSnapshot=f.lightData;
        }else f.lightBvhRefitSnapshot.clear();

        if(copyStatic)sceneCache.Commit(frameSlot);

        if(passPlan.rayQueries&&(!rayDirty||passPlan.rayWork))rayScene.Commit(frameSlot);
        if(coreSceneWork)for(const auto& transfer:f.tileTransfers){
            if(tileCatalog)
                tileCatalog->CommitTileChanges(transfer.key,transfer.topologyGeneration,transfer.updates);
        }
        if(coreSceneWork&&tileCatalog){
            if(passPlan.rayWork)
                for(const auto& ack:rayTileAcks)
                    tileCatalog->CommitRayTileChanges(frameSlot,ack.key,
                        ack.topologyGeneration,ack.updates);
        }
        if(passPlan.rayWork){
            f.ptlasBase=c.traceBase;
            f.lastTlasCount=f.rayInstanceCount;
            f.tlasBuilt=true;
            f.forestRayReset=false;
            f.forestRayProofPending=sampleForestRay;
        }
        if(passPlan.rayQueries&&f.tlasBuilt&&(!rayDirty||passPlan.rayWork)){
            if(f.rayMapCommitPending&&(!f.rayMapBuild||passPlan.rayMapWork)){
                f.committedRayMapSegments=f.rayMapSegments;
                f.dirtyRayMapSegments.clear();
                f.rayBindingDirty.clear();
                f.rayMapCommitPending=false;
                f.rayMapBuild=false;
            }
            if(f.forestTlas!=f.forestRaster)f.forestPreviousTlas=std::move(f.forestTlas);
            f.forestTlas=f.forestRaster;
            f.lodRayMask=lodRayMask;
        }
        if(recordTiming){
            auto& sample=timerSamples[timer.slot];
            sample.slot=timer.slot;sample.counts=timer.counts;sample.fences=f.queueFences;
            sample.cpuMs=cpuPrepareMs+float(QpcSeconds(QpcCounter()-cpuRenderStart)*1000.0);
            sample.renderFrame=frameNumber+1u;
            sample.path=timingPath;
            sample.diagnosticFrame=(dlssDiagnosticEnabled||sphereBaselineTiming||depthDiagnosticEnabled||EmptyCostEnabled())?xr.input.frameId:0;
            sample.dlssBatch=dlssBatch;
            sample.directPassMask=timer.directPassMask;sample.computePassMask=timer.computePassMask;
            sample.smokeTiming=smokeTiming&&smokeActive;
            if(sample.smokeTiming){
                sample.smokeDistance=std::sqrt(smokeIndex.observers[0].p.origin.squared());
                sample.smokeIndexMs=smokeIndexMs;
                sample.smokeJobs=smokeIndex.jobs;sample.smokeSolarJobs=smokeIndex.solarJobs;
                sample.smokeReused=smokeIndex.reused;sample.smokeBuilt=smokeIndex.built;
                sample.smokeBytes=unsigned(smokeIndex.words.size()*4+smokeIndex.particles*sizeof(Smoke::Kernel));
                sample.smokeCellShift=smokeIndex.compact;
            }
            sample.basaltTiming=basaltTiming;
            sample.basaltPhase=(xr.laserHeld?1u:0u)|(cutWorkSubmitted?2u:0u)|(cutLampRetired?4u:0u)|(solarSamplesActive?8u:0u);
            sample.dlssScale=useDlss?float(renderWidth)/float(width):0.f;
            sample.dlssCpuMs=dlssCpuMs;
            if(dlssDiagnosticEnabled||RtxTimelineEnabled()){
                std::array<uint32_t,GraphQueueCount> ordinal{};
                for(const auto& batch:frameGraph.executionBatches){
                    const auto queue=QI(batch.queue);
                    const auto batchOrdinal=ordinal[queue]++;
                    if(batchOrdinal>=GpuBatchTimer::MaxBatches)continue;
                    auto& name=sample.batchNames[queue][batchOrdinal];
                    const auto& first=frameGraph.Node(batch.nodes.front()).name;
                    const auto& last=frameGraph.Node(batch.nodes.back()).name;
                    if(batch.nodes.size()==1u)std::snprintf(name.data(),name.size(),"%s",first.c_str());
                    else std::snprintf(name.data(),name.size(),"%s..%s",first.c_str(),last.c_str());
                }
            }
            sample.pending=true;
        }
        if(stepProjectiles){
            ++cutStepSerial;
            flightRemaining=std::max(0.f,flightRemaining-cutDt);
            if(cutDispatch.projectileCut){
                cutDrainPending[renderSphere]=true;
                ++cutFlightEpoch[renderSphere];
            }
        }
        if(refreshVrs){
            vrsFov=xr.fov;
            vrsWidth=renderWidth;
            vrsHeight=renderHeight;
            vrsImageReady=true;
        }
        const bool requestedDlss=dlss.requested>0.f;
        if(useDlss&&!dlssPresented)dlssEvaluationFailed=true;
        const auto dlssStatus=dlssPresented?DlssRenderStatus::Active:
            dlssEvaluationFailed?DlssRenderStatus::EvaluationFailed:
            !dlss.available?DlssRenderStatus::Unavailable:
            MsaaSamples>1u?DlssRenderStatus::MsaaBlocked:
            !dlssUsable?DlssRenderStatus::SceneBlocked:
            requestedDlss&&!dlss.initialized?DlssRenderStatus::Unavailable:DlssRenderStatus::Disabled;
        const auto appliedAa=MsaaSamples>1u?SceneAntialiasing::Msaa4:
            useFxaa?SceneAntialiasing(aaMode):SceneAntialiasing::Native;
        renderingState={xr.input.frameId,renderWidth,renderHeight,width,height,
            {reflectionMode,appliedAa,shadingRateImage?PeripheralShading::Auto:PeripheralShading::FullRate,solarVisibilityMode,serActive,microModes},
            dlssStatus,dlssUsable&&(!useDlss||dlssPresented),msaa4Supported,msaa4AllocationFailed};
        if(!allowDxr||!passPlan.rayQueries||!f.rayInstanceCount)for(auto& mode:renderingState.applied.microModes)if(mode==2u)mode=1u;
        renderingState.opticalCacheBytes=solarSamplesActive?uint32_t(uint64_t(width)*height*viewCount*40u+uint64_t(SolarSpatialSlots)*4u+solarTileWork->GetDesc().Width):0u;
        renderingState.solarHistoryRejectMask=solarHistoryRejectMask;
        renderingState.solarDisplayGap=displayGap;
        renderingState.solarPrepassActive=solarSamplesActive;
        renderingState.solarRayGenActive=solarRayGenActive;
        renderingState.serSupported=serHardware&&bool(solarRayGenState);
        solarHistoryValid=solarSamplesActive;
        if(solarSamplesActive){
            solarLastFrame=frameNumber;solarLastWidth=renderWidth;solarLastHeight=renderHeight;
            for(uint32_t view=0;view<xr.viewCount;++view){
                solarLastVP[view]=c.vp[view];solarLastInverseVP[view]=c.inverseVP[view];
            }
        }
        renderingState.dxrEnabled=allowDxr;
        renderingState.dxrQueries=passPlan.rayQueries;
        renderingState.dxrTlasWork=passPlan.rayWork;
        renderingState.dxrDynamicBlasWork=passPlan.rayQueries&&!f.blasWork.Empty();
        renderingState.dxrForestBuildPending=forestSelection.requested||forestBuild.requested||bool(forestPending);
        renderingState.dxrRaySlots=f.rayInstanceCount;
        renderingState.dxrProbeDispatches=roomProbe.dispatchCount;
        renderingState.ptlasActive=passPlan.rayQueries&&f.tlasPartitioned;
        renderingState.ptlasCapacity=renderingState.ptlasActive?f.ptlasCapacity:0u;
        renderingState.ptlasWrites=ptlasWriteCount;
        renderingState.ptlasAddressUpdates=ptlasUpdateCount;
        dlss.historyReady=dlssPresented;
        if(useDlss){
            dlss.lastUseFence=f.fenceValue;
            if(dlssPresented){
                dlss.lastRenderSize={renderWidth,renderHeight};
                for(uint32_t eye=0;eye<dlss.eyes.size();++eye)dlss.previousVP[eye]=xr.vp[eye];
            }else{
                dlss.requested=0.f;
                dlss.available=false;
            }
        }
        cutShadowsPending=cutStageNode!=UINT32_MAX;
        cutWorkSubmitted|=cutShadowsPending;
        lastCutShadowSlots=cutShadowSlots;
        residency.Submitted(SubmittedFences());releasePublications(false);managedMemory.EndFrame(SubmittedFences());
        if(coreSceneWork)for(uint32_t slot=0;slot<ShadowSlots;slot++)if(f.shadowDirty&(1u<<slot))shadowCache[slot]={f.shadowIDs[slot],f.shadowKeys[slot],true};frameNumber++;historyReady=temporalReflections&&(!useDlss||dlssPresented);endDomains();active=nullptr;outputFrame.submitted=true;
        outputFrame.presentationFence=f.fenceValue;
        outputFrame.sphereRepresentation=xr.sphereRepresentation;
        outputFrame.visibleSpheres={};
        outputFrame.sceneRaster=coreSceneWork;
        outputFrame.sphereInView=visibleSphere;
        forestStatus.traceSceneInstances=f.instanceCount;
        forestStatus.traceResidentBuckets=uint32_t(residentBuckets.size());
        forestStatus.traceShadowSlots=uint32_t(std::popcount(uint32_t(shadowWork)));
        outputFrame.cameraTiles=uint32_t(tileBatchDispatch.size());
        outputFrame.cameraInstances=0;
        for(const auto& range:residentBatches.cameraRanges)outputFrame.cameraInstances+=range.count;
        outputFrame.forestPages=f.forestRaster?f.forestRaster->pages:0u;
        outputFrame.forestClusters=f.forestRaster?f.forestRaster->clusters:0u;
        outputFrame.forestTriangles=f.forestRaster?f.forestRaster->triangles:0u;
        outputFrame.forestGeometryBytes=f.forestRaster?f.forestRaster->bytes:0u;
        outputFrame.forestRayPages=passPlan.rayQueries&&f.forestRaster&&f.forestTlas==f.forestRaster?
            f.forestRaster->pages:0u;
        outputFrame.forestRayBackend=outputFrame.forestRayPages?f.forestRaster->backend:Mg2RayBackend::Standard;
        outputFrame.forestRayRouteSample=forestRayRouteSample;
        outputFrame.forestRequestFailed=forestRequestFailed;
        outputFrame.forestDrawSampleFrame=forestDrawFrame;
        outputFrame.forestDrawClusters=forestDrawClusters;
        if(prismSceneMask){
            std::copy_n(residentSample.begin()+1,6,outputFrame.prismResidentSample.begin());
            outputFrame.prismResidentRuns=uint32_t(residentBuckets.size());
            outputFrame.prismResidentInstances=0;
            outputFrame.prismResidentOrderedBuckets=0;
            outputFrame.prismResidentPsoSets=residentPsoSets;
            outputFrame.prismResidentIndirectCalls=residentIndirectCalls;
            outputFrame.prismResidentCompactionDispatches=residentCompactionDispatches;
            outputFrame.prismResidentCpuRejected=residentBatches.residentCpuRejected;
            outputFrame.prismResidentOrderBoundaries=residentBatches.residentOrderBoundaries;
            outputFrame.prismResidentCacheHits=residentCacheHits;
            outputFrame.prismResidentCacheMisses=residentCacheMisses;
            outputFrame.prismResidentRecordMs=residentRecordMs;
            for(const auto& bucket:residentBuckets){
                outputFrame.prismResidentInstances+=bucket.count;
                outputFrame.prismResidentOrderedBuckets+=bucket.ordered?1u:0u;
            }
            outputFrame.prismResidentRunCapacity=residentBatches.forestCounter;
            outputFrame.prismTransparentDraws=f.transparentCount;
        }
        if(sampleForest)f.forestDrawFrame=xr.input.frameId;
        if(xr.targetOrigin.w<=0.f){
        const int64_t hudNow=QpcCounter();
        if(!hudStart)hudStart=hudNow;
        else{
            ++hudFrames;
            if(hudNow-hudStart>=QpcFrequency()){
            forestStatus.traceHudTick=true;
                hudFps=float(double(hudFrames)*double(QpcFrequency())/double(hudNow-hudStart));
                hudFrames=0;hudStart=hudNow;
            }
        }
        }
    }


}
