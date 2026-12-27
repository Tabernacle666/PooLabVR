#include "GraphicsInternal.h"

namespace OASIS {
    void DumpRemovedDevice(ID3D12Device* device) noexcept;
    void Graphics::Impl::Bind(ID3D12GraphicsCommandList7* l,Frame& f,bool graphics){if(!f.uploadGeneration)Fail("frame upload generation missing");ID3D12DescriptorHeap* heaps[]={descriptors.Get(),samplers.Get()};l->SetDescriptorHeaps(2,heaps);auto address=f.uploadGeneration->resource->GetGPUVirtualAddress()+f.constantsOffset;if(graphics){l->SetGraphicsRootSignature(root.Get());l->SetGraphicsRootConstantBufferView(0,address);l->SetGraphicsRoot32BitConstant(1,0,4);}else{l->SetComputeRootSignature(root.Get());l->SetComputeRootConstantBufferView(0,address);}}

    const GpuInstance& Graphics::Impl::CpuInstance(const Frame& f,uint32_t index)const{uint32_t staticCount=sceneCache.StaticCount();if(index<staticCount)return sceneCache.StaticInstances()[index];index-=staticCount;if(index>=f.snapshotCount)Fail("CPU instance index");return f.objects[f.PacketIndex(index)];}

    void Graphics::Impl::BuildDynamic(ID3D12GraphicsCommandList7* list,Frame& f) {

        // Frame slots are retired on every queue before reuse. Each build has
        // its own scratch range and its own result, so no inter-build UAV wait.
        for(uint32_t dynamicIndex:f.blasWork.Active()){
            if(dynamicIndex>=dynamicMeshes.size()||dynamicIndex>=f.dynamicBLAS.size()||dynamicIndex>=f.dynamicBlasBuilt.size())Fail("dynamic work index");
            uint32_t mesh=dynamicMeshes[dynamicIndex];auto geometry=DynamicGeometry(f,mesh);D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_DESC build{};build.Inputs.Type=D3D12_RAYTRACING_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL;build.Inputs.Flags=D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_ALLOW_UPDATE|D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_PREFER_FAST_BUILD;build.Inputs.NumDescs=1;build.Inputs.DescsLayout=D3D12_ELEMENTS_LAYOUT_ARRAY;build.Inputs.pGeometryDescs=&geometry;build.DestAccelerationStructureData=f.dynamicBLAS[dynamicIndex]->GetGPUVirtualAddress();build.ScratchAccelerationStructureData=f.dynamicScratch->GetGPUVirtualAddress()+f.dynamicScratchOffsets[dynamicIndex];bool built=f.dynamicBlasBuilt[dynamicIndex]!=0;if(built){build.Inputs.Flags|=D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_PERFORM_UPDATE;build.SourceAccelerationStructureData=build.DestAccelerationStructureData;}list->BuildRaytracingAccelerationStructure(&build,0,nullptr);f.dynamicBlasBuilt[dynamicIndex]=1;
        }
        if(!f.blasWork.Empty()){
            D3D12_GLOBAL_BARRIER barrier{};
            barrier.SyncBefore=D3D12_BARRIER_SYNC_BUILD_RAYTRACING_ACCELERATION_STRUCTURE;
            barrier.SyncAfter=D3D12_BARRIER_SYNC_BUILD_RAYTRACING_ACCELERATION_STRUCTURE|D3D12_BARRIER_SYNC_ALL_SHADING;
            barrier.AccessBefore=D3D12_BARRIER_ACCESS_RAYTRACING_ACCELERATION_STRUCTURE_WRITE;
            barrier.AccessAfter=D3D12_BARRIER_ACCESS_RAYTRACING_ACCELERATION_STRUCTURE_READ;
            D3D12_BARRIER_GROUP group{};group.Type=D3D12_BARRIER_TYPE_GLOBAL;group.NumBarriers=1;group.pGlobalBarriers=&barrier;
            list->Barrier(1,&group);
        }
    }

    const RenderScene& Graphics::Impl::Visuals(const FrameInput& input){
        auto& r=visualFrame;
        r.shuttleOrigin={};r.roadOrigin={};r.roadLampNode=Invalid;r.roadLamp={};
        r.lightbeamOptics={};r.lightbeamAim={};r.lightbeamHeat={};r.microLights.clear();r.objects.clear();r.rigidParts.clear();r.rigidBlocks.clear();r.localOrigins.clear();r.count=0;r.lights=baseLights;r.lightCount=uint32_t(r.lights.size());double displayTime=input.worldTime>=0.?input.worldTime:input.targetDisplayQpc?QpcSeconds(input.targetDisplayQpc):input.time;if(!sceneTimeOriginValid&&displayTime>0){sceneTimeOrigin=displayTime;sceneTimeOriginValid=true;}double sceneTime=sceneTimeOriginValid?displayTime-sceneTimeOrigin:0;r.time=displayTime;r.inputFrameId=input.frameId;r.simulationTick=0;
        r.lights.insert(r.lights.end(),buildingLights.begin(),buildingLights.end());
        r.lightCount=uint32_t(r.lights.size());
        if(contributions.appendContext)contributions.appendContext(contributions.context,r,input,sceneTime);
        if(r.count!=r.objects.size())Fail("Render contribution count mismatch");
        return r;
    }

    bool Graphics::Impl::Prepare(const FrameInput& input) {
        if(!sceneLoaded)return false;
        if(input.organicTubeMode!=2u)ApplyMultisampling();
        active=nullptr;std::array<UINT64,GraphQueueCount> completed={copy.fence->GetCompletedValue(),compute.fence->GetCompletedValue(),direct.fence->GetCompletedValue()};for(auto value:completed)if(value==UINT64_MAX){DumpRemovedDevice(device.Get());Hr(device->GetDeviceRemovedReason(),"D3D12 device removed");Fail("Invalid GPU completion fence");}
        for(uint32_t i=0;i<3;i++){auto& candidate=frames[(frameNumber+i)%3];bool ready=true;for(uint32_t q=0;q<GraphQueueCount;q++)ready&=completed[q]>=candidate.queueFences[q];if(ready){active=&candidate;break;}}
        // A20: do not evaluate contributions or enumerate a scene when no
        // frame slot can be submitted. Do not wait on an in-flight frame.
        if(!active)return false;
        if(organicTubeEnabled)CollectOrganicSample(*active);
        if(input.organicTubeMode==2u){
            auto& f=*active;
            auto upload=std::atomic_load_explicit(&uploadGeneration,std::memory_order_acquire);
            if(!upload)Fail("organic upload generation unavailable");
            f.uploadGeneration=upload;f.base=UINT64(&f-frames.data())*upload->chunk;f.bump=0;
            f.constantsOffset=Reserve(f,sizeof(Constants));
            f.constants=reinterpret_cast<Constants*>(upload->mapped+f.constantsOffset);
            *f.constants={};PrepareOrganicConstants(*f.constants,input);return true;
        }
        const auto& snapshot=Visuals(input);
        const GpuSceneCache* tileCatalog=contributions.residentTiles?
            contributions.residentTiles(contributions.context):nullptr;
        const uint64_t residentCount=tileCatalog?tileCatalog->ResidentSlotCount():0u;
        const uint64_t outputs=snapshot.count+snapshot.rigidParts.size()+snapshot.rigidBlocks.size()*OASIS_RIGID_SPAN;
        uint64_t totalCpu=uint64_t(sceneCache.StaticCount())+outputs+residentCount;if(totalCpu>=Invalid)Fail("CPU scene instance address space exhausted");
        auto& f=*active;
        f.transferOverflow.clear();
        f.transferBump=0;
        UINT64 uploadRequired=UINT64(snapshot.count)*sizeof(GpuInstance)+animation.Motions().size()*sizeof(GpuMotion)+animation.Bones().size()*sizeof(GpuBone)+animation.Weights().size()*sizeof(float)+sizeof(Constants)+UINT64(snapshot.lightCount)*sizeof(Light)+8192;
        auto upload=std::atomic_load_explicit(&uploadGeneration,std::memory_order_acquire);if(!upload)Fail("upload generation unavailable");
        if(uploadRequired>upload->chunk){
            UINT64 capacity=upload->chunk;while(capacity<uploadRequired)capacity*=2;auto next=NewUploadGeneration(capacity);std::atomic_store_explicit(&uploadGeneration,next,std::memory_order_release);upload=std::move(next);
        }
        f.uploadGeneration=upload;f.base=UINT64(&f-frames.data())*upload->chunk;auto* mapped=upload->mapped;
        f.bump=0;f.simulationTime=sceneTimeOriginValid?snapshot.time-sceneTimeOrigin:0;animation.Evaluate(f.simulationTime);auto uploadAnimation=[&](const auto& values){using Value=typename std::decay_t<decltype(values)>::value_type;auto offset=Reserve(f,std::max(size_t(1),values.size())*sizeof(Value));if(!values.empty())memcpy(mapped+offset,values.data(),values.size()*sizeof(Value));else memset(mapped+offset,0,sizeof(Value));return offset;};f.motionOffset=uploadAnimation(animation.Motions());f.boneOffset=uploadAnimation(animation.Bones());f.weightOffset=uploadAnimation(animation.Weights());f.constantsOffset=Reserve(f,sizeof(Constants));f.constants=reinterpret_cast<Constants*>(mapped+f.constantsOffset);f.snapshotCount=uint32_t(outputs);f.residentCount=uint32_t(residentCount);
        f.rigidParts=uint32_t(snapshot.rigidParts.size());
        f.rigidBlocks=uint32_t(snapshot.rigidBlocks.size());
        f.dynamicCount=snapshot.count+f.rigidParts+f.rigidBlocks;
        f.cpuCount=uint32_t(totalCpu);f.instanceCount=f.cpuCount;f.additionalCount=0;
        f.objectsOffset=Reserve(f,std::max(1u,snapshot.count)*sizeof(GpuInstance));
        f.cpuObjects.resize(f.dynamicCount);f.objects=f.cpuObjects.data();
        struct Work {Impl* self;Frame* frame;const RenderScene* snapshot;float alpha;};double tickPhase=f.simulationTime/PhysicsDt;Work work{this,&f,&snapshot,std::clamp(float(tickPhase-std::floor(tickPhase)),0.f,1.f)};


        const uint32_t conversionGrain=std::max(256u,(snapshot.count+11u)/12u);
        jobs->ParallelFor(snapshot.count,conversionGrain,[](void* context,uint32_t begin,uint32_t end){auto& work=*static_cast<Work*>(context);auto& self=*work.self;auto& f=*work.frame;for(uint32_t i=begin;i<end;i++)f.objects[i]=self.ConvertObject(work.snapshot->objects[i],work.alpha,work.snapshot->Origin(i));},&work);


        if(f.rigidParts||f.rigidBlocks){
            if(!rigidTable)Fail("Missing rigid MG2 table");
            auto* dst=f.objects+snapshot.count;
            auto packet=[&](const RigidPacket& p){
                RenderObject o{};
                o.mesh=p.mesh;o.material=p.material;o.id=p.id;o.flags=DynamicObject|NoCollision;
                o.scale={p.scale,p.scale,p.scale};o.current.q=p.rotation;o.previous=o.current;
                auto instance=ConvertObject(o,0.f,&p.anchor);
                instance.positionRadius.w=p.radius;instance.visualData=p.recipe;
                *dst++=instance;
            };
            for(const auto& p:snapshot.rigidParts)packet(p);
            for(const auto& p:snapshot.rigidBlocks)packet(p);
            const auto n=f.rigidParts+f.rigidBlocks;
            const auto bytes=UINT64(n)*sizeof(GpuInstance);
            auto slice=StageFrameTransfer(f,bytes+sizeof(GpuInstance)-1);
            const auto start=(slice.offset+sizeof(GpuInstance)-1)/sizeof(GpuInstance);
            std::memcpy(slice.data+(start*sizeof(GpuInstance)-slice.offset),f.objects+snapshot.count,bytes);
            f.rigidPacketsSRV=Srv(slice.resource,n,sizeof(GpuInstance),f.rigidPacketsSRV,start);
        }
        f.deformationWork.BeginFrame();f.blasWork.BeginFrame();
        auto deformationRevision=[&](uint32_t dynamicIndex){uint32_t mesh=dynamicMeshes[dynamicIndex];uint64_t revision=1469598103934665603ull;const auto& motion=animation.Motions()[mesh];if(motion.binding.x!=Invalid){revision=HashMemory(&motion,sizeof(motion),revision);if(motion.binding.z){uint32_t first=motion.binding.y,count=motion.binding.z;if(uint64_t(first)+count>animation.Bones().size())Fail("animation bone revision range");if(count)revision=HashMemory(animation.Bones().data()+first,size_t(count)*sizeof(GpuBone),revision);}if(motion.morph.x){uint32_t first=motion.morph.y,count=motion.morph.x;if(uint64_t(first)+count>animation.Weights().size())Fail("animation weight revision range");if(count)revision=HashMemory(animation.Weights().data()+first,size_t(count)*sizeof(float),revision);}}else{const auto& d=meshes.deformations[mesh];revision=HashMemory(&d,sizeof(d),revision);if(d.axisAmplitude.w!=0&&d.frequencyPhase.x!=0){float stretch=1+d.axisAmplitude.w*std::sin(float(f.simulationTime)*d.frequencyPhase.x+d.frequencyPhase.y);revision=HashMemory(&stretch,sizeof(stretch),revision);}}return revision?revision:1ull;};
        auto requestDeformation=[&](uint32_t dynamicIndex,bool rayVisible){if(dynamicIndex==Invalid||dynamicIndex>=dynamicMeshes.size())Fail("DeformedObject references mesh without dynamic deformation capability");uint64_t revision=deformationRevision(dynamicIndex);f.pendingDynamicRevision[dynamicIndex]=revision;if(f.dynamicGeometryRevision[dynamicIndex]!=revision&&!f.deformationWork.Activate(dynamicIndex))Fail("deformation work index");if(diagnosticDxrEnabled&&rayVisible&&f.dynamicBlasRevision[dynamicIndex]!=revision&&!f.blasWork.Activate(dynamicIndex))Fail("dynamic BLAS work index");};
        for(uint32_t dynamicIndex:staticDeformedMeshes){bool rayVisible=std::find(staticDeformedRtMeshes.begin(),staticDeformedRtMeshes.end(),dynamicIndex)!=staticDeformedRtMeshes.end();requestDeformation(dynamicIndex,rayVisible);}
        for(uint32_t i=0;i<f.dynamicCount;i++)if(f.objects[i].flags&DeformedObject){uint32_t dynamicIndex=meshDynamicIndex[f.objects[i].mesh];requestDeformation(dynamicIndex,(f.objects[i].flags&NoRayTracing)==0);}
        if(tileCatalog)for(const auto& [mesh,usage]:tileCatalog->ResidentDeformableMeshes()){
                if(!usage.total)continue;
                if(mesh>=meshDynamicIndex.size())
                    Fail("Resident deformable mesh index out of range");
                requestDeformation(meshDynamicIndex[mesh],usage.ray!=0);
            }
        if(!solarSystem&&!DenseSphereField()&&!buildingRevision)PrepareLights(f,snapshot);


        return true;
    }

    bool Graphics::Impl::PrepareResidency(const XRFrame& xr,Frame& f,bool coreSceneWork,bool campusVisible) {
        residency.Begin();vramCache.RequireActive();if(visibleMaterialBits.size()!=staticMaterialBits.size())Fail("static material residency shape");
        std::fill(visibleMaterialBits.begin(),visibleMaterialBits.end(),0);
        if(coreSceneWork){
            std::copy(staticMaterialBits.begin(),staticMaterialBits.end(),visibleMaterialBits.begin());
            auto markMaterial=[&](uint32_t material){if(material>=surfaceData.size())Fail("material residency index");visibleMaterialBits[material>>6]|=uint64_t(1)<<(material&63);};
            for(uint32_t i=0;i<f.dynamicCount;i++) {
                const auto& object=f.objects[i];if(i>=f.Ordinary()){markMaterial(object.material);continue;}const auto& range=meshes.ranges[object.mesh];
                XMVECTOR local=XMVectorMultiply(XMLoadFloat4(&range.bounds),XMVectorSet(object.scale.x,object.scale.y,object.scale.z,0.f));
                XMVECTOR center=XMVectorAdd(XMVector3Rotate(local,XMLoadFloat4(reinterpret_cast<const XMFLOAT4*>(&object.rotation))),XMLoadFloat4(reinterpret_cast<const XMFLOAT4*>(&object.positionRadius)));
                center=XMVectorSetW(center,1);bool visible=(object.flags&DeformedObject)!=0;
                for(uint32_t eye=0;eye<xr.viewCount&&!visible;eye++) {
                    auto matrix=XMLoadFloat4x4(&xr.vp[eye]);auto columns=XMMatrixTranspose(matrix);bool outside=false;
                    XMVECTOR planes[]={columns.r[3]+columns.r[0],columns.r[3]-columns.r[0],columns.r[3]+columns.r[1],columns.r[3]-columns.r[1],columns.r[2],columns.r[3]-columns.r[2]};
                    for(auto plane:planes)if(XMVectorGetX(XMVector4Dot(center,plane)) < -object.positionRadius.w*XMVectorGetX(XMVector3Length(plane))){outside=true;break;}
                    visible=!outside;
                }
                if(visible||surfaceData[object.material].extra.y)markMaterial(object.material);
            }


            const auto* tileCatalog=contributions.residentTiles?
                contributions.residentTiles(contributions.context):nullptr;
            if(tileCatalog)for(const auto& [material,count]:tileCatalog->ResidentMaterials(campusVisible))
                if(count)markMaterial(material);
            if(continentalForest)for(const auto& geometry:continentalForest->Source().geometry)
                markMaterial(geometry.material);
            for(uint32_t material:contributions.streamMaterials)markMaterial(material);
        }
        if(++residencyPageGeneration==0){std::fill(residencyPageSeen.begin(),residencyPageSeen.end(),0);residencyPageGeneration=1;}requiredResidencyPages.clear();
        for(uint32_t word=0;word<visibleMaterialBits.size();word++){uint64_t bits=visibleMaterialBits[word];while(bits){uint32_t bit=uint32_t(std::countr_zero(bits));uint32_t material=word*64+bit;bits&=bits-1;if(material>=surfaceData.size())continue;for(uint32_t i=materialResidencyOffsets[material];i<materialResidencyOffsets[material+1];i++){uint32_t page=materialResidencyPages[i];if(page>=residencyPageSeen.size())Fail("material residency page index");if(residencyPageSeen[page]!=residencyPageGeneration){residencyPageSeen[page]=residencyPageGeneration;requiredResidencyPages.push_back(page);}}}}
        for(uint32_t page:requiredResidencyPages)residency.RequireShader(page);
        if(coreSceneWork&&continentalForest&&atmosphere.barkSpom>.5f)
            for(const auto index:forestSpomHeight)
                if(index!=Invalid)residency.RequireShader(textures[index].residency);
        if(officeVgaResidency!=Invalid&&!officeVgaPending.empty())residency.Require(officeVgaResidency);
        if(forestFogTexture!=Invalid&&solarSystem&&atmosphere.forestAtmosphere&&
           (xr.input.forestExterior||xr.input.forestFogExtension.w>0.f)&&atmosphere.forestFog>0.f)
            residency.RequireShader(textures[forestFogTexture].residency);
        if(!residency.Prepare(direct.fence->GetCompletedValue(),managedMemory.Budget().headroom)){active=nullptr;historyReady=false;return false;}

        // Admission only. The completed frame graph owns residency waits.
        return true;
    }

    void Graphics::Impl::ClearCount(ID3D12GraphicsCommandList7* l,ID3D12Resource* r,DescriptorHandle descriptor){UINT zero[4]{};uint32_t index=Physical(descriptor);BBarrier(l,r,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_SYNC_CLEAR_UNORDERED_ACCESS_VIEW,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS);l->ClearUnorderedAccessViewUint(Gpu(index),Cpu(index),r,zero,0,nullptr);BBarrier(l,r,D3D12_BARRIER_SYNC_CLEAR_UNORDERED_ACCESS_VIEW,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS);}

    void Graphics::Impl::ArgumentsReady(ID3D12GraphicsCommandList7* l,ID3D12Resource* args,ID3D12Resource* count){for(auto r:{args,count})BBarrier(l,r,D3D12_BARRIER_SYNC_COMPUTE_SHADING,D3D12_BARRIER_SYNC_EXECUTE_INDIRECT,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,D3D12_BARRIER_ACCESS_INDIRECT_ARGUMENT);}

    void Graphics::Impl::Viewport(ID3D12GraphicsCommandList7* l,UINT w,UINT h,UINT x,UINT y){D3D12_VIEWPORT v{float(x),float(y),float(w),float(h),0,1};D3D12_RECT r{LONG(x),LONG(y),LONG(x+w),LONG(y+h)};l->RSSetViewports(1,&v);l->RSSetScissorRects(1,&r);}
}
