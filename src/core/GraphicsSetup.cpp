#include "GraphicsInternal.h"
#include "PlanetReception.h"
#include <numeric>
#include <cstdio>

namespace OASIS {
void DiagnosticLine(const char*) noexcept;
namespace {
    // The continental renderer owns the willow geometry. Keep the original
    // SceneData intact for its CLOD catalogue and CPU climbing; remove only
    // the redundant native GPU representation in the botanical review.
    struct ReviewSlice {
        size_t first{},end{};
        size_t Size()const{return end-first;}
        uint32_t Offset(uint32_t value)const{
            if(value<=first)return value;
            if(value<end)Fail("Willow native payload overlap");
            return uint32_t(value-Size());
        }
        uint32_t Index(uint32_t value)const{
            if(value>=first&&value<end)Fail("Native mesh references willow-only vertex");
            return Offset(value);
        }
        bool Overlaps(uint32_t start,uint32_t count)const{
            return count&&size_t(start)<end&&size_t(start)+count>first;
        }
        template<class T> std::vector<T> Without(const std::vector<T>& src)const{
            if(first>end||end>src.size())Fail("Willow native payload range");
            std::vector<T> dst;dst.reserve(src.size()-Size());
            dst.insert(dst.end(),src.begin(),src.begin()+first);
            dst.insert(dst.end(),src.begin()+end,src.end());
            return dst;
        }
    };
    MeshData ReviewNativeMeshes(const SceneData& scene,std::vector<RuntimeMeshPage>& pages,
                                std::vector<uint32_t>& solids){
        const auto& src=scene.meshes;
        std::vector<uint32_t> excluded;
        for(const auto& assembly:scene.canopy.assemblies)
            for(const auto mesh:assembly.meshes)excluded.push_back(mesh);
        std::sort(excluded.begin(),excluded.end());
        if(excluded.empty()||excluded.back()>=src.ranges.size())Fail("Willow native source list");
        for(size_t j=0;j<excluded.size();++j){
            if(excluded[j]!=excluded.front()+j)Fail("Willow native source order");
            const auto id=excluded[j];
            if(std::none_of(scene.mg2ForestParts.begin(),scene.mg2ForestParts.end(),
                [=](const auto& part){return part.botanical&&part.mesh==id;}))Fail("Willow native source provenance");
            if(j){
                const auto& a=src.ranges[excluded[j-1]];const auto& b=src.ranges[id];
                if(a.firstVertex+a.vertexCount!=b.firstVertex||a.firstIndex+a.indexCount!=b.firstIndex||
                   a.firstMeshlet+a.meshletCount!=b.firstMeshlet)Fail("Willow native payload not contiguous");
            }
        }
        const auto isExcluded=[&](uint32_t mesh){return std::binary_search(excluded.begin(),excluded.end(),mesh);};
        for(const auto& o:scene.objects)if(isExcluded(o.mesh))Fail("Willow duplicated as a native scene object");
        const auto& a=src.ranges[excluded.front()];const auto& b=src.ranges[excluded.back()];
        const ReviewSlice v{a.firstVertex,size_t(b.firstVertex)+b.vertexCount};
        const ReviewSlice i{a.firstIndex,size_t(b.firstIndex)+b.indexCount};
        const ReviewSlice m{a.firstMeshlet,size_t(b.firstMeshlet)+b.meshletCount};
        if(!m.Size()||m.end>src.meshlets.size())Fail("Willow native meshlet range");
        const auto& first=src.meshlets[m.first];const auto& last=src.meshlets[m.end-1];
        const ReviewSlice remap{first.vertexOffset,size_t(last.vertexOffset)+last.vertexCount};
        const ReviewSlice tri{first.triangleOffset,size_t(last.triangleOffset)+last.triangleCount};
        MeshData dst;
        dst.vertices=v.Without(src.vertices);dst.indices=i.Without(src.indices);
        dst.meshlets=m.Without(src.meshlets);dst.remap=remap.Without(src.remap);dst.triangles=tri.Without(src.triangles);
        if(!src.skin.empty())dst.skin=v.Without(src.skin);
        dst.ranges=src.ranges;dst.deformations=src.deformations;dst.motions=src.motions;dst.morphs=src.morphs;
        // Runtime surface pages reserve zero-filled index/remap/meshlet storage.
        // Those zeros are not vertex references until CreateRuntimeMesh publishes
        // the page. In a tree-only scene the removed vertex interval can start
        // at zero, so blindly remapping the whole backing buffer rejects it.
        // Rewrite only live ranges, reading original source addresses so shared
        // native ranges cannot accidentally be rebased twice.
        for(uint32_t id=0;id<src.ranges.size();++id){
            if(isExcluded(id))continue;
            const auto& range=src.ranges[id];
            if(!range.indexCount)continue;
            if(i.Overlaps(range.firstIndex,range.indexCount)||
               uint64_t(range.firstIndex)+range.indexCount>src.indices.size())
                Fail("Willow native index range overlap");
            const auto start=i.Offset(range.firstIndex);
            for(uint32_t j=0;j<range.indexCount;++j)
                dst.indices.at(start+j)=v.Index(src.indices[range.firstIndex+j]);
        }
        for(size_t id=0;id<src.meshlets.size();++id){
            if(id>=m.first&&id<m.end)continue;
            const auto& item=src.meshlets[id];
            // Unpublished runtime meshlet: no valid offsets or references.
            if(!item.vertexCount&&!item.triangleCount)continue;
            if(remap.Overlaps(item.vertexOffset,item.vertexCount)||tri.Overlaps(item.triangleOffset,item.triangleCount)||
               uint64_t(item.vertexOffset)+item.vertexCount>src.remap.size()||
               uint64_t(item.triangleOffset)+item.triangleCount>src.triangles.size())
                Fail("Willow native meshlet overlap");
            auto& out=dst.meshlets.at(m.Offset(uint32_t(id)));
            out.vertexOffset=remap.Offset(item.vertexOffset);
            out.triangleOffset=tri.Offset(item.triangleOffset);
            for(uint32_t j=0;j<item.vertexCount;++j)
                dst.remap.at(out.vertexOffset+j)=v.Index(src.remap[item.vertexOffset+j]);
        }
        for(uint32_t id=0;id<dst.ranges.size();++id){
            auto& item=dst.ranges[id];
            if(isExcluded(id)){
                const auto bounds=item.bounds;item={};item.bounds=bounds;continue;
            }
            if(v.Overlaps(item.firstVertex,item.vertexCount)||i.Overlaps(item.firstIndex,item.indexCount)||
               m.Overlaps(item.firstMeshlet,item.meshletCount))Fail("Willow native range overlap");
            item.firstVertex=v.Offset(item.firstVertex);item.firstIndex=i.Offset(item.firstIndex);
            item.firstMeshlet=m.Offset(item.firstMeshlet);
        }
        for(auto& page:pages){
            if(isExcluded(page.mesh))Fail("Willow native writable page");
            page.firstRemap=remap.Offset(page.firstRemap);page.firstTriangle=tri.Offset(page.firstTriangle);
        }
        if(!scene.triangleSolids.empty()){
            if(i.first%3u||i.end%3u)Fail("Willow native solid alignment");
            solids=ReviewSlice{i.first/3u,i.end/3u}.Without(scene.triangleSolids);
        }
        const uint64_t bytes=v.Size()*sizeof(Vertex)+i.Size()*sizeof(uint32_t)+m.Size()*sizeof(Meshlet)+
            remap.Size()*sizeof(uint32_t)+tri.Size()*sizeof(std::array<uint32_t,3>)+
            (src.skin.empty()?0ull:v.Size()*sizeof(SkinVertex));
        char line[256];std::snprintf(line,sizeof(line),
            "willow_native_duplicate_removed meshes=%zu source_triangles=%zu gpu_payload_bytes=%llu\r\n",
            excluded.size(),i.Size()/3u,static_cast<unsigned long long>(bytes));
        DiagnosticLine(line);
        return dst;
    }
}
    void Graphics::Impl::ApplySurfaceEdits(std::span<const uint32_t> indices){
        if(baseSurfaceData.empty())return;
        std::vector<uint32_t> all;
        if(indices.empty()){
            all.resize(baseSurfaceData.size());
            std::iota(all.begin(),all.end(),0u);
            indices=all;
        }
        for(uint32_t i:indices){
            Surface surface=baseSurfaceData[i];
            for(const auto& edit:surfaceEdits)if(edit.material==i){
                surface.colorRoughness={edit.color.x,edit.color.y,edit.color.z,edit.roughness};
                surface.procedural={edit.normalAmplitude,edit.normalFrequency,edit.junctionWidth,edit.junctionContrast};
            }
            const auto slot=materialSlots[i];
            if(slot<materialTuning.size()&&materialTuning[slot]!=DefaultMaterialTuning){
                const auto& values=materialTuning[slot];
                auto percent=[&](MaterialParameter parameter){return .01f*float(values[size_t(parameter)]);};
                surface.tintGamma={percent(MaterialParameter::Red),percent(MaterialParameter::Green),
                                   percent(MaterialParameter::Blue),percent(MaterialParameter::Gamma)};
                surface.overrideUv=percent(MaterialParameter::Uv);
                for(auto& mapping:surface.mapping){
                    mapping.offsetScale.z*=surface.overrideUv;
                    mapping.offsetScale.w*=surface.overrideUv;
                }
                surface.roughnessBias=percent(MaterialParameter::Roughness);
                surface.metallicBias=percent(MaterialParameter::Metallic);
                surface.parameters.x*=percent(MaterialParameter::Normal);
                const float emission=percent(MaterialParameter::Emission);
                surface.emissionMetallic.x*=emission;
                surface.emissionMetallic.y*=emission;
                surface.emissionMetallic.z*=emission;
                const float opacity=percent(MaterialParameter::Opacity);
                surface.opacity.x=std::min(1.f,surface.opacity.x*opacity);
                surface.opacity.w=opacity;
            }
            const auto& previous=surfaceData[i];
            if(std::memcmp(&surface,&previous,sizeof(Surface))==0)continue;
            if(surface.extra.y!=0u&&
               (surface.opacity.x!=previous.opacity.x||surface.overrideUv!=previous.overrideUv))
                ++shadowSurfaceRevision[i];
            surfaceData[i]=surface;
            ++roomProbeMaterialRevision;
            if(i<roomProbeSurfaceRevision.size())++roomProbeSurfaceRevision[i];
            auto it=dirtySurfaces.begin();
            uint32_t first=i,end=i+1u;
            while(it!=dirtySurfaces.end()&&it->first+it->count<first)++it;
            while(it!=dirtySurfaces.end()&&it->first<=end){
                first=std::min(first,it->first);
                end=std::max(end,it->first+it->count);
                it=dirtySurfaces.erase(it);
            }
            dirtySurfaces.insert(it,{first,end-first});
        }
        staticReflectionCandidates={};
        for(uint32_t i=0;i<surfaceData.size();++i){
            if(i/64u>=staticMaterialBits.size()||
               (staticMaterialBits[i/64u]&(uint64_t(1)<<(i%64u)))==0)continue;
            for(uint32_t q=0;q<staticReflectionCandidates.size();++q)
                staticReflectionCandidates[q]|=SurfaceMayReflect(surfaceData[i],q);
        }
    }

    void Graphics::Impl::SwapSampleTargets(SampleTargets& t){
        std::swap(hdr,t.hdr);std::swap(reflections,t.reflections);std::swap(depth,t.depth);
        std::swap(hdrResolved,t.hdrResolved);std::swap(reflectionsResolved,t.reflectionsResolved);
        std::swap(depthSRV,t.depthSRV);std::swap(hdrResolvedSRV,t.hdrResolvedSRV);
        std::swap(hdrResolvedUAV,t.hdrResolvedUAV);std::swap(reflectionsResolvedSRV,t.reflectionsResolvedSRV);
    }

    Graphics::Impl::Impl():frameGraph(passGraph){meshDomain=std::make_unique<MeshSolidDomain>(*this);domainRegistry.push_back(meshDomain.get());publications.reserve(32);externalDomains.reserve(8);domainRegistry.reserve(9);}

    ComPtr<ID3D12PipelineState> Graphics::Impl::Pipeline(const wchar_t* name,const D3D12_PIPELINE_STATE_STREAM_DESC& desc,UINT64 hash){
        // NVAPI opts in at device level, outside the D3D12 PSO descriptor.
        const wchar_t* clusterSuffix=forestStatus.configured==Mg2RayBackend::Nvapi?L"_nvapi":L"";
        wchar_t key[160];swprintf_s(key,L"%s_%016llx_%u_v%u_s%u%s",name,hash,uint32_t(colorFormat),viewCount,MsaaSamples,clusterSuffix);
        ComPtr<ID3D12PipelineState> p;
        if(!library||FAILED(library->LoadPipeline(key,&desc,IID_PPV_ARGS(&p)))){
            Hr(device->CreatePipelineState(&desc,IID_PPV_ARGS(&p)),"pipeline state");
            if(library)library->StorePipeline(key,p.Get());
        }
        p->SetName(name);
        return p;
    }

    UINT64 Graphics::Impl::Hash(const std::vector<std::byte>& a,UINT64 seed){for(auto b:a){seed^=std::to_integer<uint8_t>(b);seed*=1099511628211ull;}return seed;}

    std::vector<std::byte> Graphics::Impl::Shader(const wchar_t* name){std::wstring path=L"shaders/";path+=name;path+=L".cso";return ReadBytes(AssetPath(path.c_str()));}

    void Graphics::Impl::PrepareSolarRayGen(){
        if(solarRayGenAttempted)return;
        solarRayGenAttempted=true;
#if OASIS_MG2_PREVIEW
        DiagnosticLine("ser01_raygen=unsupported_cluster_preview\r\n");
        solarRayGenRequested=false;
#else
        D3D12_FEATURE_DATA_D3D12_OPTIONS22 serOptions{};
        serHardware=SUCCEEDED(device->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS22,&serOptions,sizeof(serOptions)))&&
            serOptions.ShaderExecutionReorderingActuallyReorders;
        DiagnosticLine(serHardware?"ser02_hardware=actually_reorders\r\n":"ser02_hardware=no_reorder\r\n");
        if(!serHardware&&!solarRayGenRequested)return;
        const auto bytes=Shader(L"SolarFallbackRayGen");
        D3D12_EXPORT_DESC entry{L"SolarFallbackRayGen",nullptr,D3D12_EXPORT_FLAG_NONE};
        D3D12_DXIL_LIBRARY_DESC libraryDesc{{bytes.data(),bytes.size()},1u,&entry};
        D3D12_GLOBAL_ROOT_SIGNATURE signature{root.Get()};
        D3D12_RAYTRACING_SHADER_CONFIG shaderConfig{0u,8u};
        D3D12_RAYTRACING_PIPELINE_CONFIG1 pipelineConfig{1u,D3D12_RAYTRACING_PIPELINE_FLAG_NONE};
        const D3D12_STATE_SUBOBJECT objects[]={
            {D3D12_STATE_SUBOBJECT_TYPE_DXIL_LIBRARY,&libraryDesc},
            {D3D12_STATE_SUBOBJECT_TYPE_GLOBAL_ROOT_SIGNATURE,&signature},
            {D3D12_STATE_SUBOBJECT_TYPE_RAYTRACING_SHADER_CONFIG,&shaderConfig},
            {D3D12_STATE_SUBOBJECT_TYPE_RAYTRACING_PIPELINE_CONFIG1,&pipelineConfig}};
        const D3D12_STATE_OBJECT_DESC desc{D3D12_STATE_OBJECT_TYPE_RAYTRACING_PIPELINE,UINT(std::size(objects)),objects};
        ComPtr<ID3D12StateObject> state;
        if(FAILED(device->CreateStateObject(&desc,IID_PPV_ARGS(&state)))){
            DiagnosticLine("ser01_raygen=state_object_failed_fallback_compute\r\n");
            solarRayGenRequested=false;return;
        }
        ComPtr<ID3D12StateObjectProperties> properties;
        if(FAILED(state.As(&properties))){
            DiagnosticLine("ser01_raygen=properties_failed_fallback_compute\r\n");
            solarRayGenRequested=false;return;
        }
        const void* identifier=properties->GetShaderIdentifier(L"SolarFallbackRayGen");
        if(!identifier){
            DiagnosticLine("ser01_raygen=identifier_failed_fallback_compute\r\n");
            solarRayGenRequested=false;return;
        }
        auto table=Host(D3D12_RAYTRACING_SHADER_TABLE_BYTE_ALIGNMENT,D3D12_HEAP_TYPE_UPLOAD);
        void* mapped{};const D3D12_RANGE read{0,0};
        if(FAILED(table->Map(0,&read,&mapped))){
            DiagnosticLine("ser01_raygen=table_map_failed_fallback_compute\r\n");
            solarRayGenRequested=false;return;
        }
        memset(mapped,0,D3D12_RAYTRACING_SHADER_TABLE_BYTE_ALIGNMENT);
        memcpy(mapped,identifier,D3D12_SHADER_IDENTIFIER_SIZE_IN_BYTES);
        table->Unmap(0,nullptr);
        solarRayGenTable=std::move(table);solarRayGenState=std::move(state);
        solarRayGenState->SetName(L"SER-02 Solar fallback RayGen");
        DiagnosticLine("ser01_raygen=ready_reorder_off\r\n");
#endif
    }

    void Graphics::Impl::Pipelines(){
        const auto vs=Shader(L"Fullscreen"),tone=Shader(L"Tonemap");
        std::array<D3D12_VIEW_INSTANCE_LOCATION,MaxViews> locations{};
        for(uint32_t view=0;view<viewCount;++view)locations[view]={0,view};
        const D3D12_VIEW_INSTANCING_DESC views{viewCount,locations.data(),
            D3D12_VIEW_INSTANCING_FLAG_NONE};

        // Only final swapchain draws need independent viewport positions.
        std::array<D3D12_VIEW_INSTANCE_LOCATION,MaxViews> presentLocations{};
        for(uint32_t view=0;view<viewCount;++view)presentLocations[view]={view,view};
        const D3D12_VIEW_INSTANCING_DESC presentViews{viewCount,presentLocations.data(),
            D3D12_VIEW_INSTANCING_FLAG_NONE};
        PresentPipeline present{};
        present.root.data=root.Get();
        present.vs.data={vs.data(),vs.size()};present.ps.data={tone.data(),tone.size()};
        present.mask.data=UINT_MAX;
        present.raster.data.FillMode=D3D12_FILL_MODE_SOLID;
        present.raster.data.CullMode=D3D12_CULL_MODE_NONE;
        present.raster.data.DepthClipEnable=TRUE;
        present.depth.data.DepthEnable=TRUE;
        present.depth.data.DepthWriteMask=D3D12_DEPTH_WRITE_MASK_ALL;
        present.depth.data.DepthFunc=D3D12_COMPARISON_FUNC_ALWAYS;
        present.topology.data=D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        present.formats.data.NumRenderTargets=1;
        present.formats.data.RTFormats[0]=colorFormat;
        present.depthFormat.data=DXGI_FORMAT_D32_FLOAT;
        present.samples.data={1,0};present.views.data=presentViews;
        for(auto& blend:present.blend.data.RenderTarget){
            blend.SrcBlend=D3D12_BLEND_ONE;blend.DestBlend=D3D12_BLEND_ZERO;
            blend.BlendOp=D3D12_BLEND_OP_ADD;
            blend.SrcBlendAlpha=D3D12_BLEND_ONE;blend.DestBlendAlpha=D3D12_BLEND_ZERO;
            blend.BlendOpAlpha=D3D12_BLEND_OP_ADD;blend.LogicOp=D3D12_LOGIC_OP_NOOP;
            blend.RenderTargetWriteMask=D3D12_COLOR_WRITE_ENABLE_ALL;
        }
        const D3D12_PIPELINE_STATE_STREAM_DESC presentDesc{sizeof(present),&present};
        const auto fullscreenHash=Hash(vs);
        presentPSO=Pipeline(L"present_rect",presentDesc,Hash(tone,fullscreenHash));
        if(organicTubeEnabled){
            const auto aperture=Shader(L"OrganicTubePortal"),interior=Shader(L"OrganicTubeInside");
            present.ps.data={aperture.data(),aperture.size()};
            organicPortalPSO=Pipeline(L"organic_portal",presentDesc,Hash(aperture,fullscreenHash));
            present.ps.data={interior.data(),interior.size()};
            organicInsidePSO=Pipeline(L"organic_inside",presentDesc,Hash(interior,fullscreenHash));
            present.ps.data={tone.data(),tone.size()};
            if(!organicTimestamps){
                for(auto& commands:organicCommands)CommandsInit(commands,D3D12_COMMAND_LIST_TYPE_DIRECT);
                D3D12_QUERY_HEAP_DESC q{};q.Type=D3D12_QUERY_HEAP_TYPE_TIMESTAMP;q.Count=6;
                Hr(device->CreateQueryHeap(&q,IID_PPV_ARGS(&organicTimestamps)),"organic timestamp heap");
                q.Type=D3D12_QUERY_HEAP_TYPE_OCCLUSION;q.Count=3;
                Hr(device->CreateQueryHeap(&q,IID_PPV_ARGS(&organicVisibility)),"organic visibility heap");
                organicReadback=Host(9*sizeof(UINT64),D3D12_HEAP_TYPE_READBACK);
                Hr(direct.queue->GetTimestampFrequency(&organicFrequency),"organic timestamp frequency");
            }
        }
        if(dlss.available&&MsaaSamples==1u&&!dlssPresentPSO){
            const auto dlssTone=Shader(L"TonemapDlss");
            present.ps.data={dlssTone.data(),dlssTone.size()};
            dlssPresentPSO=Pipeline(L"present_dlss_rect",presentDesc,Hash(dlssTone,fullscreenHash));
        }

        if(meshes.ranges.empty())return;

        const auto debrisVS=Shader(L"DebrisVS"),debrisPS=Shader(L"DebrisPS");
        present.vs.data={debrisVS.data(),debrisVS.size()};
        present.ps.data={debrisPS.data(),debrisPS.size()};
        present.depth.data.DepthWriteMask=D3D12_DEPTH_WRITE_MASK_ZERO;
        present.depth.data.DepthFunc=D3D12_COMPARISON_FUNC_GREATER_EQUAL;
        auto& blend=present.blend.data.RenderTarget[0];
        blend.BlendEnable=TRUE;
        blend.DestBlend=D3D12_BLEND_INV_SRC_ALPHA;
        blend.DestBlendAlpha=D3D12_BLEND_INV_SRC_ALPHA;
        debrisDrawPSO=Pipeline(L"debris_rect",presentDesc,Hash(debrisPS,Hash(debrisVS)));
        const auto soilVS=Shader(L"SoilSprayVS"),soilPS=Shader(L"SoilSprayPS");
        present.vs.data={soilVS.data(),soilVS.size()};
        present.ps.data={soilPS.data(),soilPS.size()};
        soilSprayPSO=Pipeline(L"soil_spray_rect",presentDesc,Hash(soilPS,Hash(soilVS)));

        auto cutMs=Shader(L"CutMeshMain"),cutShadowMs=Shader(L"CutShadowMain");
        auto ms=Shader(L"MeshMain"),ps=Shader(L"PixelMain"),shadowMS=Shader(L"ShadowMain"),
            depthPixel=Shader(L"DepthPixel");
        auto depthMs=Shader(L"DepthMeshMain"),cutDepthMs=Shader(L"CutDepthMeshMain"),
            cameraDepthPixel=Shader(L"CameraDepthPixel"),depthSeedMs=Shader(L"DepthSeedMain");
        MeshPipeline p{};p.root.data=root.Get();p.ms.data={depthMs.data(),depthMs.size()};p.mask.data=UINT_MAX;p.raster.data.FillMode=D3D12_FILL_MODE_SOLID;p.raster.data.CullMode=D3D12_CULL_MODE_NONE;p.raster.data.DepthClipEnable=TRUE;p.raster.data.MultisampleEnable=MsaaSamples>1;p.depth.data.DepthEnable=TRUE;p.depth.data.DepthWriteMask=D3D12_DEPTH_WRITE_MASK_ALL;p.depth.data.DepthFunc=D3D12_COMPARISON_FUNC_GREATER_EQUAL;p.topology.data=D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;p.depthFormat.data=DXGI_FORMAT_D32_FLOAT;p.samples.data={MsaaSamples,0};p.views.data=views;p.blend.data.IndependentBlendEnable=TRUE;for(auto& r:p.blend.data.RenderTarget){r.SrcBlend=D3D12_BLEND_ONE;r.DestBlend=D3D12_BLEND_ZERO;r.BlendOp=D3D12_BLEND_OP_ADD;r.SrcBlendAlpha=D3D12_BLEND_ONE;r.DestBlendAlpha=D3D12_BLEND_ZERO;r.BlendOpAlpha=D3D12_BLEND_OP_ADD;r.LogicOp=D3D12_LOGIC_OP_NOOP;r.RenderTargetWriteMask=D3D12_COLOR_WRITE_ENABLE_ALL;}D3D12_PIPELINE_STATE_STREAM_DESC desc{sizeof(p),&p};p.ps.data={cameraDepthPixel.data(),cameraDepthPixel.size()};depthPSO=Pipeline(L"depth",desc,Hash(cameraDepthPixel,Hash(depthMs)));
        p.ms.data={cutDepthMs.data(),cutDepthMs.size()};
        cutDepthPSO=Pipeline(L"cut_depth",desc,Hash(cameraDepthPixel,Hash(cutDepthMs)));
        p.ms.data={depthSeedMs.data(),depthSeedMs.size()};p.ps.data={};
        depthSeedPSO=Pipeline(L"depth_seed",desc,Hash(depthSeedMs));
        rasterOcclusionPSO.Reset();
        D3D12_FEATURE_DATA_D3D12_OPTIONS rasterOptions{};
        if(MsaaSamples==1u&&SUCCEEDED(device->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS,&rasterOptions,sizeof(rasterOptions)))&&
           rasterOptions.ConservativeRasterizationTier>=D3D12_CONSERVATIVE_RASTERIZATION_TIER_2){
            const auto proxyMs=Shader(L"RasterOcclusionMS"),proxyPs=Shader(L"RasterOcclusionPS");
            auto proxy=p;
            proxy.ms.data={proxyMs.data(),proxyMs.size()};proxy.ps.data={proxyPs.data(),proxyPs.size()};
            proxy.raster.data.ConservativeRaster=D3D12_CONSERVATIVE_RASTERIZATION_MODE_ON;
            proxy.raster.data.CullMode=D3D12_CULL_MODE_BACK;
            proxy.depth.data.DepthWriteMask=D3D12_DEPTH_WRITE_MASK_ZERO;
            const D3D12_PIPELINE_STATE_STREAM_DESC proxyDesc{sizeof(proxy),&proxy};
            rasterOcclusionPSO=Pipeline(L"raster_occlusion",proxyDesc,Hash(proxyPs,Hash(proxyMs)));
        }
        solarDepthPSO.Reset();solarDepthSeedPSO.Reset();
        if(solarReceivers.resource&&MsaaSamples==1u){
            const auto solarMs=Shader(L"DepthMeshMain_M64"),solarSeed=Shader(L"DepthSeedMain_M64"),
                solarPs=Shader(L"CameraSolarDepthPixel_M64"),solarSeedPs=Shader(L"CameraSolarSeedPixel_M64");
            p.formats.data.NumRenderTargets=1;p.formats.data.RTFormats[0]=DXGI_FORMAT_R32G32_UINT;
            p.ps.data={solarPs.data(),solarPs.size()};p.ms.data={solarMs.data(),solarMs.size()};
            solarDepthPSO=Pipeline(L"solar_depth",desc,Hash(solarPs,Hash(solarMs)));
            p.ms.data={solarSeed.data(),solarSeed.size()};p.ps.data={solarSeedPs.data(),solarSeedPs.size()};
            solarDepthSeedPSO=Pipeline(L"solar_depth_seed",desc,Hash(solarSeedPs,Hash(solarSeed)));
            p.formats.data={};
        }
        p.ms.data={ms.data(),ms.size()};
        p.flags.data=ForestPipelineFlags();
        p.ps.data={ps.data(),ps.size()};p.formats.data.NumRenderTargets=2;p.formats.data.RTFormats[0]=p.formats.data.RTFormats[1]=DXGI_FORMAT_R16G16B16A16_FLOAT;p.depth.data.DepthWriteMask=D3D12_DEPTH_WRITE_MASK_ZERO;scenePSO=Pipeline(L"scene",desc,Hash(ps,Hash(ms))^uint64_t(p.flags.data));
        p.ms.data={cutMs.data(),cutMs.size()};
        cutScenePSO=Pipeline(L"cut_scene",desc,Hash(ps,Hash(cutMs))^uint64_t(p.flags.data));
        p.ms.data={ms.data(),ms.size()};
        p.formats.data.NumRenderTargets=1;p.formats.data.RTFormats[1]=DXGI_FORMAT_UNKNOWN;sceneDirectPSO=Pipeline(L"scene_direct",desc,Hash(ps,Hash(ms))^uint64_t(p.flags.data));
        p.ms.data={cutMs.data(),cutMs.size()};
        cutSceneDirectPSO=Pipeline(L"cut_scene_direct",desc,Hash(ps,Hash(cutMs))^uint64_t(p.flags.data));
        p.ms.data={ms.data(),ms.size()};


        const auto crtMesh=contributions.shuttleCrt?Shader(L"MeshMain_M32"):std::vector<std::byte>{};
        for(uint32_t mask=0;mask<sceneVariantPSO.size();++mask){
            const bool crt=mask==ShuttleCrtVariant;
            const bool used=crt?contributions.shuttleCrt:std::any_of(surfaceData.begin(),surfaceData.end(),
                [&](const Surface& s){return MaterialTextureMask(s)==mask;});
            if(!used){sceneVariantPSO[mask].Reset();sceneDirectVariantPSO[mask].Reset();sceneHybridVariantPSO[mask].Reset();sceneDirectHybridVariantPSO[mask].Reset();continue;}
            wchar_t entry[64],name[64];
            swprintf_s(entry,L"PixelMain_M%u",mask);
            auto specialized=Shader(entry);
            const auto& meshBytecode=crt?crtMesh:ms;
            const auto variantHash=Hash(specialized,Hash(meshBytecode))^uint64_t(p.flags.data);
            p.ms.data={meshBytecode.data(),meshBytecode.size()};
            p.ps.data={specialized.data(),specialized.size()};
            swprintf_s(name,L"scene_direct_M%u",mask);
            sceneDirectVariantPSO[mask]=Pipeline(name,desc,variantHash);
            p.formats.data.NumRenderTargets=2;
            p.formats.data.RTFormats[1]=DXGI_FORMAT_R16G16B16A16_FLOAT;
            swprintf_s(name,L"scene_M%u",mask);
            sceneVariantPSO[mask]=Pipeline(name,desc,variantHash);
            if(depthHybridRequested){
                p.depth.data.DepthWriteMask=D3D12_DEPTH_WRITE_MASK_ALL;
                swprintf_s(name,L"scene_hybrid_M%u",mask);
                sceneHybridVariantPSO[mask]=Pipeline(name,desc,variantHash);
                p.formats.data.NumRenderTargets=1;
                p.formats.data.RTFormats[1]=DXGI_FORMAT_UNKNOWN;
                swprintf_s(name,L"scene_direct_hybrid_M%u",mask);
                sceneDirectHybridVariantPSO[mask]=Pipeline(name,desc,variantHash);
                p.depth.data.DepthWriteMask=D3D12_DEPTH_WRITE_MASK_ZERO;
            }
            p.formats.data.NumRenderTargets=1;
            p.formats.data.RTFormats[1]=DXGI_FORMAT_UNKNOWN;
        }
        p.ms.data={ms.data(),ms.size()};
        p.ps.data={ps.data(),ps.size()};
        for(auto& blend:p.blend.data.RenderTarget){blend.BlendEnable=TRUE;blend.SrcBlend=D3D12_BLEND_SRC_ALPHA;blend.DestBlend=D3D12_BLEND_INV_SRC_ALPHA;blend.SrcBlendAlpha=D3D12_BLEND_ONE;blend.DestBlendAlpha=D3D12_BLEND_INV_SRC_ALPHA;}transparentDirectPSO=Pipeline(L"transparent_direct",desc,Hash(ps,Hash(ms))^uint64_t(p.flags.data));p.formats.data.NumRenderTargets=2;p.formats.data.RTFormats[1]=DXGI_FORMAT_R16G16B16A16_FLOAT;transparentPSO=Pipeline(L"transparent",desc,Hash(ps,Hash(ms))^uint64_t(p.flags.data));for(auto& blend:p.blend.data.RenderTarget)blend.BlendEnable=FALSE;p.ps.data={depthPixel.data(),depthPixel.size()};p.ms.data={shadowMS.data(),shadowMS.size()};p.flags.data=D3D12_PIPELINE_STATE_FLAG_NONE;p.formats.data={};p.samples.data.Count=1;p.views.data={};p.depth.data.DepthWriteMask=D3D12_DEPTH_WRITE_MASK_ALL;shadowPSO=Pipeline(L"shadow",desc,Hash(depthPixel,Hash(shadowMS)));
        p.ms.data={cutShadowMs.data(),cutShadowMs.size()};
        cutShadowPSO=Pipeline(L"cut_shadow",desc,Hash(depthPixel,Hash(cutShadowMs)));
        p.ms.data={shadowMS.data(),shadowMS.size()};
        auto cs=[&](const wchar_t* entry,ComPtr<ID3D12PipelineState>& out,
                    D3D12_PIPELINE_STATE_FLAGS flags=D3D12_PIPELINE_STATE_FLAG_NONE){
            auto bytes=Shader(entry);
            ComputePipeline s;
            s.root.data=root.Get();s.cs.data={bytes.data(),bytes.size()};s.flags.data=flags;
            D3D12_PIPELINE_STATE_STREAM_DESC d{sizeof(s),&s};
            out=Pipeline(entry,d,Hash(bytes)^uint64_t(flags));
        };cs(L"CullMain",cullPSO);cs(L"BatchOpaqueMain",batchOpaquePSO);cs(L"ResidentBatchMain",residentBatchPSO);cs(L"TileBatchMark",tileBatchMarkPSO);cs(L"TileBatchScan",tileBatchScanPSO);cs(L"TileBatchOffsetScan",tileBatchOffsetScanPSO);cs(L"TileBatchOffsetFinalize",tileBatchOffsetFinalizePSO);cs(L"TileBatchEmit",tileBatchEmitPSO);cs(L"DepthMain",depthResolvePSO);cs(L"HiZMain",hizPSO);cs(L"ClusterCountMain",clusterCountPSO);cs(L"ClusterOffsetsMain",clusterOffsetsPSO);cs(L"ClusterFillMain",clusterFillPSO);
         cs(L"LightBvhPartialBounds",lightBvhPartialPSO);
         cs(L"LightBvhGlobalBounds",lightBvhBoundsPSO);
         cs(L"LightBvhMakeMorton",lightBvhMortonPSO);
         cs(L"LightBvhBitonic",lightBvhSortPSO);
         cs(L"LightBvhRefitLeaves",lightBvhLeavesPSO);
         cs(L"UpdateRoomProbes",roomProbesPSO,ForestPipelineFlags());
#if OASIS_MG2_PREVIEW
         cs(L"SolarSamplesMain",solarSamplesPSO,ForestPipelineFlags());
#else
         cs(L"SolarSamplesMain",solarSamplesPSO);
#endif
         cs(L"SolarTileResetMain",solarTileResetPSO);
         cs(L"SolarTileCompactMain",solarTileCompactPSO);
         cs(L"SolarTileFinalizeMain",solarTileFinalizePSO);
         cs(L"SolarSpatialClearMain",solarSpatialClearPSO);
         cs(L"SolarSpatialBuildMain",solarSpatialBuildPSO);
        PrepareSolarRayGen();
         cs(L"LightBvhRefitParents",lightBvhParentsPSO);cs(L"DenoiseMain",denoisePSO);cs(L"MergeReflection",mergeReflectionPSO);cs(L"FxaaMain",fxaaPSO);cs(L"DeformMain",deformPSO);cs(L"DeformBoundsMain",deformBoundsPSO);cs(L"HotDataMain",hotDataPSO);cs(L"RayBuildMain",rayBuildPSO);cs(L"PtlasPackMain",ptlasPackPSO);cs(L"RayMapFillMain",rayMapFillPSO);
        // Prepare the cut PSOs at scene startup, never on the first VR trigger.
        EnsureCutPipelines();
        ContinentalPipelines(views);
        if(!membranePSO)cs(L"BuildMembraneField",membranePSO);
        if(!debrisResetPSO)cs(L"ResetDebris",debrisResetPSO);
        if(!debrisBuildPSO)cs(L"BuildDebris",debrisBuildPSO);
        if(vrsImage.resource&&!vrsPSO)cs(L"BuildShadingRateImage",vrsPSO);
        if(library&&persistentCache){SIZE_T size=library->GetSerializedSize();std::vector<std::byte> data(size);if(SUCCEEDED(library->Serialize(data.data(),size))){wchar_t suffix[40];swprintf_s(suffix,L".%lu.tmp",GetCurrentProcessId());auto temporary=cachePath+suffix;FILE* file=nullptr;_wfopen_s(&file,temporary.c_str(),L"wb");if(file){bool ok=fwrite(&cacheIdentity,1,sizeof(cacheIdentity),file)==sizeof(cacheIdentity)&&fwrite(data.data(),1,size,file)==size;ok=fclose(file)==0&&ok;if(ok)MoveFileExW(temporary.c_str(),cachePath.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH);else DeleteFileW(temporary.c_str());}}}

    }

    void Graphics::Impl::Initialize(const XrGraphicsRequirementsD3D12KHR& req){
        Hr(CreateDXGIFactory2(0,IID_PPV_ARGS(&factory)),"DXGI factory");
        for(UINT i=0;;i++){ComPtr<IDXGIAdapter1> a;if(factory->EnumAdapters1(i,&a)==DXGI_ERROR_NOT_FOUND)break;DXGI_ADAPTER_DESC1 d;a->GetDesc1(&d);if(d.AdapterLuid.HighPart==req.adapterLuid.HighPart&&d.AdapterLuid.LowPart==req.adapterLuid.LowPart){Hr(a.As(&adapter),"DXGI VRAM adapter");break;}}
        if(!adapter)Fail("OpenXR GPU adapter");InitializeDevice();
    }
    void Graphics::Impl::InitializeDesktop(){
        Hr(CreateDXGIFactory2(0,IID_PPV_ARGS(&factory)),"DXGI factory");
        for(UINT i=0;;++i){ComPtr<IDXGIAdapter1> candidate;HRESULT result=factory->EnumAdapterByGpuPreference(i,DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE,IID_PPV_ARGS(&candidate));if(result==DXGI_ERROR_NOT_FOUND)break;Hr(result,"DXGI GPU adapter");DXGI_ADAPTER_DESC1 desc{};Hr(candidate->GetDesc1(&desc),"DXGI GPU description");if(!(desc.Flags&DXGI_ADAPTER_FLAG_SOFTWARE)){Hr(candidate.As(&adapter),"DXGI GPU adapter");break;}}
        if(!adapter)Fail("No hardware DXGI adapter");InitializeDevice();
    }
    void Graphics::Impl::InitializeDevice(){
        wchar_t serMode[8]{};
        solarRayGenRequested=GetEnvironmentVariableW(L"OASIS_SER_ARCH",serMode,DWORD(std::size(serMode)))==1u&&serMode[0]==L'1';
        wchar_t depthMode[16]{};
        const auto depthModeLength=GetEnvironmentVariableW(L"OASIS_DEPTH_MODE",depthMode,DWORD(std::size(depthMode)));
        if(depthModeLength&&depthModeLength<std::size(depthMode)){
            depthBaselineRequested=lstrcmpiW(depthMode,L"baseline")==0;
            depthHybridRequested=lstrcmpiW(depthMode,L"hybrid")==0;
        }
        wchar_t visibilityMode[32]{};
        const auto visibilityLength=GetEnvironmentVariableW(L"OASIS_VISIBILITY_DIAG",visibilityMode,DWORD(std::size(visibilityMode)));
        if(visibilityLength){
            if(visibilityLength>=std::size(visibilityMode))Fail("Invalid OASIS_VISIBILITY_DIAG");
            if(lstrcmpiW(visibilityMode,L"tile")==0)visibilityDiagnosticMask=1u;
            else if(lstrcmpiW(visibilityMode,L"instance-frustum")==0)visibilityDiagnosticMask=2u;
            else if(lstrcmpiW(visibilityMode,L"instance-hiz")==0)visibilityDiagnosticMask=4u;
            else if(lstrcmpiW(visibilityMode,L"meshlet-frustum")==0)visibilityDiagnosticMask=8u;
            else if(lstrcmpiW(visibilityMode,L"meshlet-hiz")==0)visibilityDiagnosticMask=16u;
            else if(lstrcmpiW(visibilityMode,L"freeze-mg2")==0)visibilityDiagnosticMask=32u;
            else if(lstrcmpiW(visibilityMode,L"off")!=0)Fail("Invalid OASIS_VISIBILITY_DIAG");
        }
        EnableClusterPreview();
        ComPtr<ID3D12DeviceRemovedExtendedDataSettings> dredSettings;
        if(SUCCEEDED(D3D12GetDebugInterface(IID_PPV_ARGS(&dredSettings)))){
            dredSettings->SetAutoBreadcrumbsEnablement(D3D12_DRED_ENABLEMENT_FORCED_ON);
            dredSettings->SetPageFaultEnablement(D3D12_DRED_ENABLEMENT_FORCED_ON);
            DiagnosticLine("dred_enabled=1\r\n");
        }else DiagnosticLine("dred_enabled=0\r\n");
        Hr(D3D12CreateDevice(adapter.Get(),D3D_FEATURE_LEVEL_12_2,IID_PPV_ARGS(&device)),"D3D12 feature level 12_2");D3D12_FEATURE_DATA_SHADER_MODEL sm{D3D_SHADER_MODEL_6_9};Hr(device->CheckFeatureSupport(D3D12_FEATURE_SHADER_MODEL,&sm,sizeof(sm)),"Shader Model 6.9");if(sm.HighestShaderModel<D3D_SHADER_MODEL_6_9)Fail("Shader Model 6.9 required for solar OMM");D3D12_FEATURE_DATA_D3D12_OPTIONS3 o3{};D3D12_FEATURE_DATA_D3D12_OPTIONS5 o5{};D3D12_FEATURE_DATA_D3D12_OPTIONS7 o7{};D3D12_FEATURE_DATA_D3D12_OPTIONS12 o12{};Hr(device->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS3,&o3,sizeof(o3)),"view instancing");Hr(device->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS5,&o5,sizeof(o5)),"DXR");Hr(device->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS7,&o7,sizeof(o7)),"mesh shaders");Hr(device->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS12,&o12,sizeof(o12)),"enhanced barriers");if(o3.ViewInstancingTier<D3D12_VIEW_INSTANCING_TIER_1||o5.RaytracingTier<D3D12_RAYTRACING_TIER_1_2||o7.MeshShaderTier==D3D12_MESH_SHADER_TIER_NOT_SUPPORTED||!o12.EnhancedBarriersSupported)Fail("DXR 1.2, mesh shaders, enhanced barriers required");residency.Initialize(device.Get(),adapter.Get());vramCache.Initialize(device.Get(),residency);QueueInit(direct,D3D12_COMMAND_LIST_TYPE_DIRECT);QueueInit(compute,D3D12_COMMAND_LIST_TYPE_COMPUTE);QueueInit(copy,D3D12_COMMAND_LIST_TYPE_COPY);direct.queue->SetName(L"OASIS.Direct");compute.queue->SetName(L"OASIS.Compute");copy.queue->SetName(L"OASIS.Copy");passGraph.Initialize(copy,compute,direct);CommandsInit(startup,D3D12_COMMAND_LIST_TYPE_DIRECT);
        D3D12_FEATURE_DATA_D3D12_OPTIONS6 shadingRate{};
        D3D12_FEATURE_DATA_FORMAT_SUPPORT vrsFormat{};
        vrsFormat.Format=DXGI_FORMAT_R8_UINT;
        if(SUCCEEDED(device->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS6,
                         &shadingRate,sizeof(shadingRate)))&&
           shadingRate.VariableShadingRateTier>=D3D12_VARIABLE_SHADING_RATE_TIER_2&&
           SUCCEEDED(device->CheckFeatureSupport(D3D12_FEATURE_FORMAT_SUPPORT,
                         &vrsFormat,sizeof(vrsFormat)))&&
           (vrsFormat.Support2&D3D12_FORMAT_SUPPORT2_UAV_TYPED_STORE))
            vrsTileSize=shadingRate.ShadingRateImageTileSize;
        auto heap=[&](D3D12_DESCRIPTOR_HEAP_TYPE type,UINT count,bool visible,ComPtr<ID3D12DescriptorHeap>& out){D3D12_DESCRIPTOR_HEAP_DESC h{};h.Type=type;h.NumDescriptors=count;h.Flags=visible?D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE:D3D12_DESCRIPTOR_HEAP_FLAG_NONE;Hr(device->CreateDescriptorHeap(&h,IID_PPV_ARGS(&out)),"descriptor heap");};heap(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV,DescriptorCapacity,true,descriptors);heap(D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER,1024,true,samplers);heap(D3D12_DESCRIPTOR_HEAP_TYPE_RTV,64,false,rtvs);heap(D3D12_DESCRIPTOR_HEAP_TYPE_DSV,64,false,dsvs);descriptorStride=device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);rtvStride=device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);dsvStride=device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_DSV);D3D12_SAMPLER_DESC s{};s.Filter=D3D12_FILTER_ANISOTROPIC;s.AddressU=s.AddressV=s.AddressW=D3D12_TEXTURE_ADDRESS_MODE_WRAP;s.MaxAnisotropy=16;s.ComparisonFunc=D3D12_COMPARISON_FUNC_ALWAYS;s.MaxLOD=D3D12_FLOAT32_MAX;auto sh=samplers->GetCPUDescriptorHandleForHeapStart();device->CreateSampler(&s,sh);sh.ptr+=device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER);s.Filter=D3D12_FILTER_COMPARISON_MIN_MAG_LINEAR_MIP_POINT;s.ComparisonFunc=D3D12_COMPARISON_FUNC_GREATER_EQUAL;s.AddressU=s.AddressV=s.AddressW=D3D12_TEXTURE_ADDRESS_MODE_CLAMP;device->CreateSampler(&s,sh);sh.ptr+=device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER);s.Filter=D3D12_FILTER_MIN_MAG_LINEAR_MIP_POINT;s.ComparisonFunc=D3D12_COMPARISON_FUNC_ALWAYS;device->CreateSampler(&s,sh);
        D3D12_ROOT_PARAMETER1 params[2]{};params[0].ParameterType=D3D12_ROOT_PARAMETER_TYPE_CBV;params[0].Descriptor.ShaderRegister=0;params[0].Descriptor.Flags=D3D12_ROOT_DESCRIPTOR_FLAG_DATA_STATIC_WHILE_SET_AT_EXECUTE;params[1].ParameterType=D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;params[1].Constants={1,0,5};D3D12_VERSIONED_ROOT_SIGNATURE_DESC rs{};rs.Version=D3D_ROOT_SIGNATURE_VERSION_1_1;rs.Desc_1_1.NumParameters=2;rs.Desc_1_1.pParameters=params;rs.Desc_1_1.Flags=D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT|D3D12_ROOT_SIGNATURE_FLAG_CBV_SRV_UAV_HEAP_DIRECTLY_INDEXED|D3D12_ROOT_SIGNATURE_FLAG_SAMPLER_HEAP_DIRECTLY_INDEXED;ComPtr<ID3DBlob> blob;Hr(D3D12SerializeVersionedRootSignature(&rs,&blob,nullptr),"Root Signature 1.1");Hr(device->CreateRootSignature(0,blob->GetBufferPointer(),blob->GetBufferSize(),IID_PPV_ARGS(&root)),"root signature");rootHash=HashMemory(blob->GetBufferPointer(),blob->GetBufferSize());abiHash=HashMemory(OASIS_PIPELINE_CACHE_KEY,strlen(OASIS_PIPELINE_CACHE_KEY));D3D12_INDIRECT_ARGUMENT_DESC args[2]{};args[0].Type=D3D12_INDIRECT_ARGUMENT_TYPE_CONSTANT;args[0].Constant.RootParameterIndex=1;args[0].Constant.Num32BitValuesToSet=1;args[1].Type=D3D12_INDIRECT_ARGUMENT_TYPE_DISPATCH_MESH;D3D12_COMMAND_SIGNATURE_DESC cs{};cs.ByteStride=16;cs.NumArgumentDescs=2;cs.pArgumentDescs=args;Hr(device->CreateCommandSignature(&cs,root.Get(),IID_PPV_ARGS(&indirect)),"mesh indirect signature");
         // Stable block ID and triangle count ride together in an indirect
         // record. passIndex remains intact for shadow rendering.
         D3D12_INDIRECT_ARGUMENT_DESC cutArgs[3]{};
         cutArgs[0].Type=D3D12_INDIRECT_ARGUMENT_TYPE_CONSTANT;
         cutArgs[0].Constant.RootParameterIndex=1;
         cutArgs[0].Constant.DestOffsetIn32BitValues=0;
         cutArgs[0].Constant.Num32BitValuesToSet=1;
         cutArgs[1].Type=D3D12_INDIRECT_ARGUMENT_TYPE_CONSTANT;
         cutArgs[1].Constant.RootParameterIndex=1;
         cutArgs[1].Constant.DestOffsetIn32BitValues=2;
         cutArgs[1].Constant.Num32BitValuesToSet=1;
         cutArgs[2].Type=D3D12_INDIRECT_ARGUMENT_TYPE_DISPATCH_MESH;
         D3D12_COMMAND_SIGNATURE_DESC cutSignature{};
         cutSignature.ByteStride=20;
         cutSignature.NumArgumentDescs=3;
         cutSignature.pArgumentDescs=cutArgs;
         Hr(device->CreateCommandSignature(&cutSignature,root.Get(),
            IID_PPV_ARGS(&cutBlockIndirect)),"cut block indirect signature");D3D12_INDIRECT_ARGUMENT_DESC dispatchArg{};dispatchArg.Type=D3D12_INDIRECT_ARGUMENT_TYPE_DISPATCH;D3D12_COMMAND_SIGNATURE_DESC dispatchDesc{};dispatchDesc.ByteStride=sizeof(D3D12_DISPATCH_ARGUMENTS);dispatchDesc.NumArgumentDescs=1;dispatchDesc.pArgumentDescs=&dispatchArg;Hr(device->CreateCommandSignature(&dispatchDesc,nullptr,IID_PPV_ARGS(&dispatchIndirect)),"compute dispatch indirect signature");
        D3D12_INDIRECT_ARGUMENT_DESC debrisArg{};
        debrisArg.Type=D3D12_INDIRECT_ARGUMENT_TYPE_DRAW;
        const D3D12_COMMAND_SIGNATURE_DESC debrisSignature{
            sizeof(D3D12_DRAW_ARGUMENTS),1,&debrisArg,0};
        Hr(device->CreateCommandSignature(&debrisSignature,nullptr,
            IID_PPV_ARGS(&debrisDrawSignature)),"debris draw indirect signature");
        DXGI_ADAPTER_DESC desc{};Hr(adapter->GetDesc(&desc),"cache GPU identity");LARGE_INTEGER driver{};persistentCache=SUCCEEDED(adapter->CheckInterfaceSupport(__uuidof(IDXGIDevice),&driver));cacheIdentity.vendor=desc.VendorId;cacheIdentity.device=desc.DeviceId;cacheIdentity.subsystem=desc.SubSysId;cacheIdentity.revision=desc.Revision;cacheIdentity.driverHigh=uint32_t(driver.HighPart);cacheIdentity.driverLow=driver.LowPart;cacheIdentity.root=rootHash;cacheIdentity.abi=abiHash;
        wchar_t folder[MAX_PATH];if(FAILED(SHGetFolderPathW(nullptr,CSIDL_LOCAL_APPDATA,nullptr,0,folder)))Fail("cache directory");std::wstring dir=folder;dir+=L"\\OASIS_D3D12";CreateDirectoryW(dir.c_str(),nullptr);wchar_t name[80];swprintf_s(name,L"\\pipelines_%016llx.bin",HashMemory(&cacheIdentity,sizeof(cacheIdentity)));cachePath=dir+name;
        FILE* cache=nullptr;if(persistentCache)_wfopen_s(&cache,cachePath.c_str(),L"rb");if(cache){CacheHeader header{};bool valid=fread(&header,1,sizeof(header),cache)==sizeof(header)&&memcmp(&header,&cacheIdentity,sizeof(header))==0;if(valid){_fseeki64(cache,0,SEEK_END);auto n=_ftelli64(cache)-int64_t(sizeof(header));_fseeki64(cache,sizeof(header),SEEK_SET);if(n>0&&n<128*1024*1024){cacheBlob.resize(size_t(n));if(fread(cacheBlob.data(),1,cacheBlob.size(),cache)!=cacheBlob.size())cacheBlob.clear();}}fclose(cache);}
        if(FAILED(device->CreatePipelineLibrary(cacheBlob.empty()?nullptr:cacheBlob.data(),cacheBlob.size(),IID_PPV_ARGS(&library)))){cacheBlob.clear();device->CreatePipelineLibrary(nullptr,0,IID_PPV_ARGS(&library));}
        std::atomic_store_explicit(&uploadGeneration,NewUploadGeneration(UploadChunk),std::memory_order_release);managedMemory.Initialize(device.Get(),residency,*this,this,[](void* context,ID3D12Resource* resource){static_cast<Impl*>(context)->passGraph.Forget(resource);});CollectManaged();domainServicesReady=true;for(auto* domain:domainRegistry)domain->Initialize(*this);
    }

    GpuCacheKey Graphics::Impl::StaticBlasKey(uint32_t mesh) {
        if(mesh>=meshes.ranges.size())Fail("BLAS cache mesh index");
        const auto& range=meshes.ranges[mesh];
        if(uint64_t(range.firstIndex)+range.indexCount>meshes.indices.size())Fail("BLAS index range");
        uint64_t hash=HashMemory(&range.firstIndex,sizeof(range.firstIndex));
        hash=HashMemory(&range.indexCount,sizeof(range.indexCount),hash);
        for(uint32_t i=0;i<range.indexCount;++i){
            const uint32_t index=meshes.indices[range.firstIndex+i];
            if(index>=meshes.vertices.size())Fail("BLAS vertex index");
            hash=HashMemory(&index,sizeof(index),hash);
            hash=HashMemory(&meshes.vertices[index].position,sizeof(meshes.vertices[index].position),hash);
        }
        uint64_t generation=HashMemory(&abiHash,sizeof(abiHash),hash);if(!hash)hash=1;if(!generation)generation=1;return {hash,generation,CacheStaticBlas};
    }

    const RuntimeMeshPage* Graphics::Impl::RuntimePage(uint32_t mesh)const{
        if(runtimeMeshPages.empty()||mesh<runtimeMeshPages.front().mesh)return nullptr;
        const auto index=mesh-runtimeMeshPages.front().mesh;
        return index<runtimeMeshPages.size()&&runtimeMeshPages[index].mesh==mesh?&runtimeMeshPages[index]:nullptr;
    }

    void Graphics::Impl::AllocateRuntimeBlas(){
        runtimeMeshUploads.resize(runtimeMeshPages.size());
        blas.resize(meshes.ranges.size());
        for(const auto& page:runtimeMeshPages){
            const auto& range=meshes.ranges[page.mesh];
            D3D12_RAYTRACING_GEOMETRY_DESC g{};
            g.Type=D3D12_RAYTRACING_GEOMETRY_TYPE_TRIANGLES;
            g.Flags=D3D12_RAYTRACING_GEOMETRY_FLAG_OPAQUE;
            // Runtime pages contain sequential triangle-soup vertices. DXR
            // must not describe the entire continental vertex buffer for
            // every tiny edit. Raster indices remain global and unchanged.
            g.Triangles.VertexBuffer.StartAddress=vertices->GetGPUVirtualAddress()+UINT64(range.firstVertex)*sizeof(Vertex);
            g.Triangles.VertexBuffer.StrideInBytes=sizeof(Vertex);
            g.Triangles.VertexCount=page.triangleCapacity*3u;
            g.Triangles.VertexFormat=DXGI_FORMAT_R32G32B32_FLOAT;
            g.Triangles.IndexFormat=DXGI_FORMAT_UNKNOWN;
            D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_INPUTS in{};
            in.Type=D3D12_RAYTRACING_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL;
            in.Flags=D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_PREFER_FAST_TRACE;
            in.NumDescs=1;in.DescsLayout=D3D12_ELEMENTS_LAYOUT_ARRAY;in.pGeometryDescs=&g;
            D3D12_RAYTRACING_ACCELERATION_STRUCTURE_PREBUILD_INFO info{};
            device->GetRaytracingAccelerationStructurePrebuildInfo(&in,&info);
            if(!info.ResultDataMaxSizeInBytes||!info.ScratchDataSizeInBytes)Fail("runtime BLAS capacity");
            runtimeMeshUploads[page.mesh-runtimeMeshPages.front().mesh].scratchBytes=info.ScratchDataSizeInBytes;
            blas[page.mesh]=Temporary(Buffer(info.ResultDataMaxSizeInBytes,D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS),
                D3D12_RESOURCE_STATE_RAYTRACING_ACCELERATION_STRUCTURE);
        }
    }

    void Graphics::Impl::BuildBLAS(){
        const uint32_t meshCount=uint32_t(meshes.ranges.size());
        blas.resize(meshCount);
        if(!meshCount)return;
        constexpr auto uav=D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
        constexpr auto asState=D3D12_RESOURCE_STATE_RAYTRACING_ACCELERATION_STRUCTURE;
        constexpr auto scratchState=D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
        struct Job {
            uint32_t mesh{};
            GpuCacheKey key{};
            UINT64 result{},scratch{},resultAllocation{},scratchAllocation{};
        };
        const auto allocation=[&](UINT64 bytes){
            const auto desc=Buffer(bytes,uav);
            const auto info=device->GetResourceAllocationInfo(0,1,&desc);
            if(!info.SizeInBytes||info.SizeInBytes==UINT64_MAX)Fail("Static BLAS allocation size");
            return info.SizeInBytes;
        };
        const auto describe=[&](uint32_t i,D3D12_RAYTRACING_GEOMETRY_DESC& geometry){
            const auto& range=meshes.ranges[i];
            geometry={};
            geometry.Type=D3D12_RAYTRACING_GEOMETRY_TYPE_TRIANGLES;
            geometry.Flags=D3D12_RAYTRACING_GEOMETRY_FLAG_OPAQUE;
            geometry.Triangles.VertexBuffer.StartAddress=vertices->GetGPUVirtualAddress();
            geometry.Triangles.VertexBuffer.StrideInBytes=sizeof(Vertex);
            geometry.Triangles.VertexCount=uint32_t(meshes.vertices.size());
            geometry.Triangles.VertexFormat=DXGI_FORMAT_R32G32B32_FLOAT;
            geometry.Triangles.IndexBuffer=indices->GetGPUVirtualAddress()+UINT64(range.firstIndex)*4u;
            geometry.Triangles.IndexCount=range.indexCount;
            geometry.Triangles.IndexFormat=DXGI_FORMAT_R32_UINT;
            D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_INPUTS input{};
            input.Type=D3D12_RAYTRACING_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL;
            input.Flags=D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_ALLOW_COMPACTION|
                D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_PREFER_FAST_TRACE;
            input.NumDescs=1;input.DescsLayout=D3D12_ELEMENTS_LAYOUT_ARRAY;
            input.pGeometryDescs=&geometry;
            return input;
        };
        std::vector<Job> jobs; jobs.reserve(meshCount);
        for(uint32_t i=0;i<meshCount;++i){
            if(RuntimePage(i)||blas[i]||(VegetationPark&&!meshes.ranges[i].indexCount))continue;
            const auto key=StaticBlasKey(i);
            const auto hit=vramCache.AcquireExisting(key,true);
            if(hit){blas[i]=hit.resource;continue;}
            D3D12_RAYTRACING_GEOMETRY_DESC geometry{};
            const auto input=describe(i,geometry);
            D3D12_RAYTRACING_ACCELERATION_STRUCTURE_PREBUILD_INFO info{};
            device->GetRaytracingAccelerationStructurePrebuildInfo(&input,&info);
            if(!info.ResultDataMaxSizeInBytes)Fail("Static BLAS prebuild size");
            const auto scratchBytes=std::max<UINT64>(info.ScratchDataSizeInBytes,256u);
            jobs.push_back({i,key,info.ResultDataMaxSizeInBytes,scratchBytes,
                allocation(info.ResultDataMaxSizeInBytes),allocation(scratchBytes)});
        }
        if(jobs.empty())return;
        vramCache.RequireActive();
        if(!residency.Prepare(direct.fence->GetCompletedValue(),managedMemory.Budget().headroom))
            Fail("Static BLAS build exceeds available VRAM budget");
        residency.Wait(direct.queue.Get());

        // Partition only the construction work, not the scene. Budget for
        // the larger of the two peaks: build (results + one max scratch +
        // size buffer), or compact (old and new results). All arithmetic
        // uses allocation sizes, including placement alignment.
        for(size_t first=0;first<jobs.size();){
            residency.RefreshBudget();
            const UINT64 target=residency.Budget(); // advisory batch sizing only
            const UINT64 available=target>residency.Used()?target-residency.Used():0u;
            size_t count=0;
            UINT64 results=0,maxScratch=0;
            for(size_t i=first;i<jobs.size();++i){
                const auto& job=jobs[i];
                if(job.resultAllocation>UINT64_MAX-results)break;
                const UINT64 next=results+job.resultAllocation;
                const UINT64 nextScratch=std::max(maxScratch,job.scratchAllocation);
                const UINT64 sizeBytes=allocation(UINT64(count+1u)*sizeof(UINT64));
                // Subtractions avoid overflowing the peak expression.
                const bool fits=next<=available/2u&&next<=available&&
                    nextScratch<=available-next&&sizeBytes<=available-next-nextScratch;
                if(!fits&&count)break;
                ++count;results=next;maxScratch=nextScratch;
                // A single build can still fit after cache eviction or
                // compact to substantially less than its prebuild maximum.
                if(!fits)break;
            }
            if(!count)Fail("Static BLAS batch capacity");
            ComPtr<ID3D12Resource> scratch,sizes;
            std::vector<ComPtr<ID3D12Resource>> uncompacted;
            for(;;){
                UINT64 scratchBytes=0;
                for(size_t n=0;n<count;++n)scratchBytes=std::max(scratchBytes,jobs[first+n].scratch);
                const bool required=count==1u;
                scratch=Temporary(Buffer(scratchBytes,uav),scratchState,required);
                if(scratch)sizes=Temporary(Buffer(UINT64(count)*sizeof(UINT64),uav),scratchState,required);
                uncompacted.clear();
                if(scratch&&sizes){
                    uncompacted.reserve(count);
                    for(size_t n=0;n<count;++n){
                        auto resource=Temporary(Buffer(jobs[first+n].result,uav),asState,required);
                        if(!resource)break;
                        uncompacted.push_back(std::move(resource));
                    }
                }
                if(uncompacted.size()==count)break;
                // The budget can change since preflight. Nothing has been
                // submitted; release this attempt and shrink only the batch.
                uncompacted.clear();scratch.Reset();sizes.Reset();
                if(count==1u)Fail("Static BLAS single build allocation");
                count=std::max<size_t>(1u,count/2u);
            }
            const UINT64 sizeBytes=UINT64(count)*sizeof(UINT64);
            auto readback=Host(sizeBytes,D3D12_HEAP_TYPE_READBACK);
            startup.Reset();
            for(size_t n=0;n<count;++n){
                D3D12_RAYTRACING_GEOMETRY_DESC geometry{};
                D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_DESC build{};
                build.Inputs=describe(jobs[first+n].mesh,geometry);
                build.DestAccelerationStructureData=uncompacted[n]->GetGPUVirtualAddress();
                build.ScratchAccelerationStructureData=scratch->GetGPUVirtualAddress();
                D3D12_RAYTRACING_ACCELERATION_STRUCTURE_POSTBUILD_INFO_DESC compact{};
                compact.DestBuffer=sizes->GetGPUVirtualAddress()+UINT64(n)*sizeof(UINT64);
                compact.InfoType=D3D12_RAYTRACING_ACCELERATION_STRUCTURE_POSTBUILD_INFO_COMPACTED_SIZE;
                if(n){
                    BBarrier(startup.list.Get(),scratch.Get(),D3D12_BARRIER_SYNC_ALL,D3D12_BARRIER_SYNC_ALL,
                        D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS);
                    BBarrier(startup.list.Get(),sizes.Get(),D3D12_BARRIER_SYNC_ALL,D3D12_BARRIER_SYNC_ALL,
                        D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,D3D12_BARRIER_ACCESS_UNORDERED_ACCESS);
                }
                startup.list->BuildRaytracingAccelerationStructure(&build,1,&compact);
                BBarrier(startup.list.Get(),uncompacted[n].Get(),
                    D3D12_BARRIER_SYNC_BUILD_RAYTRACING_ACCELERATION_STRUCTURE,
                    D3D12_BARRIER_SYNC_COPY_RAYTRACING_ACCELERATION_STRUCTURE,
                    D3D12_BARRIER_ACCESS_RAYTRACING_ACCELERATION_STRUCTURE_WRITE,
                    D3D12_BARRIER_ACCESS_RAYTRACING_ACCELERATION_STRUCTURE_READ);
            }
            BBarrier(startup.list.Get(),sizes.Get(),D3D12_BARRIER_SYNC_ALL,D3D12_BARRIER_SYNC_COPY,
                D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,D3D12_BARRIER_ACCESS_COPY_SOURCE);
            startup.list->CopyBufferRegion(readback.Get(),0,sizes.Get(),0,sizeBytes);
            startup.Submit(direct);WaitStartup(direct);residency.Submitted(direct.serial);
            // The build fence owns these allocations, not the compaction fence.
            scratch.Reset();sizes.Reset();
            UINT64* mapped=nullptr;
            const D3D12_RANGE range{0,SIZE_T(sizeBytes)},written{0,0};
            Hr(readback->Map(0,&range,reinterpret_cast<void**>(&mapped)),"BLAS compact sizes");
            std::vector<UINT64> compactedSizes(mapped,mapped+count);
            readback->Unmap(0,&written);readback.Reset();

            startup.Reset();
            size_t committed=0,recorded=0;
            const auto flushCompact=[&]{
                if(committed==recorded)return;
                startup.Submit(direct);WaitStartup(direct);
                for(size_t n=committed;n<recorded;++n){
                    vramCache.Commit(blas[jobs[first+n].mesh].Get());
                    uncompacted[n].Reset();
                }
                residency.Submitted(direct.serial);
                committed=recorded;
                startup.Reset();
            };
            for(size_t n=0;n<count;++n){
                const auto& job=jobs[first+n];
                if(!compactedSizes[n]||compactedSizes[n]>job.result)Fail("Static BLAS compact size");
                const auto desc=Buffer(compactedSizes[n],uav);
                const auto acquire=[&]{
                    return vramCache.Acquire(job.key,desc,asState,true,CompletedFences(),
                        managedMemory.Budget().headroom,L"Cached static BLAS");
                };
                auto cached=acquire();
                if(!cached){
                    // A changed budget may require reclaiming already copied
                    // sources before admitting the next compact result.
                    flushCompact();
                    cached=acquire();
                }
                if(!cached||cached.reused)Fail("Static BLAS compact allocation");
                blas[job.mesh]=cached.resource;
                startup.list->CopyRaytracingAccelerationStructure(blas[job.mesh]->GetGPUVirtualAddress(),
                    uncompacted[n]->GetGPUVirtualAddress(),D3D12_RAYTRACING_ACCELERATION_STRUCTURE_COPY_MODE_COMPACT);
                BBarrier(startup.list.Get(),blas[job.mesh].Get(),
                    D3D12_BARRIER_SYNC_COPY_RAYTRACING_ACCELERATION_STRUCTURE,
                    D3D12_BARRIER_SYNC_BUILD_RAYTRACING_ACCELERATION_STRUCTURE|D3D12_BARRIER_SYNC_RAYTRACING,
                    D3D12_BARRIER_ACCESS_RAYTRACING_ACCELERATION_STRUCTURE_WRITE,
                    D3D12_BARRIER_ACCESS_RAYTRACING_ACCELERATION_STRUCTURE_READ);
                ++recorded;
            }
            flushCompact();
            startup.Close(); // leave the list closed for the next startup user
            first+=count;
        }
    }

    void Graphics::Impl::ResetSceneResources(){
        ResetForest();
        cutPipelines={};
        active=nullptr;sceneLoaded=false;historyReady=false;sceneTimeOrigin=0;sceneTimeOriginValid=false;shadowCache={};
        ResetCutResources();
        sphereObjectOffsets.clear();
        nativeSphere=renderSphere=0u;
        ResetDlss();
        ResetPhosphorOrbit();
        dlssPresentPSO.Reset();
        auto release=[&](DescriptorHandle& handle){if(handle.Valid())ReleaseDescriptor(handle);};
        auto resetResource=[&](auto& resource){passGraph.Forget(resource.Get());resource.Reset();};
        auto releaseCached=[&](auto& resource){if(!resource)return;passGraph.Forget(resource.Get());vramCache.Release(resource.Get(),SubmittedFences());resource.Reset();};
        for(auto& targets:parkedTargets){
            for(auto* handle:{&targets.depthSRV,&targets.hdrResolvedSRV,&targets.hdrResolvedUAV,&targets.reflectionsResolvedSRV})
                release(*handle);
            for(auto* target:{&targets.hdr,&targets.reflections,&targets.depth,&targets.hdrResolved,&targets.reflectionsResolved})
                resetResource(target->resource);
            targets={};
        }
        for(auto& film:sphereMembranes){
            for(auto* handle:{&film.eventSRV,&film.eventUAV,&film.fieldSRV,&film.fieldUAV})
                release(*handle);
            if(film.events)resetResource(film.events);
            if(film.field.resource)resetResource(film.field.resource);
            film={};
        }
        for(auto& drops:sphereDebris){
            for(auto* handle:{&drops.eventSRV,&drops.eventUAV,&drops.floorSRV,&drops.floorUAV,&drops.argsUAV})
                release(*handle);
            if(drops.events)resetResource(drops.events);
            if(drops.floor)resetResource(drops.floor);
            if(drops.drawArgs)resetResource(drops.drawArgs);
            drops={};
        }
        for(uint32_t i=0;i<solarHistory.size();++i){
            release(solarHistorySRV[i]);release(solarHistoryUAV[i]);
            resetResource(solarHistory[i].resource);solarHistory[i]={};
        }
        solarHistoryValid=false;
        release(solarReceiversSRV);resetResource(solarReceivers.resource);solarReceivers={};
        solarReceiversRTV=Invalid;solarDepthPSO.Reset();solarDepthSeedPSO.Reset();
        release(solarSpatialUAV);resetResource(solarSpatial);
        release(solarTileWorkSRV);release(solarTileWorkUAV);resetResource(solarTileWork);
        release(vrsImageUAV);
        resetResource(vrsImage.resource);
        vrsImage={};
        vrsImageReady=false;
        for(auto& texture:textures){release(texture.descriptor);releaseCached(texture.resource);}
        if(officeVgaResidency!=Invalid){
            residency.SetCompleted(CompletedFences());residency.Remove(officeVgaResidency);
        }
        officeVga={};officeVgaResidency=Invalid;officeVgaPending.clear();officeVgaLast.clear();
        forestFogTexture=Invalid;forestFogBounds={};forestFogHeight={};
        forestSpomNormal.fill(Invalid);forestSpomHeight.fill(Invalid);
        forestSpomHero={};forestSpomBlend={};forestSpomTick=0;
        textures.clear();surfaceData.clear();baseSurfaceData.clear();materialSlots.clear();materialSurfacesBySlot.clear();staticOpaqueOrder.clear();shadowSurfaceRevision.clear();dirtySurfaces.clear();release(aaSourceArraySrv);aaSource={};aaSourceLease.reset();visibleMaterialBits.clear();materialResidencyOffsets.clear();materialResidencyPages.clear();residencyPageSeen.clear();requiredResidencyPages.clear();residencyPageGeneration=1;
        for(auto* handle:{&skinSRV,&morphSRV,&indicesSRV,&verticesSRV,&meshletsSRV,&remapSRV,&trianglesSRV,&rangesSRV,&materialsSRV,&deformationsSRV,&triangleSolidsSRV,&triangleSolidsUAV})release(*handle);
        release(nativeMeshletBoundsSRV);resetResource(nativeMeshletBounds);
        release(nativeCameraBoxesSRV);resetResource(nativeCameraBoxes);
        release(buildingCameraBoxesSRV);resetResource(buildingCameraBoxes);
        for(auto& handle:geometryUAVs)release(handle);
        releaseCached(vertices);releaseCached(indices);releaseCached(meshlets);releaseCached(remap);releaseCached(triangles);releaseCached(ranges);
        writableSceneMeshes=false;releaseCached(materials);releaseCached(deformations);releaseCached(skinVertices);releaseCached(morphVertices);releaseCached(triangleSolids);
        for(auto& page:residentInstancePages){
            release(page.srv);
            passGraph.Forget(page.buffer.Get());
        }
        residentTileGpu.clear();residentInstancePages.clear();retiredResidentSpans.clear();
        releaseCached(residentStaticInstances);sceneCache.Reset();rayScene.Reset();raySlotLeases.clear();raySlotCount=0;staticMaterialBits.clear();staticTransparent.clear();staticDeformedMeshes.clear();staticDeformedRtMeshes.clear();staticReflectionCandidates={};baseLights.clear();baseLightCount=0;
        for(uint32_t i=0;i<blas.size();++i){
            if(RuntimePage(i)||FindFoliageOmm(i))resetResource(blas[i]);else releaseCached(blas[i]);
        }
        runtimeMeshBatch.clear();runtimeMeshBatchOpen=false;runtimeMeshUploads.clear();runtimeMeshPages.clear();
        blas.clear();foliageOmms.clear();dynamicMeshes.clear();meshDynamicIndex.clear();meshes={};animation=SceneAnimation{};visualFrame={};contributions={};soilSpray.clear();
        release(roomProbesSRV);release(roomProbesUAV);
        resetResource(roomProbes);
        roomProbeCapacity=0;
        roomProbeSlots.clear();roomProbeSurfaceRevision.clear();roomProbeCells.clear();
        roomProbeCursor=0;roomProbeNextCellScan=roomProbeLastSchedule=-1.;roomProbeCredits=0.;
        roomProbeWideRevision=roomProbeAllCellsRevision=roomProbeNonresidentRevision=0;
        for(auto& f:frames){
            release(f.ptlasCentersSRV);f.ptlasCenters.Reset();f.ptlasOrigins.clear();
            release(f.soilSpraySRV);f.soilSprayUpload.Reset();f.soilSprayCapacity=0;
            release(f.ptlasWriteUAV);resetResource(f.ptlasWriteArgs);f.ptlasCapacity=0;
            release(f.opticalStatsUAV);resetResource(f.opticalStats);f.opticalStatsReadback.Reset();
            f.opticalSampleFence=f.opticalSampleFrame=0;
            release(f.depthStatsUAV);resetResource(f.depthStats);f.depthStatsReadback.Reset();
            f.depthSampleFence=f.depthSampleFrame=0;
            for(auto* handle:{&f.motionSRV,&f.boneSRV,&f.weightSRV,&f.deformedBoundsSRV,&f.deformedBoundsUAV,&f.dynamicSRV,&f.dynamicUAV,&f.blasAddressesSRV,&f.rayMapSRV,&f.rayMapUAV,&f.opaqueOrderSRV,&f.residentWorkSRV,&f.worldInstanceSRV,&f.worldInstanceUAV,&f.publishedInstanceSRV,&f.instanceRangesSRV,&f.lightsSRV,&f.clusterSRV,&f.clusterUAV,
                &f.clusterIndicesSRV,&f.clusterIndicesUAV,
                &f.clusterGroupCountsSRV,&f.clusterGroupCountsUAV,
                &f.clusterGroupOffsetsSRV,&f.clusterGroupOffsetsUAV,
                &f.clusterDirectionalIndicesSRV,&f.clusterDirectionalIndicesUAV,
                &f.clusterDirectionalCountSRV,&f.clusterDirectionalCountUAV,
                &f.clusterBoundsSRV,&f.clusterBoundsUAV,
                &f.lightBvhNodesSRV,&f.lightBvhNodesUAV,
                &f.lightBvhPairsSRV,&f.lightBvhPairsUAV,
                &f.lightBvhBoundsSRV,&f.lightBvhBoundsUAV})release(*handle);
            resetResource(f.motionBuffer);resetResource(f.boneBuffer);resetResource(f.weightBuffer);resetResource(f.deformedBounds);resetResource(f.dynamicVertices);resetResource(f.dynamicScratch);resetResource(f.blasAddresses);resetResource(f.lights);resetResource(f.clusters);
            f.transferOverflow.clear();f.transferUpload.reset();f.transferBump=0;
            resetResource(f.clusterIndices);resetResource(f.clusterGroupCounts);
            resetResource(f.clusterGroupOffsets);resetResource(f.clusterDirectionalIndices);
            resetResource(f.clusterDirectionalCount);resetResource(f.clusterBounds);
            resetResource(f.lightBvhNodes);resetResource(f.lightBvhPairs);
            resetResource(f.lightBvhBounds);
            f.lightBvhLeaves=f.lightBvhNodeCapacity=f.lightBvhPairCapacity=
                f.lightBvhBoundsCapacity=f.lightBvhSortedCount=0;
            f.lightBvhLastSortFrame=0;
            f.lightBvhSorted=f.lightBvhPendingSort=false;
            f.lightBvhSortSnapshot.clear();
            f.lightCapacity=f.clusterIndexCapacity=f.directionalCapacity=0;
            f.lightData.clear();f.lightCount=0;
            resetResource(f.rayInstanceMap);
            for(auto* h:{&f.cpuVisibility.tileMarksUAV,&f.cpuVisibility.tileMarksSRV,
                &f.cpuVisibility.tilePrefixesUAV,&f.cpuVisibility.tilePrefixesSRV,
                &f.cpuVisibility.tileTotalsUAV,&f.cpuVisibility.tileTotalsSRV,
                &f.cpuVisibility.tileOffsetsUAV,&f.cpuVisibility.tileOffsetsSRV})
                release(*h);
            resetResource(f.cpuVisibility.tileBatchMarks);
            resetResource(f.cpuVisibility.tileBatchPrefixes);
            resetResource(f.cpuVisibility.tileBatchTotals);
            resetResource(f.cpuVisibility.tileBatchOffsets);
            f.cpuVisibility.tileCapacity=f.cpuVisibility.tileBlockCapacity=0;
            resetResource(f.worldInstances);resetResource(f.publishedInstances);
            if(f.instanceRanges&&f.instanceRangeData){f.instanceRanges->Unmap(0,nullptr);f.instanceRangeData=nullptr;}
            f.instanceRanges.Reset();f.instanceRangeCapacity=2;f.worldInstanceCapacity=f.publishedInstanceCapacity=0;
            f.tileTransfers.clear();f.heldTileSources.clear();
            f.snapshotCount=f.residentCount=0;
            f.rayMapSegments.clear();f.committedRayMapSegments.clear();f.dirtyRayMapSegments.clear();
            f.ordinaryRayRanges.clear();f.nextOrdinaryRayRanges.clear();f.orderedOrdinaryRayRanges.clear();f.rayBindingDirty.clear();
            f.rayMapSlots=0;f.rayMapCommitPending=false;
            f.rayMapBuild=false;f.rayMapCapacity=0;f.rayInstanceCount=0;
            f.dynamicBLAS.clear();f.dynamicBlasBuilt.clear();f.dynamicGeometryRevision.clear();f.dynamicBlasRevision.clear();f.pendingDynamicRevision.clear();f.deformationWork.Reset();f.blasWork.Reset();f.dynamicScratchBytes=0;f.lastTlasCount=0;f.tlasBuilt=false;f.transparent.clear();f.transparentCount=0;f.cpuCount=0;f.dynamicCount=0;f.additionalCount=0;f.cpuObjects.clear();f.objects=nullptr;
        }
        descriptorAllocator.Collect(CompletedFences());vramCache.Collect(CompletedFences());
    }

    bool Graphics::Impl::ConfigureSampleTargets(bool fresh){
        auto prepare=[&](const TextureResource& current,DXGI_FORMAT format,UINT samples,
                         D3D12_RESOURCE_FLAGS flags){
            const auto desc=Texture(width,height,format,samples,viewCount,1,flags);
            if(current.resource&&SameResourceDesc(current.resource->GetDesc(),desc))return current.resource;
            if(!fresh)return Temporary(desc,D3D12_RESOURCE_STATE_COMMON,false);
            D3D12_CLEAR_VALUE clear{};
            clear.Format=format==DXGI_FORMAT_R32_TYPELESS?DXGI_FORMAT_D32_FLOAT:format;
            return Placed(desc,D3D12_RESOURCE_STATE_COMMON,
                (flags&(D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET|D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL))?&clear:nullptr);
        };
        const auto colorFormat=DXGI_FORMAT_R16G16B16A16_FLOAT;
        const bool hasScene=!meshes.ranges.empty(), multisampled=MsaaSamples>1u;
        const auto colorFlags=multisampled?D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET:
            D3D12_RESOURCE_FLAGS(D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET|D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS);
        auto color=prepare(hdr,colorFormat,MsaaSamples,colorFlags);
        auto z=prepare(depth,DXGI_FORMAT_R32_TYPELESS,MsaaSamples,D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL);
        if(!color||!z)return false;
        ComPtr<ID3D12Resource> reflect,resolved,resolvedReflect;
        if(hasScene){
            reflect=prepare(reflections,colorFormat,MsaaSamples,D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET);
            if(!reflect)return false;
        }
        if(multisampled){
            resolved=prepare(hdrResolved,colorFormat,1,D3D12_RESOURCE_FLAGS(
                D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS|D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET));
            if(!resolved)return false;
            if(hasScene){
                resolvedReflect=prepare(reflectionsResolved,colorFormat,1,D3D12_RESOURCE_FLAG_NONE);
                if(!resolvedReflect)return false;
            }
        }

        auto install=[&](TextureResource& target,ComPtr<ID3D12Resource> resource){
            if(target.resource.Get()==resource.Get())return;
            passGraph.Forget(target.resource.Get());
            target.resource=std::move(resource);
            target.layout=D3D12_BARRIER_LAYOUT_COMMON;
        };
        install(hdr,std::move(color));install(depth,std::move(z));
        install(reflections,std::move(reflect));
        install(hdrResolved,std::move(resolved));install(reflectionsResolved,std::move(resolvedReflect));

        hdrRTV=MakeRTV(hdr.resource.Get(),colorFormat,fresh?Invalid:hdrRTV);
        depthDSV=MakeDSV(depth.resource.Get(),fresh?Invalid:depthDSV);
        depthReadDSV=MakeDSV(depth.resource.Get(),fresh?Invalid:depthReadDSV,true);
        depthSRV=TextureSrv(depth.resource.Get(),DXGI_FORMAT_R32_FLOAT,depthSRV,true);
        if(hasScene)reflectionsRTV=MakeRTV(reflections.resource.Get(),colorFormat,fresh?Invalid:reflectionsRTV);
        else reflectionsRTV=Invalid;
        if(multisampled)hdrResolvedRTV=MakeRTV(hdrResolved.resource.Get(),colorFormat,fresh?Invalid:hdrResolvedRTV);
        auto* resolvedColor=multisampled?hdrResolved.resource.Get():hdr.resource.Get();
        hdrResolvedSRV=TextureSrv(resolvedColor,colorFormat,hdrResolvedSRV,true);
        hdrResolvedUAV=TextureUav(resolvedColor,colorFormat,0,hdrResolvedUAV,true);
        if(hasScene)reflectionsResolvedSRV=TextureSrv(
            multisampled?reflectionsResolved.resource.Get():reflections.resource.Get(),
            colorFormat,reflectionsResolvedSRV,true);
        return true;
    }

    bool Graphics::Impl::SupportsMsaa4(){
        if(!msaaSupportKnown){
            msaa4Supported=true;
            for(auto format:{DXGI_FORMAT_R16G16B16A16_FLOAT,DXGI_FORMAT_D32_FLOAT}){
                D3D12_FEATURE_DATA_MULTISAMPLE_QUALITY_LEVELS q{format,4,
                    D3D12_MULTISAMPLE_QUALITY_LEVELS_FLAG_NONE,0};
                msaa4Supported&=SUCCEEDED(device->CheckFeatureSupport(
                    D3D12_FEATURE_MULTISAMPLE_QUALITY_LEVELS,&q,sizeof(q)))&&q.NumQualityLevels!=0u;
            }
            msaaSupportKnown=true;
        }
        return msaa4Supported;
    }

    void Graphics::Impl::ApplyMultisampling(){
        if(MsaaSamples==requestedSamples)return;

        WaitStartup(direct);WaitStartup(compute);WaitStartup(copy);
        const auto previousSamples=MsaaSamples;
        SwapSampleTargets(parkedTargets[previousSamples==4u?1u:0u]);
        MsaaSamples=requestedSamples;
        auto& next=parkedTargets[MsaaSamples==4u?1u:0u];
        SwapSampleTargets(next);
        if(!ConfigureSampleTargets(false)){
            SwapSampleTargets(next);
            MsaaSamples=requestedSamples=previousSamples;
            SwapSampleTargets(parkedTargets[previousSamples==4u?1u:0u]);
            msaa4AllocationFailed=true;
            return;
        }
        msaa4AllocationFailed=false;
        Pipelines();historyReady=false;dlss.historyReady=false;
    }

    void Graphics::Impl::Configure(const XR& xr,const SceneData& assets,JobSystem& workers,RenderContributions extra){
        OutputSurface output{};output.width=xr.Width();output.height=xr.Height();output.viewCount=xr.ViewCount();output.format=xr.Format();
        for(const auto& image:xr.Colors())output.colors.push_back(image.texture);
        for(const auto& image:xr.Depths())output.depths.push_back(image.texture);
        ConfigureOutput(output,assets,workers,extra);
    }
    void Graphics::Impl::ConfigureOutput(const OutputSurface& output,const SceneData& assets,JobSystem& workers,RenderContributions extra){
        if(!output.width||!output.height||!output.viewCount||output.viewCount>MaxViews||output.format==DXGI_FORMAT_UNKNOWN||output.colors.empty()||output.depths.empty()||std::any_of(output.colors.begin(),output.colors.end(),[](auto* p){return !p;})||std::any_of(output.depths.begin(),output.depths.end(),[](auto* p){return !p;}))Fail("Invalid graphics output surface");
        if(outputConfigured){if(jobs!=&workers)Fail("Graphics runtime services cannot change during scene replacement");WaitStartup(direct);WaitStartup(compute);WaitStartup(copy);ResetSceneResources();xrRTV.clear();xrDSV.clear();rtvCount=dsvCount=0;}
        else jobs=&workers;
        const auto arb0Started=GetTickCount64();arb0UploadBytes=arb0ReuseBytes=0;arb0Measuring=true;
        renderingState={};
        msaa4AllocationFailed=false;
        dlssEvaluationFailed=false;
        SupportsMsaa4();
        sphereObjectOffsets=assets.sphereObjectOffsets;
        solarSystem=assets.solarSystem;
        if(solarSystem&&(sphereCount!=1u||!sphereObjectOffsets.empty()))Fail("V1 fixed campus requires native geometry only");
        if(sphereCount>1u&&(sphereObjectOffsets.size()!=sphereCount+1u||
           sphereObjectOffsets.front()!=0u||
           sphereObjectOffsets.back()!=assets.objects.size()||
           std::adjacent_find(sphereObjectOffsets.begin(),sphereObjectOffsets.end(),
                              std::greater_equal<uint32_t>{})!=sphereObjectOffsets.end()))
            Fail("Sphere geometry must be ordered by owner");
        outputSurface=output;outputConfigured=true;
        contributions=extra;if(assets.lights.size()>UINT32_MAX)Fail("Scene light count exceeds 32-bit index");baseLightCount=uint32_t(assets.lights.size());baseLights=assets.lights;for(uint32_t i=0;i<baseLightCount;i++)baseLights[i].id=0x80010000u+i;visualFrame={};visualFrame.objects.reserve(256);width=output.width;height=output.height;viewCount=output.viewCount;renderWidth=width;renderHeight=height;colorFormat=output.format;mips=std::bit_width(std::max(width,height));renderMips=mips;clustersCount=((width+63)/64)*((height+63)/64)*24*viewCount;if(MsaaSamples>1)for(DXGI_FORMAT format:{DXGI_FORMAT_R16G16B16A16_FLOAT,DXGI_FORMAT_D32_FLOAT}){D3D12_FEATURE_DATA_MULTISAMPLE_QUALITY_LEVELS q{format,MsaaSamples,D3D12_MULTISAMPLE_QUALITY_LEVELS_FLAG_NONE,0};Hr(device->CheckFeatureSupport(D3D12_FEATURE_MULTISAMPLE_QUALITY_LEVELS,&q,sizeof(q)),"MSAA 4x");if(!q.NumQualityLevels)Fail("MSAA 4x required");}


        xrColorTargets.clear();for(auto* image:output.colors){xrRTV.push_back(MakeRTV(image,colorFormat));xrColorTargets.emplace_back(image);}
        for(auto* image:output.depths)xrDSV.push_back(MakeDSV(image));
        auto texture=[&](TextureResource& r,DXGI_FORMAT format,UINT samples,UINT layers,UINT levels,D3D12_RESOURCE_FLAGS flags,UINT w=0,UINT h=0){auto desc=Texture(w?w:width,h?h:height,format,samples,layers,levels,flags);if(r.resource&&SameResourceDesc(r.resource->GetDesc(),desc)){passGraph.Forget(r.resource.Get());return;}D3D12_CLEAR_VALUE clear{};clear.Format=format==DXGI_FORMAT_R32_TYPELESS?DXGI_FORMAT_D32_FLOAT:format;clear.DepthStencil.Depth=0;passGraph.Forget(r.resource.Get());r.resource.Reset();r.layout=D3D12_BARRIER_LAYOUT_COMMON;r.resource=Placed(desc,D3D12_RESOURCE_STATE_COMMON,(flags&(D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET|D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL))?&clear:nullptr);};
        runtimeMeshPages=assets.runtimeMeshPages;
         std::vector<uint32_t> reviewSolids;
         const bool compactWillows=VegetationPark&&bool(assets.forestPopulation);
         if(compactWillows)meshes=ReviewNativeMeshes(assets,runtimeMeshPages,reviewSolids);
         else meshes=assets.meshes;
         const auto& nativeSolids=compactWillows?reviewSolids:assets.triangleSolids;
         writableSceneMeshes=assets.writableStaticGeometry;const bool privateGeometry=writableSceneMeshes||!runtimeMeshPages.empty();if(privateGeometry&&++geometryGenerationSerial==0)Fail("writable geometry generation overflow");hdrResolvedRTV=Invalid;if(!ConfigureSampleTargets(true))Fail("Initial sample targets");
        if(!assets.meshes.ranges.empty()) {
        if(vrsTileSize&&!output.desktop&&viewCount==2u){
            const uint32_t tileWidth=(width+vrsTileSize-1u)/vrsTileSize;
            const uint32_t tileHeight=(height+vrsTileSize-1u)/vrsTileSize;
            vrsImage.resource=Temporary(Texture(tileWidth,tileHeight,DXGI_FORMAT_R8_UINT,
                1,1,1,D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS),D3D12_RESOURCE_STATE_COMMON);
            vrsImageUAV=TextureUav(vrsImage.resource.Get(),DXGI_FORMAT_R8_UINT);
        }
        texture(hierarchy,DXGI_FORMAT_R32_FLOAT,1,viewCount,mips,D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS);hierarchySRV=TextureSrv(hierarchy.resource.Get(),DXGI_FORMAT_R32_FLOAT,hierarchySRV,true);if(hierarchyUAV.size()>mips){for(uint32_t i=mips;i<hierarchyUAV.size();i++)ReleaseDescriptor(hierarchyUAV[i]);hierarchyUAV.resize(mips);}uint32_t oldHiZMips=uint32_t(hierarchyUAV.size());hierarchyUAV.resize(mips);for(uint32_t i=0;i<mips;i++)hierarchyUAV[i]=TextureUav(hierarchy.resource.Get(),DXGI_FORMAT_R32_FLOAT,i,i<oldHiZMips?hierarchyUAV[i]:DescriptorHandle{},true);
        if(solarSystem){
            texture(solarReceivers,DXGI_FORMAT_R32G32_UINT,1,viewCount,1,D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET);
            solarReceiversSRV=TextureSrv(solarReceivers.resource.Get(),DXGI_FORMAT_R32G32_UINT,solarReceiversSRV,true);
            solarReceiversRTV=MakeRTV(solarReceivers.resource.Get(),DXGI_FORMAT_R32G32_UINT);
            for(uint32_t i=0;i<solarHistory.size();++i){
                texture(solarHistory[i],DXGI_FORMAT_R32G32B32A32_FLOAT,1,viewCount,1,D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS);
                solarHistorySRV[i]=TextureSrv(solarHistory[i].resource.Get(),DXGI_FORMAT_R32G32B32A32_FLOAT,solarHistorySRV[i],true);
                solarHistoryUAV[i]=TextureUav(solarHistory[i].resource.Get(),DXGI_FORMAT_R32G32B32A32_FLOAT,0,solarHistoryUAV[i],true);
            }
            solarHistoryValid=false;
            solarSpatial=Temporary(Buffer(uint64_t(SolarSpatialSlots)*sizeof(uint32_t),
                D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS),D3D12_RESOURCE_STATE_COMMON);
            solarSpatialUAV=UavBuffer(solarSpatial.Get(),SolarSpatialSlots,0u);
            const uint64_t tileWords=uint64_t(MaxViews)*4u+
                uint64_t((width+7u)/8u)*((height+7u)/8u)*viewCount;
            if(tileWords>UINT32_MAX)Fail("Solar tile list address space");
            solarTileWork=Temporary(Buffer(tileWords*sizeof(uint32_t),
                D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS),D3D12_RESOURCE_STATE_COMMON);
            solarTileWorkSRV=Srv(solarTileWork.Get(),uint32_t(tileWords),sizeof(uint32_t));
            solarTileWorkUAV=UavBuffer(solarTileWork.Get(),uint32_t(tileWords),sizeof(uint32_t));
        }
        texture(shadow,DXGI_FORMAT_R32_TYPELESS,1,1,1,D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL,3072,2048);shadowDSV=MakeDSV(shadow.resource.Get());shadowSRV=TextureSrv(shadow.resource.Get(),DXGI_FORMAT_R32_FLOAT,shadowSRV);
        for(uint32_t i=0;i<history.size();i++){texture(history[i],DXGI_FORMAT_R16G16B16A16_FLOAT,1,viewCount,1,D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS);texture(historyDepth[i],DXGI_FORMAT_R32_FLOAT,1,viewCount,1,D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS);historySRV[i]=TextureSrv(history[i].resource.Get(),DXGI_FORMAT_R16G16B16A16_FLOAT,historySRV[i],true);historyUAV[i]=TextureUav(history[i].resource.Get(),DXGI_FORMAT_R16G16B16A16_FLOAT,0,historyUAV[i],true);historyDepthSRV[i]=TextureSrv(historyDepth[i].resource.Get(),DXGI_FORMAT_R32_FLOAT,historyDepthSRV[i],true);historyDepthUAV[i]=TextureUav(historyDepth[i].resource.Get(),DXGI_FORMAT_R32_FLOAT,0,historyDepthUAV[i],true);}
        }
        animation.Initialize(assets);meshDynamicIndex.resize(meshes.ranges.size(),Invalid);for(uint32_t i=0;i<meshes.deformations.size();i++)if(meshes.deformations[i].axisAmplitude.w!=0||meshes.motions[i].node!=Invalid){meshDynamicIndex[i]=uint32_t(dynamicMeshes.size());dynamicMeshes.push_back(i);}startup.Reset();
        // The authored island and the finite set of SF8 reusable source
        // meshes are immutable-size assets. Only their live territorial
        // instances grow; sparse backing adds no scalability benefit here.
        const auto geometryFlags=writableSceneMeshes?D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS:D3D12_RESOURCE_FLAG_NONE;
        const uint64_t geometryRevision=privateGeometry?geometryGenerationSerial:0u;
        vertices=CachedUploadVector(meshes.vertices,privateGeometry?CacheWritableVertices:CacheVertices,geometryRevision,nullptr,geometryFlags);
        indices=CachedUploadVector(meshes.indices,privateGeometry?CacheWritableIndices:CacheIndices,geometryRevision,nullptr,geometryFlags);
        meshlets=CachedUploadVector(meshes.meshlets,privateGeometry?CacheWritableMeshlets:CacheMeshlets,geometryRevision,nullptr,geometryFlags);
        remap=CachedUploadVector(meshes.remap,privateGeometry?CacheWritableRemap:CacheRemap,geometryRevision,nullptr,geometryFlags);
        triangles=CachedUploadVector(meshes.triangles,privateGeometry?CacheWritableTriangles:CacheTriangles,geometryRevision,nullptr,geometryFlags);
        ranges=privateGeometry?CachedUploadVector(meshes.ranges,CacheWritableRanges,geometryGenerationSerial,nullptr,geometryFlags):CachedUploadVector(meshes.ranges,CacheRanges);indicesSRV=Srv(indices.Get(),uint32_t(meshes.indices.size()),4,indicesSRV);verticesSRV=Srv(vertices.Get(),uint32_t(meshes.vertices.size()),sizeof(Vertex),verticesSRV);meshletsSRV=Srv(meshlets.Get(),uint32_t(meshes.meshlets.size()),sizeof(Meshlet),meshletsSRV);remapSRV=Srv(remap.Get(),uint32_t(meshes.remap.size()),4,remapSRV);trianglesSRV=Srv(triangles.Get(),uint32_t(meshes.triangles.size()),12,trianglesSRV);rangesSRV=Srv(ranges.Get(),uint32_t(meshes.ranges.size()),sizeof(MeshRange),rangesSRV);
        // Camera boxes are runtime metadata, not part of the disk scene or ray ABI.
        // The existing sphere center is the local AABB center; measure extents
        // against the actual vertices, never against an assumed unit cube.
        if(!meshes.ranges.empty()){
            // The writable spectacle source is the set of original scene objects.
            // WorldRegistry-only rigid assets are appended after spectacle preparation.
            // Never certify a writable source range or another range sharing its vertices.
            std::vector<std::pair<uint64_t,uint64_t>> mutableVertices;
            std::vector<uint8_t> mutableRange(meshes.ranges.size());
            if(writableSceneMeshes)for(const auto& object:assets.objects){
                if(object.mesh>=meshes.ranges.size())continue;
                mutableRange[object.mesh]=1u;
                const auto& source=meshes.ranges[object.mesh];
                mutableVertices.emplace_back(source.firstVertex,uint64_t(source.firstVertex)+source.vertexCount);
            }
            std::sort(mutableVertices.begin(),mutableVertices.end());
            size_t merged=0;
            for(const auto interval:mutableVertices){
                if(merged&&interval.first<=mutableVertices[merged-1].second)
                    mutableVertices[merged-1].second=std::max(mutableVertices[merged-1].second,interval.second);
                else mutableVertices[merged++]=interval;
            }
            mutableVertices.resize(merged);
            std::vector<XMFLOAT4> boxes;boxes.reserve(meshes.ranges.size());
            for(uint32_t i=0;i<meshes.ranges.size();++i){
                const auto& range=meshes.ranges[i];
                const uint64_t end=uint64_t(range.firstVertex)+range.vertexCount;
                const auto overlap=std::lower_bound(mutableVertices.begin(),mutableVertices.end(),uint64_t(range.firstVertex),
                    [](const auto& interval,uint64_t first){return interval.second<=first;});
                if(mutableRange[i]||(overlap!=mutableVertices.end()&&overlap->first<end)||meshDynamicIndex[i]!=Invalid){
                    boxes.push_back({0.f,0.f,0.f,-1.f});continue;
                }
                XMFLOAT4 half{0.f,0.f,0.f,-1.f};
                bool valid=range.vertexCount!=0u&&
                    uint64_t(range.firstVertex)+range.vertexCount<=meshes.vertices.size()&&
                    std::isfinite(range.bounds.x)&&std::isfinite(range.bounds.y)&&std::isfinite(range.bounds.z);
                if(valid)for(uint32_t v=0;v<range.vertexCount;++v){
                    const auto& pos=meshes.vertices[range.firstVertex+v].position;
                    if(!std::isfinite(pos.x)||!std::isfinite(pos.y)||!std::isfinite(pos.z)){valid=false;break;}
                    half.x=std::max(half.x,std::abs(pos.x-range.bounds.x));
                    half.y=std::max(half.y,std::abs(pos.y-range.bounds.y));
                    half.z=std::max(half.z,std::abs(pos.z-range.bounds.z));
                }
                half.w=valid?(writableSceneMeshes?2.f:1.f):-1.f;boxes.push_back(half);
            }
            nativeCameraBoxes=UploadVector(boxes);
            nativeCameraBoxesSRV=Srv(nativeCameraBoxes.Get(),uint32_t(boxes.size()),sizeof(XMFLOAT4),nativeCameraBoxesSRV);
        }
        if(!assets.buildingOcclusionBoxes.empty()){
            buildingCameraBoxes=UploadVector(assets.buildingOcclusionBoxes);
            buildingCameraBoxesSRV=Srv(buildingCameraBoxes.Get(),uint32_t(assets.buildingOcclusionBoxes.size()),
                sizeof(BuildingOcclusionBox),buildingCameraBoxesSRV);
        }
        // Only immutable native mesh ranges have certified bounds. Writable
        // geometry stays on the conservative legacy path until republished.
        if(!writableSceneMeshes&&!meshes.meshlets.empty()){
            std::vector<XMFLOAT4> bounds;bounds.reserve(meshes.meshlets.size());
            for(const auto& meshlet:meshes.meshlets){
                constexpr float limit=3.402823466e38f;
                XMFLOAT3 lo{limit,limit,limit},hi{-limit,-limit,-limit};
                if(!meshlet.vertexCount||uint64_t(meshlet.vertexOffset)+meshlet.vertexCount>meshes.remap.size()){
                    bounds.push_back({0.f,0.f,0.f,-1.f});continue;
                }
                bool valid=true;
                for(uint32_t v=0;v<meshlet.vertexCount;++v){
                    const auto index=meshes.remap[meshlet.vertexOffset+v];
                    if(index>=meshes.vertices.size()){valid=false;break;}
                    const auto pos=meshes.vertices[index].position;
                    if(!std::isfinite(pos.x)||!std::isfinite(pos.y)||!std::isfinite(pos.z)){valid=false;break;}
                    lo={std::min(lo.x,pos.x),std::min(lo.y,pos.y),std::min(lo.z,pos.z)};
                    hi={std::max(hi.x,pos.x),std::max(hi.y,pos.y),std::max(hi.z,pos.z)};
                }
                if(!valid){bounds.push_back({0.f,0.f,0.f,-1.f});continue;}
                const auto center=Scale(Add(lo,hi),.5f);
                const float radius=Length(Sub(hi,lo))*.5f+.0001f;
                bounds.push_back({center.x,center.y,center.z,radius});
            }
            nativeMeshletBounds=UploadVector(bounds);
            nativeMeshletBoundsSRV=Srv(nativeMeshletBounds.Get(),uint32_t(bounds.size()),sizeof(XMFLOAT4),nativeMeshletBoundsSRV);
        }
        if(writableSceneMeshes){
            geometryUAVs[0]=UavBuffer(vertices.Get(),uint32_t(meshes.vertices.size()),sizeof(Vertex),geometryUAVs[0]);
            geometryUAVs[1]=UavBuffer(indices.Get(),uint32_t(meshes.indices.size()),sizeof(uint32_t),geometryUAVs[1]);
            geometryUAVs[2]=UavBuffer(meshlets.Get(),uint32_t(meshes.meshlets.size()),sizeof(Meshlet),geometryUAVs[2]);
            geometryUAVs[3]=UavBuffer(remap.Get(),uint32_t(meshes.remap.size()),sizeof(uint32_t),geometryUAVs[3]);
            geometryUAVs[4]=UavBuffer(triangles.Get(),uint32_t(meshes.triangles.size()),sizeof(std::array<uint32_t,3>),geometryUAVs[4]);
            geometryUAVs[5]=UavBuffer(ranges.Get(),uint32_t(meshes.ranges.size()),sizeof(MeshRange),geometryUAVs[5]);
        }
        if(!nativeSolids.empty()){
            if(nativeSolids.size()*3!=meshes.indices.size())Fail("triangle solid count");
            triangleSolids=writableSceneMeshes?CachedUploadVector(nativeSolids,CacheWritableTriangleSolids,geometryGenerationSerial,nullptr,D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS):CachedUploadVector(nativeSolids,CacheTriangleSolids);
            triangleSolidsSRV=Srv(triangleSolids.Get(),uint32_t(nativeSolids.size()),sizeof(uint32_t),triangleSolidsSRV);
            if(writableSceneMeshes)triangleSolidsUAV=UavBuffer(triangleSolids.Get(),uint32_t(nativeSolids.size()),sizeof(uint32_t),triangleSolidsUAV);
        }
        if(assets.samplers.size()>1021)Fail("material sampler capacity");
        for(uint32_t i=0;i<assets.samplers.size();i++){const auto& source=assets.samplers[i];D3D12_SAMPLER_DESC sampler{};auto address=[](uint32_t mode){return mode==33071?D3D12_TEXTURE_ADDRESS_MODE_CLAMP:mode==33648?D3D12_TEXTURE_ADDRESS_MODE_MIRROR:D3D12_TEXTURE_ADDRESS_MODE_WRAP;};sampler.AddressU=address(source.wrapS);sampler.AddressV=address(source.wrapT);sampler.AddressW=D3D12_TEXTURE_ADDRESS_MODE_WRAP;bool minLinear=source.minFilter==9729||source.minFilter==9985||source.minFilter==9987,magLinear=source.magFilter!=9728,mipLinear=source.minFilter==9986||source.minFilter==9987;sampler.Filter=D3D12_ENCODE_BASIC_FILTER(minLinear?D3D12_FILTER_TYPE_LINEAR:D3D12_FILTER_TYPE_POINT,magLinear?D3D12_FILTER_TYPE_LINEAR:D3D12_FILTER_TYPE_POINT,mipLinear?D3D12_FILTER_TYPE_LINEAR:D3D12_FILTER_TYPE_POINT,D3D12_FILTER_REDUCTION_TYPE_STANDARD);sampler.ComparisonFunc=D3D12_COMPARISON_FUNC_ALWAYS;sampler.MaxAnisotropy=1;sampler.MaxLOD=source.minFilter==9728||source.minFilter==9729?0:D3D12_FLOAT32_MAX;if(source.minFilter==SamplerData::Anisotropic4||source.minFilter==SamplerData::Anisotropic8){sampler.Filter=D3D12_FILTER_ANISOTROPIC;sampler.MaxAnisotropy=source.minFilter==SamplerData::Anisotropic8?8u:4u;}auto handle=samplers->GetCPUDescriptorHandleForHeapStart();handle.ptr+=SIZE_T(i+3)*device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER);device->CreateSampler(&sampler,handle);}
        std::vector<uint32_t> textureDescriptors;textureDescriptors.reserve(assets.textures.size());
        for(uint32_t index=0;index<assets.textures.size();++index)
            textureDescriptors.push_back(index==assets.officePcTexture?UploadOfficeVga(assets.textures[index]):UploadTexture(assets.textures[index]));
        forestSpomNormal=assets.forestSpomNormal;forestSpomHeight=assets.forestSpomHeight;
        for(unsigned i=0;i<3u;++i){
            if(forestSpomNormal[i]==Invalid&&forestSpomHeight[i]==Invalid)continue;
            if(forestSpomNormal[i]>=textures.size()||forestSpomHeight[i]>=textures.size())
                Fail("Forest SPOM texture indices");
        }
        if(assets.forestFogTexture!=Invalid){
            if(assets.forestFogTexture>=textures.size())Fail("Forest fog atlas index");
            forestFogTexture=assets.forestFogTexture;forestFogBounds=assets.forestFogBounds;forestFogHeight=assets.forestFogHeight;
        }
        surfaceData.reserve(assets.materials.size());for(const auto& material:assets.materials){Surface s{};s.opticalPolicy=material.opticalPolicy;s.opticalLayers=material.opticalLayers;s.colorRoughness=material.colorRoughness;s.emissionMetallic=material.emissionMetallic;s.albedo=material.albedo==Invalid?Invalid:textureDescriptors[material.albedo];s.normal=material.normal==Invalid?Invalid:textureDescriptors[material.normal];s.metalRough=material.metalRough==Invalid?Invalid:textureDescriptors[material.metalRough];s.emissive=material.emissive==Invalid?Invalid:textureDescriptors[material.emissive];s.parameters={material.normalScale,material.heightUvScale.x,material.heightUvScale.y,material.macroVariation};s.extra={material.occlusion==Invalid?Invalid:textureDescriptors[material.occlusion],material.alphaMode,material.doubleSided,material.unlit};
            // Tag only ordinary outdoor botanical materials, without altering existing special classes.
            const auto physicalId=[](std::string_view name){uint64_t h=14695981039346656037ull;for(unsigned char c:name){h^=c;h*=1099511628211ull;}return h;};
            if(s.extra.w==0u){
                const auto id=material.physicalMaterialId;
                if(id==physicalId("plant.leaf_living")||id==physicalId("plant.needle_living")||id==physicalId("plant.grass")||id==physicalId("plant.moss"))s.extra.w=12u;
                else if(surfaceData.size()<assets.materialNames.size()&&assets.materialNames[surfaceData.size()]=="Island soil"){
                    const auto sampler=material.samplers[0];
                    s.extra.w=sampler<assets.samplers.size()&&material.samplers[1]==sampler&&assets.samplers[sampler].minFilter==SamplerData::Anisotropic8?14u:13u;
                }else if(id==physicalId("plant.bark"))s.extra.w=15u;
                else if(id==physicalId("plant.deadwood"))s.extra.w=13u;
            }
            s.opacity={material.alpha,material.cutoff,material.occlusionStrength,1};s.roughnessOverride=material.roughnessOverride==Invalid?Invalid:textureDescriptors[material.roughnessOverride];materialSlots.push_back(material.authoringSlot);s.mapping=material.mapping;for(uint32_t slot=0;slot<5;slot++)s.mapping[slot].rotationSet.w=material.samplers[slot]==Invalid?0.f:float(3+material.samplers[slot]);surfaceData.push_back(s);}
        visibleMaterialBits.assign((surfaceData.size()+63)/64,0);materialResidencyOffsets.resize(surfaceData.size()+1);std::vector<uint32_t> textureResidencyByDescriptor(DescriptorCapacity,Invalid);uint32_t maxTextureResidency=0;for(const auto& texture:textures){uint32_t descriptor=Physical(texture.descriptor);textureResidencyByDescriptor[descriptor]=texture.residency;maxTextureResidency=std::max(maxTextureResidency,texture.residency);}
        baseSurfaceData=surfaceData;
        shadowSurfaceRevision.assign(surfaceData.size(),0);roomProbeSurfaceRevision.assign(surfaceData.size(),0);
        for(uint32_t i=0;i<materialSlots.size();++i)
            if(materialSlots[i]!=Invalid)materialSurfacesBySlot[materialSlots[i]].push_back(i);
        ApplySurfaceEdits();
        materialResidencyPages.clear();materialResidencyPages.reserve(surfaceData.size()*2);for(uint32_t material=0;material<surfaceData.size();material++){materialResidencyOffsets[material]=uint32_t(materialResidencyPages.size());const auto& surface=surfaceData[material];const uint32_t descriptors[]={surface.albedo,surface.normal,surface.metalRough,surface.emissive,surface.extra.x,surface.roughnessOverride};for(uint32_t descriptor:descriptors){if(descriptor==Invalid)continue;if(descriptor>=textureResidencyByDescriptor.size()||textureResidencyByDescriptor[descriptor]==Invalid)Fail("material texture residency dependency");uint32_t page=textureResidencyByDescriptor[descriptor];bool duplicate=false;for(uint32_t i=materialResidencyOffsets[material];i<materialResidencyPages.size();i++)if(materialResidencyPages[i]==page){duplicate=true;break;}if(!duplicate)materialResidencyPages.push_back(page);}}materialResidencyOffsets[surfaceData.size()]=uint32_t(materialResidencyPages.size());residencyPageSeen.assign(textures.empty()?0:maxTextureResidency+1,0);requiredResidencyPages.clear();requiredResidencyPages.reserve(textures.size());std::vector<GpuInstance> staticInstances;staticInstances.resize(assets.objects.size());staticMaterialBits.assign(visibleMaterialBits.size(),0);staticTransparent.clear();staticTransparent.reserve(assets.objects.size());staticDeformedMeshes.clear();staticDeformedRtMeshes.clear();staticReflectionCandidates={};std::vector<uint8_t> staticDeformedSeen(dynamicMeshes.size(),0),staticDeformedRtSeen(dynamicMeshes.size(),0);for(uint32_t i=0;i<assets.objects.size();i++){auto object=assets.objects[i];object.id=0x80000000u+i;auto gpu=ConvertObject(object,1.f);staticInstances[i]=gpu;if(gpu.material<surfaceData.size()){staticMaterialBits[gpu.material>>6]|=uint64_t(1)<<(gpu.material&63);for(uint32_t q=0;q<staticReflectionCandidates.size();q++)staticReflectionCandidates[q]|=SurfaceMayReflect(surfaceData[gpu.material],q);}if(gpu.flags&AlphaBlendObject)staticTransparent.push_back(i);if(gpu.flags&DeformedObject){uint32_t dynamicIndex=meshDynamicIndex[gpu.mesh];if(dynamicIndex==Invalid)Fail("DeformedObject references mesh without dynamic deformation capability");if(!staticDeformedSeen[dynamicIndex]){staticDeformedSeen[dynamicIndex]=1;staticDeformedMeshes.push_back(dynamicIndex);}if(!(gpu.flags&NoRayTracing)&&!staticDeformedRtSeen[dynamicIndex]){staticDeformedRtSeen[dynamicIndex]=1;staticDeformedRtMeshes.push_back(dynamicIndex);}}}
        sceneCache.Replace(std::move(staticInstances));rayScene.ReplaceStatic(sceneCache.StaticInstances());if(sceneCache.StaticCount())residentStaticInstances=CachedUploadBuffer(sceneCache.StaticInstances().data(),uint64_t(sceneCache.StaticCount())*sizeof(GpuInstance),CacheStaticInstances,sceneCache.ContentGeneration());materials=UploadVector(surfaceData);dirtySurfaces.clear();materialsSRV=Srv(materials.Get(),uint32_t(surfaceData.size()),sizeof(Surface),materialsSRV);deformations=CachedUploadVector(meshes.deformations,CacheDeformations);deformationsSRV=Srv(deformations.Get(),uint32_t(meshes.deformations.size()),sizeof(Deformation),deformationsSRV);skinVertices=CachedUploadVector(meshes.skin,CacheSkin);skinSRV=Srv(skinVertices.Get(),uint32_t(meshes.skin.size()),sizeof(SkinVertex),skinSRV);if(meshes.morphs.empty()){MorphVertex zero;morphVertices=CachedUploadBuffer(&zero,sizeof(zero),CacheMorphs);}else morphVertices=CachedUploadVector(meshes.morphs,CacheMorphs);morphSRV=Srv(morphVertices.Get(),uint32_t(std::max(size_t(1),meshes.morphs.size())),sizeof(MorphVertex),morphSRV);InitializeCutSource(assets);startup.Submit(direct);WaitStartup(direct);residency.Submitted(direct.serial);uploads.clear();ConfigureForest(assets);ConfigureContinentalForest(assets);PrepareFoliageOmm(assets);AllocateRuntimeBlas();BuildBLAS();
        for(auto& f:frames){
            if(!meshes.ranges.empty()) {
                DynamicResources(f);
                EnsureInstances(f,sceneCache.StaticCount()+128,sceneCache.StaticCount()+128,sceneCache.StaticCount()+128);
            }
            if(f.dynamicScratchBytes)f.dynamicScratch=Temporary(Buffer(f.dynamicScratchBytes,D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS),D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
            if(!meshes.ranges.empty())EnsureLightBuffers(f);
        }
        startup.Reset();
        for(auto& f:frames){
            std::vector<XMUINT4> addresses(meshes.ranges.size());
            for(uint32_t i=0;i<addresses.size();++i){
                if(!blas[i]&&!(VegetationPark&&!meshes.ranges[i].indexCount))Fail("Native BLAS absent");
                auto staticAddress=blas[i]?blas[i]->GetGPUVirtualAddress():0ull;
                const auto dynamic=meshDynamicIndex[i];
                auto frameAddress=dynamic==Invalid?staticAddress:f.dynamicBLAS[dynamic]->GetGPUVirtualAddress();
                addresses[i]={uint32_t(staticAddress),uint32_t(staticAddress>>32),
                              uint32_t(frameAddress),uint32_t(frameAddress>>32)};
            }
            f.blasAddresses=UploadVector(addresses);
            f.blasAddressesSRV=Srv(f.blasAddresses.Get(),uint32_t(addresses.size()),
                                  sizeof(XMUINT4),f.blasAddressesSRV);
        }
        ConfigurePhosphorOrbit();
        if(!meshes.ranges.empty()||phosphorOrbit.vertices){
            startup.Submit(direct);
            WaitStartup(direct);
        }else{
            startup.Close();
        }
        uploads.clear();
        for(auto& f:frames)InitializeResourceAbi(f);
        DXGI_ADAPTER_DESC1 adapterInfo{};
        dlss.available=!outputSurface.desktop&&viewCount==2u&&!meshes.ranges.empty()&&
            SUCCEEDED(adapter->GetDesc1(&adapterInfo))&&adapterInfo.VendorId==0x10deu;
        Pipelines();
        // No relief cache, mean proxy or distance-driven spherical LOD.
        renderSphere=0u;
        EnsureMembraneResources();
        if(cutInitialCount)EnsureDebrisResources();
        sceneLoaded=true;
        arb0Measuring=false;
        DXGI_QUERY_VIDEO_MEMORY_INFO arb0Local{},arb0NonLocal{};
        const bool arb0LocalOk=SUCCEEDED(adapter->QueryVideoMemoryInfo(0,DXGI_MEMORY_SEGMENT_GROUP_LOCAL,&arb0Local));
        const bool arb0NonLocalOk=SUCCEEDED(adapter->QueryVideoMemoryInfo(0,DXGI_MEMORY_SEGMENT_GROUP_NON_LOCAL,&arb0NonLocal));
        std::snprintf(arb0Report,sizeof(arb0Report),
            "arb0_graphics_configure ms=%llu scene_upload_staging_bytes=%llu reused_logical_bytes=%llu "
            "local_usage_bytes=%llu nonlocal_usage_bytes=%llu local_measured=%u nonlocal_measured=%u "
            "terrain_meshes=%zu terrain_geometry=shared_committed\r\n",
            static_cast<unsigned long long>(GetTickCount64()-arb0Started),static_cast<unsigned long long>(arb0UploadBytes),
            static_cast<unsigned long long>(arb0ReuseBytes),static_cast<unsigned long long>(arb0Local.CurrentUsage),
            static_cast<unsigned long long>(arb0NonLocal.CurrentUsage),unsigned(arb0LocalOk),unsigned(arb0NonLocalOk),
            assets.terrainSpans.size());
    }

    void Graphics::Impl::ReplaceScene(const SceneData& assets,RenderContributions extra){if(!outputConfigured||!jobs)Fail("Graphics runtime is not configured");auto output=outputSurface;ConfigureOutput(output,assets,*jobs,extra);}

    void Graphics::Impl::UnloadScene(){if(!outputConfigured||!sceneLoaded)return;WaitStartup(direct);WaitStartup(compute);WaitStartup(copy);ResetSceneResources();}

    void Graphics::Impl::ReleaseOutput(){if(!outputConfigured)return;WaitStartup(direct);WaitStartup(compute);WaitStartup(copy);ResetSpectator();if(sceneLoaded)ResetSceneResources();xrRTV.clear();xrDSV.clear();xrColorTargets.clear();rtvCount=dsvCount=0;outputSurface={};outputConfigured=false;}

    Graphics::Impl::~Impl(){if(device){residency.Wait(direct.queue.Get());residency.Wait(compute.queue.Get());residency.Wait(copy.queue.Get());WaitStartup(direct);WaitStartup(compute);WaitStartup(copy);ResetSpectator();ResetForest();ResetDlss();publications.clear();externalDomains.clear();ReleaseDescriptor(aaSourceArraySrv);aaSource={};aaSourceLease.reset();managedMemory.EndFrame(SubmittedFences());CollectManaged();managedMemory.Shutdown();vramCache.Shutdown(CompletedFences());descriptorAllocator.EndRecording(SubmittedFences());descriptorAllocator.Collect(CompletedFences());}library.Reset();}

    uint64_t Graphics::Impl::HashMemory(const void* data,size_t size,uint64_t hash){auto* bytes=static_cast<const uint8_t*>(data);for(size_t i=0;i<size;i++){hash^=bytes[i];hash*=1099511628211ull;}return hash;}

    GpuInstance Graphics::Impl::ConvertResidentBase(const GpuResidentTileObject& o)const{
        RenderObject scene{};
        scene.current.p={o.position.x,o.position.y,o.position.z};
        scene.previous.p={o.previousPosition.x,o.previousPosition.y,o.previousPosition.z};
        scene.current.q={o.rotation.x,o.rotation.y,o.rotation.z,o.rotation.w};
        scene.previous.q={o.previousRotation.x,o.previousRotation.y,o.previousRotation.z,o.previousRotation.w};
        scene.scale={o.scale.x,o.scale.y,o.scale.z};
        scene.mesh=o.mesh;scene.material=o.material;scene.flags=o.flags;scene.id=o.renderId;
        auto result=ConvertObject(scene,0.f);
        result.positionLow=o.previousPositionLow;
        if((o.flags&OASIS_INSTANCE_GHOST_VISIBLE)&&o.scale.w>=1.f)
            result.visualData=0x80000000u|uint32_t(std::clamp(o.scale.w-1.f,0.f,1.f)*65535.f+.5f);
        return result;
    }

    GpuInstance Graphics::Impl::ConvertObject(const RenderObject& o,float alpha,const WorldPoint* origin)const{
        if(o.mesh>=meshes.ranges.size()||o.material>=surfaceData.size())Fail("render asset handle");


        const bool stationary=
            o.previous.p.x==o.current.p.x&&o.previous.p.y==o.current.p.y&&
            o.previous.p.z==o.current.p.z&&
            o.previous.q.x==o.current.q.x&&o.previous.q.y==o.current.q.y&&
            o.previous.q.z==o.current.q.z&&o.previous.q.w==o.current.q.w;
        const Pose p=stationary?o.current:Blend(o.previous,o.current,alpha);
        GpuInstance out{};auto bounds=meshes.ranges[o.mesh].bounds;float expansion=(o.flags&DeformedObject)?1+std::abs(meshes.deformations[o.mesh].axisAmplitude.w):1;
        out.positionRadius={p.p.x,p.p.y,p.p.z,bounds.w*std::max({std::abs(o.scale.x),std::abs(o.scale.y),std::abs(o.scale.z)})*expansion};out.rotation={p.q.x,p.q.y,p.q.z,p.q.w};out.scale={o.scale.x,o.scale.y,o.scale.z};
        if(origin){
            const auto split=SplitPosition(*origin+WorldPoint{p.p.x,p.p.y,p.p.z});
            auto& high=out.positionRadius;
            high.x=split.high.x;high.y=split.high.y;high.z=split.high.z;
            out.positionLow={split.low.x,split.low.y,split.low.z,1.f};
        }
        const uint32_t visual=o.flags&(ShuttleCrt|ShuttleSpeedDust);
        if(visual!=0u&&(visual&(visual-1u)))Fail("Instance has multiple visual payloads");
        if((o.flags&SolarWorldVisual)&&!(o.flags&NoRayTracing))Fail("Cosmos visuals require NoRayTracing");
        if(visual==ShuttleCrt)out.visualData=o.cockpitDisplay;
        else if(visual==ShuttleSpeedDust)out.visualData=o.speedDust;
        out.mesh=o.mesh;out.material=o.material;out.id=o.id;out.flags=o.flags;if(surfaceData[o.material].extra.y==2)out.flags|=DynamicObject|AlphaBlendObject;return out;
    }
// Immutable while live. A retired page becomes writable only after the
// replacement routes have passed through every frame slot and their queues
// have completed. This preserves the original native BLAS address table.
void Graphics::Impl::CollectRuntimeMeshes(){
    const auto completed=CompletedFences();
    for(auto& upload:runtimeMeshUploads){
        if(!upload.retiring||frameNumber<upload.retireFrame+GpuSceneCache::FrameSlots+1u)continue;
        if(!upload.retireFencesCaptured){
            upload.retireFences=SubmittedFences();upload.retireFencesCaptured=true;
        }
        if(GpuFencesComplete(upload.retireFences,completed)){
            // Retain the command allocator, staging and scratch belonging
            // to this free page. Repeated soil edits do not create D3D heaps.
            upload.fence=upload.retireFrame=0;
            upload.retiring=upload.retireFencesCaptured=false;
            upload.retireFences={};
        }
    }
}
void Graphics::Impl::ReleaseRuntimeMesh(uint32_t mesh){
    const auto* page=RuntimePage(mesh);if(!page)return;
    auto& upload=runtimeMeshUploads[mesh-runtimeMeshPages.front().mesh];
    if(!upload.fence||upload.retiring)return;
    upload.retiring=true;upload.retireFrame=frameNumber;
}
std::optional<uint32_t> Graphics::Impl::CreateRuntimeMesh(std::span<const Vertex> input){
    if(!sceneLoaded||input.empty()||input.size()%3u)return {};
    if(!runtimeMeshBatchOpen)CollectRuntimeMeshes();
    for(const auto& v:input)if(!std::isfinite(v.position.x)||!std::isfinite(v.position.y)||!std::isfinite(v.position.z))return {};
    size_t slot=runtimeMeshPages.size();
    for(size_t i=0;i<runtimeMeshPages.size();++i){
        if(runtimeMeshUploads[i].fence||input.size()/3u>runtimeMeshPages[i].triangleCapacity)continue;
        if(slot==runtimeMeshPages.size()||runtimeMeshPages[i].triangleCapacity<runtimeMeshPages[slot].triangleCapacity)slot=i;
    }
    if(slot==runtimeMeshPages.size())return {};
    const auto& page=runtimeMeshPages[slot];
    const auto reserved=meshes.ranges[page.mesh];
    auto& upload=runtimeMeshUploads[slot];
    // Runtime meshes are sequential triangle soup. Their connectivity is
    // independent of position, normal, UV and material. A retired slot
    // with the same vertex count already contains the exact topology.
    // Staging exists only after this slot has entered the upload path;
    // do not mistake the initial reserved placeholder for that topology.
    MeshRange r=reserved;
    r.vertexCount=r.indexCount=uint32_t(input.size());
    const uint32_t triangleCount=r.vertexCount/3u;
    r.meshletCount=(triangleCount+20u)/21u;
    if(r.meshletCount>(page.triangleCapacity+20u)/21u)return {};
    const bool reuseTopology=upload.staging&&reserved.vertexCount==r.vertexCount&&
        reserved.indexCount==r.indexCount&&reserved.meshletCount==r.meshletCount;
    // Compute the same bounds as FinishRange, without copying vertices
    // or walking the general indexed-mesh connectivity builder.
    XMFLOAT3 lo=input.front().position,hi=lo;
    for(const auto& v:input){
        const auto& p=v.position;
        lo={std::min(lo.x,p.x),std::min(lo.y,p.y),std::min(lo.z,p.z)};
        hi={std::max(hi.x,p.x),std::max(hi.y,p.y),std::max(hi.z,p.z)};
    }
    const auto center=Scale(Add(lo,hi),.5f);
    float radius=0.f;
    for(const auto& v:input)radius=std::max(radius,Length(Sub(v.position,center)));
    r.bounds={center.x,center.y,center.z,radius};
    std::vector<uint32_t> sequential;
    std::vector<Meshlet> topologyMeshlets;
    std::vector<std::array<uint32_t,3>> topologyTriangles;
    if(!reuseTopology){
        sequential.resize(r.vertexCount);
        std::iota(sequential.begin(),sequential.end(),r.firstVertex);
        topologyMeshlets.reserve(r.meshletCount);
        topologyTriangles.resize(triangleCount);
        // FinishRange puts 21 disjoint triangles (63 vertices) per
        // meshlet. The last one may be shorter. Emit exactly that layout.
        for(uint32_t first=0;first<triangleCount;first+=21u){
            const uint32_t count=std::min(21u,triangleCount-first);
            topologyMeshlets.push_back({page.firstRemap+first*3u,
                page.firstTriangle+first,count*3u,count});
            for(uint32_t j=0;j<count;++j)
                topologyTriangles[first+j]={j*3u,j*3u+1u,j*3u+2u};
        }
    }
    D3D12_RAYTRACING_GEOMETRY_DESC g{};
    g.Type=D3D12_RAYTRACING_GEOMETRY_TYPE_TRIANGLES;g.Flags=D3D12_RAYTRACING_GEOMETRY_FLAG_OPAQUE;
    g.Triangles.VertexBuffer.StartAddress=vertices->GetGPUVirtualAddress()+UINT64(r.firstVertex)*sizeof(Vertex);
    g.Triangles.VertexBuffer.StrideInBytes=sizeof(Vertex);
    g.Triangles.VertexCount=r.vertexCount;g.Triangles.VertexFormat=DXGI_FORMAT_R32G32B32_FLOAT;
    g.Triangles.IndexFormat=DXGI_FORMAT_UNKNOWN;
    D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_INPUTS in{};
    in.Type=D3D12_RAYTRACING_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL;
    in.Flags=D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_PREFER_FAST_TRACE;
    in.NumDescs=1;in.DescsLayout=D3D12_ELEMENTS_LAYOUT_ARRAY;in.pGeometryDescs=&g;
    // Maximum-size prebuild and destination were reserved at configuration.
    // Reuse scratch after the page has passed its retirement fences.
    if(!upload.scratch)upload.scratch=Temporary(Buffer(upload.scratchBytes,D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS),
        D3D12_RESOURCE_STATE_UNORDERED_ACCESS,false);
    if(!upload.scratch)return {};
    struct Copy {ID3D12Resource* dst;UINT64 offset,bytes;const void* data;};
    const Copy copies[]{
        {vertices.Get(),UINT64(r.firstVertex)*sizeof(Vertex),input.size()*sizeof(Vertex),input.data()},
        {indices.Get(),UINT64(r.firstIndex)*sizeof(uint32_t),sequential.size()*sizeof(uint32_t),sequential.data()},
        {meshlets.Get(),UINT64(r.firstMeshlet)*sizeof(Meshlet),topologyMeshlets.size()*sizeof(Meshlet),topologyMeshlets.data()},
        {remap.Get(),UINT64(page.firstRemap)*sizeof(uint32_t),sequential.size()*sizeof(uint32_t),sequential.data()},
        {triangles.Get(),UINT64(page.firstTriangle)*sizeof(std::array<uint32_t,3>),topologyTriangles.size()*sizeof(std::array<uint32_t,3>),topologyTriangles.data()},
        {ranges.Get(),UINT64(page.mesh)*sizeof(MeshRange),sizeof(MeshRange),&r}};
    UINT64 bytes=0;for(const auto& c:copies)bytes+=c.bytes;
    if(!upload.staging||upload.staging->GetDesc().Width<bytes)upload.staging=Host(bytes,D3D12_HEAP_TYPE_UPLOAD);
    void* mapped=nullptr;D3D12_RANGE empty{0,0};
    Hr(upload.staging->Map(0,&empty,&mapped),"runtime mesh staging");
    // A terrain batch writes disjoint reserved byte ranges of the same
    // six global buffers. Transition those buffers ONCE, not once per page.
    // Keep the first slot's allocator alive under the same batch fence.
    const bool first=runtimeMeshBatch.empty();
    auto& commands=runtimeMeshBatchOpen&&!first?
        runtimeMeshUploads[runtimeMeshBatch.front()].commands:upload.commands;
    if(!runtimeMeshBatchOpen||first){
        if(!commands.list)CommandsInit(commands,D3D12_COMMAND_LIST_TYPE_DIRECT);
        commands.Reset();
    }
    auto* list=commands.list.Get();UINT64 at=0;
    if(runtimeMeshBatchOpen&&first){
        for(const auto& c:copies)
            BBarrier(list,c.dst,D3D12_BARRIER_SYNC_ALL,D3D12_BARRIER_SYNC_COPY,
                     D3D12_BARRIER_ACCESS_COMMON,D3D12_BARRIER_ACCESS_COPY_DEST);
    }
    for(const auto& c:copies){
        if(!c.bytes)continue; // unchanged immutable topology
        std::memcpy(static_cast<std::byte*>(mapped)+at,c.data,size_t(c.bytes));
        if(!runtimeMeshBatchOpen)
            BBarrier(list,c.dst,D3D12_BARRIER_SYNC_ALL,D3D12_BARRIER_SYNC_COPY,
                     D3D12_BARRIER_ACCESS_COMMON,D3D12_BARRIER_ACCESS_COPY_DEST);
        list->CopyBufferRegion(c.dst,c.offset,upload.staging.Get(),at,c.bytes);
        if(!runtimeMeshBatchOpen)
            BBarrier(list,c.dst,D3D12_BARRIER_SYNC_COPY,D3D12_BARRIER_SYNC_ALL,
                     D3D12_BARRIER_ACCESS_COPY_DEST,D3D12_BARRIER_ACCESS_COMMON);
        at+=c.bytes;
    }
    D3D12_RANGE written{0,SIZE_T(bytes)};upload.staging->Unmap(0,&written);
    if(runtimeMeshBatchOpen){
        // BLAS builds follow ALL copies at EndRuntimeMeshBatch.
        upload.fence=UINT64_MAX; // reserved, not yet submitted
        runtimeMeshBatch.push_back(slot);
    }else{
        D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_DESC build{};
        build.Inputs=in;build.DestAccelerationStructureData=blas[page.mesh]->GetGPUVirtualAddress();
        build.ScratchAccelerationStructureData=upload.scratch->GetGPUVirtualAddress();
        list->BuildRaytracingAccelerationStructure(&build,0,nullptr);
        BBarrier(list,blas[page.mesh].Get(),D3D12_BARRIER_SYNC_BUILD_RAYTRACING_ACCELERATION_STRUCTURE,
                 D3D12_BARRIER_SYNC_ALL,D3D12_BARRIER_ACCESS_RAYTRACING_ACCELERATION_STRUCTURE_WRITE,
                 D3D12_BARRIER_ACCESS_RAYTRACING_ACCELERATION_STRUCTURE_READ);
        if(compute.serial)direct.Wait(compute,compute.serial);
        if(copy.serial)direct.Wait(copy,copy.serial);
        upload.commands.Submit(direct);upload.fence=direct.Signal();
        compute.Wait(direct,upload.fence);copy.Wait(direct,upload.fence);
        residency.Submitted(direct.serial);
    }
    std::copy(input.begin(),input.end(),meshes.vertices.begin()+r.firstVertex);
    if(!reuseTopology){
        std::copy(sequential.begin(),sequential.end(),meshes.indices.begin()+r.firstIndex);
        std::copy(topologyMeshlets.begin(),topologyMeshlets.end(),meshes.meshlets.begin()+r.firstMeshlet);
        std::copy(sequential.begin(),sequential.end(),meshes.remap.begin()+page.firstRemap);
        std::copy(topologyTriangles.begin(),topologyTriangles.end(),meshes.triangles.begin()+page.firstTriangle);
    }
    meshes.ranges[page.mesh]=r;
    return page.mesh;
}
void Graphics::Impl::BeginRuntimeMeshBatch(){
    if(runtimeMeshBatchOpen)Fail("nested runtime mesh batch");
    CollectRuntimeMeshes();
    runtimeMeshBatchOpen=true;
}
void Graphics::Impl::EndRuntimeMeshBatch(){
    if(!runtimeMeshBatchOpen)Fail("runtime mesh batch not open");
    runtimeMeshBatchOpen=false;
    if(runtimeMeshBatch.empty())return;
    auto& commands=runtimeMeshUploads[runtimeMeshBatch.front()].commands;
    auto* list=commands.list.Get();
    // All page writes are now recorded. One transition per common buffer
    // restores its reader state before building independent static BLASes.
    for(auto* resource:{vertices.Get(),indices.Get(),meshlets.Get(),remap.Get(),triangles.Get(),ranges.Get()})
        BBarrier(list,resource,D3D12_BARRIER_SYNC_COPY,D3D12_BARRIER_SYNC_ALL,
                 D3D12_BARRIER_ACCESS_COPY_DEST,D3D12_BARRIER_ACCESS_COMMON);
    for(const auto slot:runtimeMeshBatch){
        const auto& page=runtimeMeshPages[slot];
        const auto& r=meshes.ranges[page.mesh];
        auto& upload=runtimeMeshUploads[slot];
        D3D12_RAYTRACING_GEOMETRY_DESC g{};
        g.Type=D3D12_RAYTRACING_GEOMETRY_TYPE_TRIANGLES;g.Flags=D3D12_RAYTRACING_GEOMETRY_FLAG_OPAQUE;
        g.Triangles.VertexBuffer.StartAddress=vertices->GetGPUVirtualAddress()+UINT64(r.firstVertex)*sizeof(Vertex);
        g.Triangles.VertexBuffer.StrideInBytes=sizeof(Vertex);
        g.Triangles.VertexCount=r.vertexCount;g.Triangles.VertexFormat=DXGI_FORMAT_R32G32B32_FLOAT;
        g.Triangles.IndexFormat=DXGI_FORMAT_UNKNOWN;
        D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_DESC build{};
        auto& in=build.Inputs;
        in.Type=D3D12_RAYTRACING_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL;
        in.Flags=D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_PREFER_FAST_TRACE;
        in.NumDescs=1;in.DescsLayout=D3D12_ELEMENTS_LAYOUT_ARRAY;in.pGeometryDescs=&g;
        build.DestAccelerationStructureData=blas[page.mesh]->GetGPUVirtualAddress();
        build.ScratchAccelerationStructureData=upload.scratch->GetGPUVirtualAddress();
        list->BuildRaytracingAccelerationStructure(&build,0,nullptr);
    }
    // All BLAS destinations and scratch allocations are disjoint. Publish
    // their read dependency together; no barrier between unrelated builds.
    std::vector<D3D12_BUFFER_BARRIER> barriers;
    barriers.reserve(runtimeMeshBatch.size());
    for(const auto slot:runtimeMeshBatch){
        D3D12_BUFFER_BARRIER b{};
        b.SyncBefore=D3D12_BARRIER_SYNC_BUILD_RAYTRACING_ACCELERATION_STRUCTURE;
        b.SyncAfter=D3D12_BARRIER_SYNC_ALL;
        b.AccessBefore=D3D12_BARRIER_ACCESS_RAYTRACING_ACCELERATION_STRUCTURE_WRITE;
        b.AccessAfter=D3D12_BARRIER_ACCESS_RAYTRACING_ACCELERATION_STRUCTURE_READ;
        b.pResource=blas[runtimeMeshPages[slot].mesh].Get();b.Size=UINT64_MAX;
        barriers.push_back(b);
    }
    D3D12_BARRIER_GROUP group{};
    group.Type=D3D12_BARRIER_TYPE_BUFFER;group.NumBarriers=UINT(barriers.size());group.pBufferBarriers=barriers.data();
    list->Barrier(1,&group);
    // The shared resources still require the original inter-queue ordering.
    // Only the redundant per-page serialization has been removed.
    if(compute.serial)direct.Wait(compute,compute.serial);
    if(copy.serial)direct.Wait(copy,copy.serial);
    commands.Submit(direct);
    const auto fence=direct.Signal();
    for(auto slot:runtimeMeshBatch)runtimeMeshUploads[slot].fence=fence;
    compute.Wait(direct,fence);copy.Wait(direct,fence);
    residency.Submitted(direct.serial);
    runtimeMeshBatch.clear();
}
bool Graphics::Impl::RuntimeMeshReady(uint32_t mesh){
    const auto* page=RuntimePage(mesh);if(!page)return false;
    auto& upload=runtimeMeshUploads[mesh-runtimeMeshPages.front().mesh];
    if(!upload.fence||upload.retiring||direct.fence->GetCompletedValue()<upload.fence)return false;
    return true;
}
void Graphics::SetSoilSpray(std::span<const SoilSprayBlock> blocks){
    impl_->soilSpray.assign(blocks.begin(),blocks.end());
}
void Graphics::BeginRuntimeMeshBatch(){impl_->BeginRuntimeMeshBatch();}
void Graphics::EndRuntimeMeshBatch(){impl_->EndRuntimeMeshBatch();}
std::optional<uint32_t> Graphics::CreateRuntimeMesh(std::span<const Vertex> v){return impl_->CreateRuntimeMesh(v);}
bool Graphics::RuntimeMeshReady(uint32_t mesh){return impl_->RuntimeMeshReady(mesh);}
void Graphics::ReleaseRuntimeMesh(uint32_t mesh){impl_->ReleaseRuntimeMesh(mesh);}

}
