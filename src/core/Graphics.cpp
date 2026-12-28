#include "GraphicsInternal.h"
#include <utility>
#include <algorithm>
#include <cstdio>
#include <atomic>
namespace OASIS {
void DiagnosticLine(const char*) noexcept;
void DumpRemovedDevice(ID3D12Device* device) noexcept {
    if(!device)return;
    const HRESULT reason=device->GetDeviceRemovedReason();
    if(SUCCEEDED(reason))return;
    static std::atomic<bool> reported{};
    if(reported.exchange(true))return;
    char line[1024];
    std::snprintf(line,sizeof(line),"dred_begin reason=0x%08lx\r\n",static_cast<unsigned long>(reason));
    DiagnosticLine(line);
    ComPtr<ID3D12DeviceRemovedExtendedData> dred;
    if(FAILED(device->QueryInterface(IID_PPV_ARGS(&dred)))){
        DiagnosticLine("dred_unavailable\r\n");return;
    }
    D3D12_DRED_AUTO_BREADCRUMBS_OUTPUT crumbs{};
    if(SUCCEEDED(dred->GetAutoBreadcrumbsOutput(&crumbs))){
        unsigned nodes=0;
        for(auto* n=crumbs.pHeadAutoBreadcrumbNode;n&&nodes<256;n=n->pNext,++nodes){
            const UINT done=n->pLastBreadcrumbValue?*n->pLastBreadcrumbValue:0;
            if(n->pLastBreadcrumbValue&&done>=n->BreadcrumbCount)continue;
            std::snprintf(line,sizeof(line),
                "dred_list queue=%.120s list=%.220s completed=%u total=%u has_counter=%u\r\n",
                n->pCommandQueueDebugNameA?n->pCommandQueueDebugNameA:"?",
                n->pCommandListDebugNameA?n->pCommandListDebugNameA:"?",
                done,n->BreadcrumbCount,unsigned(n->pLastBreadcrumbValue!=nullptr));
            DiagnosticLine(line);
            if(n->pCommandHistory){
                const UINT pivot=std::min(done,n->BreadcrumbCount);
                const UINT first=pivot>6?pivot-6:0;
                const UINT last=std::min(n->BreadcrumbCount,pivot+6);
                for(UINT i=first;i<last;++i){
                    std::snprintf(line,sizeof(line),"dred_op index=%u operation=%u completed=%u\r\n",
                        i,unsigned(n->pCommandHistory[i]),unsigned(i<done));
                    DiagnosticLine(line);
                }
            }
        }
        std::snprintf(line,sizeof(line),"dred_nodes_examined=%u\r\n",nodes);DiagnosticLine(line);
    }else DiagnosticLine("dred_breadcrumbs_unavailable\r\n");
    D3D12_DRED_PAGE_FAULT_OUTPUT fault{};
    if(SUCCEEDED(dred->GetPageFaultAllocationOutput(&fault))){
        std::snprintf(line,sizeof(line),"dred_page_fault_va=0x%llx\r\n",
            static_cast<unsigned long long>(fault.PageFaultVA));DiagnosticLine(line);
        auto allocations=[&](const D3D12_DRED_ALLOCATION_NODE* node,const char* kind){
            for(unsigned i=0;node&&i<32;++i,node=node->pNext){
                std::snprintf(line,sizeof(line),"dred_allocation kind=%s type=%u name=%.240s\r\n",
                    kind,unsigned(node->AllocationType),node->ObjectNameA?node->ObjectNameA:"?");
                DiagnosticLine(line);
            }
        };
        allocations(fault.pHeadExistingAllocationNode,"existing");
        allocations(fault.pHeadRecentFreedAllocationNode,"freed");
    }else DiagnosticLine("dred_page_fault_unavailable\r\n");
    DiagnosticLine("dred_end\r\n");
}
namespace graphics_internal {
thread_local TextureDependencies textureDependencies;
}

bool Graphics::SetSpectator(HWND window,unsigned mode){return impl_->SetSpectator(window,mode);}
void Graphics::PresentSpectator(bool submitted){impl_->PresentSpectator(submitted);}
void Graphics::RequestCapture(const std::wstring& path){impl_->RequestCapture(path);}
void Graphics::UpdateDlss(int direction){impl_->UpdateDlss(direction);}
bool Graphics::PrepareDlss(DlssPreset preset){return impl_->PrepareDlss(preset);}
bool Graphics::SetDlssScale(float scale){return impl_->SetDlssScale(scale);}
DlssScaleControl Graphics::GetDlssScaleControl()const{
    const auto& dlss=impl_->dlss;
    return {dlss.requested>0.f?dlss.requested:1.f,dlss.minScale,dlss.maxScale,
            dlss.available&&impl_->MsaaSamples==1u};
}
void Graphics::SetDlssDiagnostic(bool enabled){
    if(enabled&&!impl_->dlssDiagnosticEnabled)impl_->dlssDiagnostic={};
    impl_->dlssDiagnosticEnabled=enabled;
}
std::vector<BuildingImpact> Graphics::DrainBuildingImpacts(){
    std::vector<BuildingImpact> impacts;
    const auto done=impl_->direct.fence->GetCompletedValue();
    if(done==UINT64_MAX)return impacts;
    std::array<Impl::CutFrame*,GpuSceneCache::FrameSlots> ready{};
    size_t count=0;
    for(auto& frame:impl_->cutFrames)
        if(frame.buildingFence&&done>=frame.buildingFence)ready[count++]=&frame;
    std::sort(ready.begin(),ready.begin()+count,[](const auto* a,const auto* b){return a->buildingFrame<b->buildingFrame;});
    for(size_t i=0;i<count;++i){
        auto& frame=*ready[i];
        const D3D12_RANGE read{0,(Impl::CutProjectileCapacity+1u)*sizeof(BuildingImpact)};
        const D3D12_RANGE written{0,0};
        void* memory=nullptr;
        if(FAILED(frame.buildingReadback->Map(0,&read,&memory)))break;
        const auto first=impacts.size();
        const auto* hit=static_cast<const BuildingImpact*>(memory);
        const uint32_t firstSlot=frame.buildingStepped?0u:Impl::CutProjectileCapacity;
        for(uint32_t n=firstSlot;n<=Impl::CutProjectileCapacity;++n)if(hit[n].projectile){
            auto& impact=impacts.emplace_back(hit[n]);
            impact.geometryRevision=frame.buildingGeometryRevision;
        }
        frame.buildingReadback->Unmap(0,&written);
        std::sort(impacts.begin()+first,impacts.end(),[](const BuildingImpact& a,const BuildingImpact& b){
            if(a.hitTime!=b.hitTime)return a.hitTime<b.hitTime;
            return a.projectile<b.projectile;
        });
        frame.buildingFence=0;
    }
    return impacts;
}
void Graphics::SetBuildingRevision(uint64_t revision,std::span<const SceneLight> lights){
    const auto previous=std::exchange(impl_->buildingRevision,revision);
    if(previous==revision){
        // Update blinking light power without rebuilding geometry
        // or allocating per-frame light arrays.
        if(impl_->buildingLights.size()!=lights.size()||
           !std::equal(impl_->buildingLights.begin(),impl_->buildingLights.end(),
              lights.begin(),[](const SceneLight& a,const SceneLight& b){
                  return a.power==b.power&&a.flags==b.flags;
              }))
            impl_->buildingLights.assign(lights.begin(),lights.end());
        return;
    }
    impl_->buildingLights.assign(lights.begin(),lights.end());
}
void Graphics::EnableSpherePair(const AtmosphereSettings& companion,uint32_t count){
    if(count<SpectaclePairCount||count>SpectacleSphereCount)Fail("Spectacle sphere count");
    impl_->companion=companion;
    impl_->sphereCount=count;
}
void Graphics::SetDiagnosticRayTracing(bool enabled){
    // Benchmark-only: hold the first fully published MG2 selection for
    // both phases. Do not replace it with the ordinary source meshes.
    impl_->diagnosticFreezeMg2=true;
    if(impl_->diagnosticDxrEnabled==enabled)return;
    impl_->diagnosticDxrEnabled=enabled;
    impl_->historyReady=false;
    impl_->roomProbeSlots.clear();impl_->roomProbeCredits=0.;impl_->roomProbeLastSchedule=-1.;
    for(uint32_t i=0;i<impl_->frames.size();++i){
        impl_->frames[i].tlasBuilt=false;
        impl_->rayScene.InvalidateFrame(i);
    }
}
void Graphics::EnableDepthDiagnostics(){impl_->depthDiagnosticEnabled=true;}
Graphics::DepthMode Graphics::RequestedDepthMode()const{
    return impl_->depthBaselineRequested?DepthMode::Baseline:impl_->depthHybridRequested?DepthMode::Hybrid:DepthMode::Selective;
}
Graphics::DepthMode Graphics::ActiveDepthMode()const{
    return impl_->depthHybridActive?DepthMode::Hybrid:impl_->depthSplitActive?DepthMode::Selective:DepthMode::Baseline;
}
void Graphics::SetGpuTimestampTiming(bool enabled){impl_->gpuTimestampTiming=enabled;}
void Graphics::EnableSphereBaselineTiming(bool scenePasses){
    impl_->sphereBaselineTiming=true;
    impl_->scenePassTiming=scenePasses;
}
size_t Graphics::ReadSphereGpuTimings(std::array<SphereGpuTimings,12>& output){
    impl_->CollectGpuTimings();
    const auto count=impl_->sphereGpuTimingCount;
    std::copy_n(impl_->sphereGpuTimings.begin(),count,output.begin());
    impl_->sphereGpuTimingCount=0;
    return count;
}
DlssDiagnosticState Graphics::GetDlssDiagnostic()const{
    auto result=impl_->dlssDiagnostic;
    result.requestedScale=impl_->dlss.requested;
    result.initialized=impl_->dlss.initialized;
    result.reconstructed=impl_->dlss.historyReady;
    const auto fence=impl_->dlss.lastUseFence;
    result.fencePending=fence&&impl_->direct.fence->GetCompletedValue()<fence;
    return result;
}
void Graphics::SetDeveloperMode(bool enabled){impl_->developerMode=enabled;}
void Graphics::SetForestSpomTargets(const std::array<uint32_t,2>& ids){
    auto& s=*impl_;
    if(s.atmosphere.barkSpom<=.5f){
        if(s.forestSpomTick){s.forestSpomHero={};s.forestSpomBlend={};s.forestSpomTick=0;}
        return;
    }
    const uint64_t now=GetTickCount64();
    const float dt=s.forestSpomTick?std::min(.10f,float(now-s.forestSpomTick)*.001f):0.f;
    s.forestSpomTick=now;
    // Retain the old target while its visual weight fades. Two hands may
    // hold different trees; neither is displaced by the other hand.
    const auto wanted=[&](uint32_t id){return id&&(ids[0]==id||ids[1]==id);};
    for(unsigned i=0;i<4u;++i){
        if(!s.forestSpomHero[i])continue;
        auto& w=s.forestSpomBlend[i];
        w=std::clamp(w+(wanted(s.forestSpomHero[i])?dt/.30f:-dt/.45f),0.f,1.f);
        if(w<=0.f&&!wanted(s.forestSpomHero[i]))s.forestSpomHero[i]=0;
    }
    for(const auto id:ids){
        if(!id||std::find(s.forestSpomHero.begin(),s.forestSpomHero.end(),id)!=s.forestSpomHero.end())continue;
        unsigned slot=4u;
        for(unsigned i=0;i<4u;++i)if(!s.forestSpomHero[i]){slot=i;break;}
        if(slot==4u)for(unsigned i=0;i<4u;++i)
            if(!wanted(s.forestSpomHero[i])&&(slot==4u||s.forestSpomBlend[i]<s.forestSpomBlend[slot]))slot=i;
        if(slot<4u){s.forestSpomHero[slot]=id;s.forestSpomBlend[slot]=0.f;}
    }
}
void Graphics::SetAtmosphere(const AtmosphereSettings& settings){
    const float values[]{settings.center.x,settings.center.y,settings.center.z,settings.radius,settings.color.x,settings.color.y,settings.color.z,settings.density,settings.emissionReferencePower};
    for(float value:values)if(!std::isfinite(value))Fail("Invalid atmosphere setting");
    if(settings.radius<0||settings.density<0||settings.emissionReferencePower<0)Fail("Invalid atmosphere setting");
    for(float value:{settings.forestFog,settings.forestDew,settings.forestInsects})
        if(!std::isfinite(value)||std::abs(value)>1.f)Fail("Invalid forest atmosphere setting");
    if(!std::isfinite(settings.mossReliefMm)||settings.mossReliefMm<0.f||settings.mossReliefMm>8.f)Fail("Invalid moss relief");
    for(float value:{settings.forestFogTone,settings.forestFogContrast,settings.forestBarkSpecular,settings.barkSpom})
        if(!std::isfinite(value)||value<0.f||value>1.f)Fail("Invalid forest appearance");
    for(float rate:{settings.dryCycle,settings.faunaCycle,settings.floraCycle,settings.seasonCycle})
        if(!std::isfinite(rate)||rate<0.f||rate>4.f)Fail("Invalid environmental clock rate");
    if(!std::isfinite(settings.weatherCycle)||settings.weatherCycle<0.f||settings.weatherCycle>4.f||
       !std::isfinite(settings.windVolume)||settings.windVolume<0.f||settings.windVolume>1.f||
       !std::isfinite(settings.rainVolume)||settings.rainVolume<0.f||settings.rainVolume>1.f||
       !std::isfinite(settings.audioTail)||settings.audioTail<0.f||settings.audioTail>30.f)Fail("Invalid weather audio/cycle setting");
    if(!std::isfinite(settings.skyCycle)||settings.skyCycle<0.f||settings.skyCycle>4.f||
       !std::isfinite(settings.skyHour)||settings.skyHour<0.f||settings.skyHour>24.f||
       !std::isfinite(settings.skyMode)||settings.skyMode<0.f||settings.skyMode>4.f)Fail("Invalid sky setting");
    if(!std::isfinite(settings.organicCrystals)||settings.organicCrystals<0.f||settings.organicCrystals>1.f||
       !std::isfinite(settings.organicFog)||settings.organicFog<0.f||settings.organicFog>4.f)Fail("Invalid organic optics");
    const auto valid=[](float v,float lo,float hi){return std::isfinite(v)&&v>=lo&&v<=hi;};
    if(!valid(settings.organicFilmOpacity,0.f,PortalFilmLimits::OpacityMax)||
       !valid(settings.organicFilmRefraction,0.f,PortalFilmLimits::RefractionMax)||
       !valid(settings.organicFilmPattern,0.f,PortalFilmLimits::PatternMax)||
       !valid(settings.organicRippleStrength,0.f,PortalFilmLimits::StrengthMax)||
       !valid(settings.organicRippleDuration,PortalFilmLimits::DurationMin,PortalFilmLimits::DurationMax)||
       !valid(settings.organicFilmTintR,0.f,1.f)||!valid(settings.organicFilmTintG,0.f,1.f)||
       !valid(settings.organicFilmTintB,0.f,1.f))Fail("Invalid portal film setting");
    const auto& film=settings.film;
    const float filmValues[]{film.patternSpeed,film.opacity,film.deformation,film.glitter,
        film.glitterWidth,film.waveStrength,film.waveSpeed,film.waveDuration};
    for(float value:filmValues)if(!std::isfinite(value)||value<0.f)Fail("Invalid membrane setting");
    if(film.waveDuration<=0.f)Fail("Invalid membrane wave duration");
    if(!valid(settings.mg2PixelError,1.1f,2.f))Fail("Invalid MG2 pixel error");
    const auto& current=impl_->atmosphere;
    if(settings.membrane!=current.membrane||settings.radius!=current.radius||
       settings.center.x!=current.center.x||settings.center.y!=current.center.y||
       settings.center.z!=current.center.z)
        impl_->sphereMembranes[0].resetHistory=true;
    impl_->atmosphere=settings;
}
void Graphics::InitializeDesktop(){impl_->InitializeDesktop();}
void Graphics::EnableOrganicTube(){impl_->organicTubeEnabled=true;}
void Graphics::ConfigureOutput(const OutputSurface& surface,const SceneData& scene,JobSystem& jobs,RenderContributions contributions){impl_->ConfigureOutput(surface,scene,jobs,contributions);}
const char* Graphics::StartupCacheReport() const noexcept{return impl_->arb0Report;}
void Graphics::ReleaseOutput(){impl_->ReleaseOutput();}
bool Graphics::CaptureDone()const{return impl_->capture.recorded||impl_->capture.failed;}
bool Graphics::CaptureFailed()const{return impl_->capture.failed;}
bool Graphics::SaveCapture(){return impl_->SaveCapture();}
bool Graphics::CapturePending()const{
    const auto& capture=impl_->capture;
    return capture.requested||capture.recorded||capture.failed;
}
std::future<bool> Graphics::FinishCaptureAsync(){return impl_->FinishCaptureAsync();}
OrbitGpuMetrics Graphics::GetOrbitGpuMetrics()const{
    const auto& sample=impl_->orbitGpuMetrics;
    return sample.frame&&impl_->frameNumber>=sample.frame&&impl_->frameNumber-sample.frame<=120u?sample:OrbitGpuMetrics{};
}
GraphicsMetrics Graphics::GetMetrics()const{
    const auto budget=impl_->managedMemory.Budget();
    return {impl_->hudFps,budget.usage,budget.budget,impl_->width,impl_->height};
}

RenderingOptions Graphics::GetRenderingOptions()const{
    const auto aa=impl_->requestedSamples==4u?SceneAntialiasing::Msaa4:SceneAntialiasing(impl_->aaMode);
    return {impl_->reflectionMode,aa,impl_->peripheralShading,impl_->solarVisibilityMode,impl_->serRequested,impl_->microModes};
}
RenderingState Graphics::GetRenderingState()const{
    auto state=impl_->renderingState;
    state.msaa4Supported=impl_->msaa4Supported;
    state.serSupported=impl_->serHardware&&bool(impl_->solarRayGenState);
    if(!state.outputWidth){
        state.outputWidth=impl_->width;
        state.outputHeight=impl_->height;
    }
    return state;
}
void Graphics::SetPrismProfile(uint32_t profile){
    if(profile>6u)Fail("Invalid PRISM profile");
    impl_->prismProfile=profile;
}
void Graphics::SetPrismSceneMask(uint32_t mask){
    if(mask>31u||(mask>7u&&(mask&16u)==0u))Fail("Invalid PRISM/LOD scene mask");
    if(impl_->prismSceneMask!=mask)impl_->historyReady=false;
    impl_->prismSceneMask=mask;
}
bool Graphics::SetRenderingOptions(const RenderingOptions& options){
    if(options.reflections>SceneReflections::Ambient||options.antialiasing>SceneAntialiasing::Msaa4||
       options.peripheral>PeripheralShading::FullRate||options.solarVisibility>SceneSolarVisibility::Low)return false;
    const bool msaa=options.antialiasing==SceneAntialiasing::Msaa4;
    if(!SetMultisampling(msaa?4u:1u))return false;
    if(!msaa){
        SetAntialiasing(uint32_t(options.antialiasing));
        impl_->msaa4AllocationFailed=false;
    }
    if(impl_->reflectionMode!=options.reflections)impl_->historyReady=false;
    impl_->reflectionMode=options.reflections;
    if(impl_->solarVisibilityMode!=options.solarVisibility||impl_->peripheralShading!=options.peripheral){
        impl_->solarHistoryValid=false;
        char line[192];
        const char* quality=options.solarVisibility==SceneSolarVisibility::Low?"LOW":
            options.solarVisibility==SceneSolarVisibility::Adaptive?"MEDIUM":
            options.solarVisibility==SceneSolarVisibility::Exact?"HIGH":"DIAGNOSTIC_NO_SHADOWS";
        std::snprintf(line,sizeof(line),"e067_shadow_quality=%s vrs_requested=%s stereo=independent\r\n",
            quality,options.peripheral==PeripheralShading::Auto?"ON":"OFF");
        DiagnosticLine(line);
    }
    impl_->peripheralShading=options.peripheral;
    impl_->solarVisibilityMode=options.solarVisibility;
    impl_->serRequested=options.shaderReordering;
    impl_->microModes=options.microModes;
    for(auto& mode:impl_->microModes)mode=std::min(mode,2u);
    return true;
}
bool Graphics::SetAntialiasing(uint32_t mode){
    if(mode>2)return false;
    impl_->aaMode=mode;return true;
}
bool Graphics::SetMultisampling(uint32_t samples){
    if((samples!=1&&samples!=4)||!impl_->device)return false;
    if(samples==4&&!impl_->SupportsMsaa4())return false;
    impl_->requestedSamples=samples;return true;
}
bool Graphics::SetSurfaceSettings(const SurfaceSettings& s){
    if(s.material>65535||(!impl_->surfaceData.empty()&&s.material>=impl_->surfaceData.size()))return false;
    const float v[]{s.color.x,s.color.y,s.color.z,s.roughness,s.normalAmplitude,s.normalFrequency,s.junctionWidth,s.junctionContrast};const float lo[]{0,0,0,.04f,0,.1f,0,0},hi[]{1,1,1,1,.3f,300,.15f,1};for(uint32_t i=0;i<8;i++)if(!std::isfinite(v[i])||v[i]<lo[i]||v[i]>hi[i])return false;
    auto& edits=impl_->surfaceEdits;
    auto it=std::find_if(edits.begin(),edits.end(),[&](const auto& edit){return edit.material==s.material;});
    if(it==edits.end())edits.push_back(s);else *it=s;
    impl_->ApplySurfaceEdits(std::span<const uint32_t>(&s.material,1));
    return true;
}
void Graphics::QueueOfficePcFrame(std::vector<std::byte> pixels){
    if(impl_->officeVga.resource&&pixels.size()==size_t(1440)*1080*4)
        impl_->officeVgaPending=std::move(pixels);
}
void Graphics::SetMaterialTuning(std::span<const MaterialTuning> tuning){
    auto& saved=impl_->materialTuning;
    if(std::equal(saved.begin(),saved.end(),tuning.begin(),tuning.end()))return;
    std::vector<uint32_t> edited;
    for(const auto& [slot,indices]:impl_->materialSurfacesBySlot){
        const auto& before=slot<saved.size()?saved[slot]:DefaultMaterialTuning;
        const auto& after=slot<tuning.size()?tuning[slot]:DefaultMaterialTuning;
        if(before==after)continue;
        edited.insert(edited.end(),indices.begin(),indices.end());
    }
    saved.assign(tuning.begin(),tuning.end());
    if(!edited.empty()){
        std::sort(edited.begin(),edited.end());
        impl_->ApplySurfaceEdits(edited);
    }
    impl_->historyReady=false;
}
Graphics::Graphics():impl_(std::make_unique<Impl>()){}Graphics::~Graphics(){if(impl_)DumpRemovedDevice(impl_->device.Get());}void Graphics::Initialize(const XrGraphicsRequirementsD3D12KHR& r){impl_->Initialize(r);}void Graphics::Configure(const XR& x,const SceneData& assets,JobSystem& jobs,RenderContributions extra){impl_->Configure(x,assets,jobs,extra);}void Graphics::ReplaceScene(const SceneData& assets,RenderContributions extra){impl_->ReplaceScene(assets,extra);}void Graphics::UnloadScene(){impl_->UnloadScene();}bool Graphics::SceneLoaded()const{return impl_->sceneLoaded;}void Graphics::RegisterDomain(std::unique_ptr<GpuDomain> domain){impl_->RegisterDomain(std::shared_ptr<GpuDomain>(std::move(domain)));}void Graphics::RegisterSharedDomain(std::shared_ptr<GpuDomain> domain){impl_->RegisterDomain(std::move(domain));}void Graphics::InitializeDomain(GpuDomain& domain){if(!impl_->domainServicesReady)Fail("GPU domain services not initialized");domain.Initialize(*impl_);}bool Graphics::UnregisterDomain(GpuWorldDomain id){return impl_->UnregisterDomain(id);}void Graphics::AttachStream(GpuStream& stream){if(stream.Domain()==GpuDomainId::Invalid||!impl_->FindDomain(stream.Domain()))Fail("GPU stream domain is not registered");impl_->streams.push_back(&stream);impl_->publications.reserve(impl_->streams.size());}void Graphics::DetachStream(GpuStream& stream){impl_->DetachStream(stream);}void Graphics::ReserveStreams(){impl_->ReserveStreams();}void Graphics::CancelReservedStreams(){impl_->CancelReservedStreams();}bool Graphics::Prepare(const FrameInput& s){
    if(!impl_->developerMode&&!impl_->dlssDiagnosticEnabled)return impl_->Prepare(s);
    const int64_t start=QpcCounter();
    const bool ready=impl_->Prepare(s);
    impl_->cpuPrepareMs=float(QpcSeconds(QpcCounter()-start)*1000.0);
    return ready;
}void Graphics::Render(XRFrame& f,const GpuProducerCoordinator& coordinator){try{impl_->Render(f,coordinator);}catch(...){DumpRemovedDevice(impl_->device.Get());throw;}}void Graphics::WaitIdle(){impl_->WaitStartup(impl_->direct);impl_->WaitStartup(impl_->compute);impl_->WaitStartup(impl_->copy);if(impl_->runtimeMeshQueue.queue)impl_->WaitStartup(impl_->runtimeMeshQueue);}
bool Graphics::SetContinentalOrientation(uint32_t id,float yaw,float pitch,float roll){
    return impl_->continentalForest&&impl_->continentalForest->SetOrientation(id,yaw,pitch,roll);
}
bool Graphics::CrushContinentalGrass(uint32_t id,std::span<const Forest::Grass::Contact> contacts){
    return impl_->continentalForest&&impl_->continentalForest->CrushGrass(id,contacts);
}
bool Graphics::CrushContinentalTuft(uint32_t id,uint16_t tuft,uint8_t direction){
    const Forest::Grass::Contact contact{tuft,direction};
    return CrushContinentalGrass(id,std::span(&contact,1));
}
void Graphics::WaitVrPresent(const XRFrame& frame){
    if(!frame.submitted)return;
    const auto target=frame.presentationFence;
    if(!target)Fail("VR present fence missing");
    auto& q=impl_->direct;
    auto done=q.fence->GetCompletedValue();
    if(done==UINT64_MAX){DumpRemovedDevice(impl_->device.Get());Fail("VR present fence invalid");}
    if(done<target){
        // No extra queue signal, no polling or fixed sleep. Present follows
        // the direct-queue forest feedback copies in Opaque.Tail.
        HANDLE event=CreateEventW(nullptr,FALSE,FALSE,nullptr);
        if(!event)Fail("VR present completion event");
        const HRESULT hr=q.fence->SetEventOnCompletion(target,event);
        if(FAILED(hr)){CloseHandle(event);Hr(hr,"VR present completion registration");}
        const DWORD wait=WaitForSingleObject(event,30000u);
        CloseHandle(event);
        done=q.fence->GetCompletedValue();
        if(done==UINT64_MAX||wait!=WAIT_OBJECT_0||done<target){
            DumpRemovedDevice(impl_->device.Get());
            Hr(impl_->device->GetDeviceRemovedReason(),"VR present device removed");
            Fail("VR present completion failed or timed out");
        }
    }
    // Vulkan consumes feedback immediately after its render fence. Do the
    // same here, even if Present had completed before entering this method.
    // Do not reclaim the frame's uploads or retired BLAS at this point.
    if(impl_->continentalForest||impl_->mobileMg2){
        for(auto& slot:impl_->frames)if(slot.fenceValue==target){
            if(impl_->continentalForest)impl_->continentalForest->CollectFeedback(slot.continentalWork);
            if(impl_->mobileMg2)impl_->mobileMg2->CollectFeedback(slot.mobileWork);
            break;
        }
    }
}
void Graphics::WaitBootstrapFrame(){
    // All submissions have already been issued. Signal every engine queue
    // before waiting, so inter-queue dependencies can continue to progress.
    QueueState* queues[]{&impl_->direct,&impl_->compute,&impl_->copy,&impl_->runtimeMeshQueue};
    UINT64 targets[4]{};
    const unsigned count=impl_->runtimeMeshQueue.queue?4u:3u;
    for(unsigned i=0;i<count;++i)targets[i]=queues[i]->Signal();
    const auto started=GetTickCount64();
    for(;;){
        const HRESULT removed=impl_->device->GetDeviceRemovedReason();
        if(FAILED(removed)){DumpRemovedDevice(impl_->device.Get());Hr(removed,"D3D12 device removed during BETA bootstrap");}
        bool complete=true;
        for(unsigned i=0;i<count;++i){
            const auto done=queues[i]->fence->GetCompletedValue();
            if(done==UINT64_MAX){DumpRemovedDevice(impl_->device.Get());Hr(impl_->device->GetDeviceRemovedReason(),"D3D12 device removed during BETA bootstrap");Fail("BETA bootstrap invalid fence");}
            complete=complete&&done>=targets[i];
        }
        if(complete)return;
        if(GetTickCount64()-started>=30000ull)Fail("BETA bootstrap GPU completion timeout");
        Sleep(1); // yield CPU while waiting for actual fence completion, not a fixed delay
    }
}
ID3D12Device* Graphics::Device()const{return impl_->device.Get();}ID3D12RootSignature* Graphics::BindlessRootSignature()const{return impl_->root.Get();}ID3D12DescriptorHeap* Graphics::BindlessResourceHeap()const{return impl_->descriptors.Get();}ID3D12DescriptorHeap* Graphics::BindlessSamplerHeap()const{return impl_->samplers.Get();}GpuResourceLease Graphics::CreateManagedBuffer(const GpuBufferDesc& d){return impl_->CreateManagedBuffer(d);}GpuResourceLease Graphics::CreateManagedTexture2D(const GpuTextureDesc& d){return impl_->CreateManagedTexture2D(d);}GpuResourceLease Graphics::CreateManagedTexture3D(const GpuTextureDesc& d){return impl_->CreateManagedTexture3D(d);}GpuResourceLease Graphics::UploadStaticBuffer(std::span<const std::byte> bytes,uint32_t stride,const wchar_t* name){return impl_->UploadStaticBuffer(bytes,stride,name);}GpuResourceLease Graphics::UploadStaticTexture2D(const GpuTextureDesc& d,std::span<const GpuSubresourceUpload> subresources){return impl_->UploadStaticTexture2D(d,subresources);}uint32_t Graphics::DescriptorIndex(GpuResourceHandle h)const{return h.Valid()?impl_->DescriptorIndex(h):Invalid;}uint32_t Graphics::DescriptorGeneration(GpuResourceHandle h)const{return h.Valid()?impl_->DescriptorGeneration(h):0;}ID3D12CommandQueue* Graphics::Queue()const{return impl_->direct.queue.Get();}
}
