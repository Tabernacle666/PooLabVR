#pragma once
#include "SocialGroom.h"
#include <nvapi.h>
#include <cstdio>
#include <cstring>
#include <chrono>
namespace OASIS {
void DiagnosticLine(const char*) noexcept;
struct SocialGroomDX {
    using Resource=Microsoft::WRL::ComPtr<ID3D12Resource>;
    Resource indexStage,indexGPU;
    unsigned copySlot=~0u;
    bool indexed=false;
    Resource dynamics,limitsGPU;
    unsigned lastRevision=0,lastReset=0;
    bool simulated=false;
    float lastStep=0;
    Resource endpoints,scratch,blas,tlas,upload[3],hits[3];
    Resource historyOwner[3];
    unsigned lastSlot=3,lastWidth=0,lastHeight=0;
    UINT64 shadowTick=0;
    float oldVP[64]{},oldEyes[16]{},oldLamp[4]{};
    UINT64 capacity[3]{};
    Microsoft::WRL::ComPtr<ID3D12RootSignature> root;
    Microsoft::WRL::ComPtr<ID3D12PipelineState> expand,primary,shadowPass,draw,castShade,hud;
    NVAPI_D3D12_RAYTRACING_GEOMETRY_DESC_EX geom{};
    NVAPI_D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_DESC_EX bottom{};
    D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_DESC top{};
    unsigned currentViews=0,currentSamples=0;
    static void nv(NvAPI_Status status,const char* label){
        if(status!=NVAPI_OK){
            char error[160];std::snprintf(error,sizeof error,"Lara RTX LSS %s (NVAPI %d)",label,int(status));
            DiagnosticLine(error);Fail(error);
        }
    }
    static void check(HRESULT hr,const char* label){if(FAILED(hr))Fail(label);}
    static void write(ID3D12Resource* r,const void* src,size_t size){
        void* ptr=nullptr;D3D12_RANGE empty{0,0};
        check(r->Map(0,&empty,&ptr),"Lara RTX upload map");
        std::memcpy(ptr,src,size);r->Unmap(0,nullptr);
    }
    template<class Load> void init(ID3D12Device10* dev,Load load,unsigned views,unsigned samples){
        using namespace SocialGroom;
        nv(NvAPI_Initialize(),"init");
        NvU32 caps=0;
        nv(NvAPI_D3D12_GetRaytracingCaps(dev,NVAPI_D3D12_RAYTRACING_CAPS_TYPE_LINEAR_SWEPT_SPHERES,&caps,sizeof caps),"capability check");
        if(!(caps&NVAPI_D3D12_RAYTRACING_LINEAR_SWEPT_SPHERES_CAP_STANDARD))Fail("Lara requires NVIDIA RTX LSS support");
        D3D12_ROOT_PARAMETER param[13]{};
        for(unsigned i=0;i<5;i++){
            param[i].ParameterType=i==0?D3D12_ROOT_PARAMETER_TYPE_CBV:i==4?D3D12_ROOT_PARAMETER_TYPE_UAV:D3D12_ROOT_PARAMETER_TYPE_SRV;
            param[i].Descriptor.ShaderRegister=i>0&&i<4?i-1:0;
        }
        param[5].ParameterType=D3D12_ROOT_PARAMETER_TYPE_UAV;param[5].Descriptor.ShaderRegister=1;
        param[6].ParameterType=D3D12_ROOT_PARAMETER_TYPE_SRV;param[6].Descriptor.ShaderRegister=3;
        D3D12_DESCRIPTOR_RANGE ranges[2]{};
        for(unsigned j=0;j<2;j++){
            ranges[j]={D3D12_DESCRIPTOR_RANGE_TYPE_SRV,1,4+j,0,0};
            param[7+j].ParameterType=D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
            param[7+j].DescriptorTable={1,&ranges[j]};
        }
        param[9].ParameterType=D3D12_ROOT_PARAMETER_TYPE_UAV;
        param[9].Descriptor.ShaderRegister=2;
        for(unsigned j=10;j<=11;j++){
            param[j].ParameterType=D3D12_ROOT_PARAMETER_TYPE_UAV;
            param[j].Descriptor.ShaderRegister=j-7;
        }
        param[12].ParameterType=D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
        param[12].Constants={1,0,1};
        D3D12_ROOT_SIGNATURE_DESC desc{13,param,0,nullptr,D3D12_ROOT_SIGNATURE_FLAG_NONE};
        Microsoft::WRL::ComPtr<ID3DBlob> sig;
        check(D3D12SerializeRootSignature(&desc,D3D_ROOT_SIGNATURE_VERSION_1,&sig,nullptr),"Groom root serialization");
        check(dev->CreateRootSignature(0,sig->GetBufferPointer(),sig->GetBufferSize(),IID_PPV_ARGS(&root)),"Groom root");
        auto cs=load(L"GroomExpand"),vs=load(L"GroomVS"),ps=load(L"GroomPS");
        D3D12_COMPUTE_PIPELINE_STATE_DESC compute{};
        compute.pRootSignature=root.Get();compute.CS={cs.data(),cs.size()};
        check(dev->CreateComputePipelineState(&compute,IID_PPV_ARGS(&expand)),"Groom expansion pipeline");
        graphics_internal::PresentPipeline p{};
        p.root.data=root.Get();p.vs.data={vs.data(),vs.size()};p.ps.data={ps.data(),ps.size()};
        p.mask.data=UINT_MAX;p.raster.data.FillMode=D3D12_FILL_MODE_SOLID;p.raster.data.CullMode=D3D12_CULL_MODE_NONE;
        p.raster.data.DepthClipEnable=TRUE;p.raster.data.MultisampleEnable=samples>1;
        p.depth.data.DepthEnable=TRUE;p.depth.data.DepthWriteMask=D3D12_DEPTH_WRITE_MASK_ALL;
        p.depth.data.DepthFunc=D3D12_COMPARISON_FUNC_GREATER_EQUAL;
        p.topology.data=D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        p.formats.data.NumRenderTargets=1;p.formats.data.RTFormats[0]=DXGI_FORMAT_R16G16B16A16_FLOAT;
        p.depthFormat.data=DXGI_FORMAT_D32_FLOAT;p.samples.data={samples,0};
        for(auto& b:p.blend.data.RenderTarget){
            b.SrcBlend=b.SrcBlendAlpha=D3D12_BLEND_ONE;b.DestBlend=b.DestBlendAlpha=D3D12_BLEND_ZERO;
            b.BlendOp=b.BlendOpAlpha=D3D12_BLEND_OP_ADD;b.LogicOp=D3D12_LOGIC_OP_NOOP;
            b.RenderTargetWriteMask=D3D12_COLOR_WRITE_ENABLE_ALL;
        }
        D3D12_VIEW_INSTANCE_LOCATION eyes[4]{};
        for(unsigned i=0;i<views;i++)eyes[i]={0,i};
        p.views.data={views,eyes,D3D12_VIEW_INSTANCING_FLAG_NONE};
        D3D12_PIPELINE_STATE_STREAM_DESC stream{sizeof p,&p};
        NVAPI_D3D12_SET_CREATE_PIPELINE_STATE_OPTIONS_PARAMS opt{};
        opt.version=NVAPI_D3D12_SET_CREATE_PIPELINE_STATE_OPTIONS_PARAMS_VER;
        opt.flags=NVAPI_D3D12_PIPELINE_CREATION_STATE_FLAGS_ENABLE_LSS_SUPPORT;
        nv(NvAPI_D3D12_SetCreatePipelineStateOptions(dev,&opt),"pipeline opt-in");
        auto trace=load(L"GroomPrimary");
        compute.CS={trace.data(),trace.size()};
        auto traceHr=dev->CreateComputePipelineState(&compute,IID_PPV_ARGS(&primary));
        auto shadowCode=load(L"GroomShadow");
        compute.CS={shadowCode.data(),shadowCode.size()};
        auto shadowHr=dev->CreateComputePipelineState(&compute,IID_PPV_ARGS(&shadowPass));
        opt.flags=0;nv(NvAPI_D3D12_SetCreatePipelineStateOptions(dev,&opt),"pipeline reset");
        check(shadowHr,"Groom LSS shadow pipeline");
        auto hr=dev->CreatePipelineState(&stream,IID_PPV_ARGS(&draw));
        check(traceHr,"Groom LSS primary pipeline");check(hr,"Groom LSS pipeline");
        p.depth.data.DepthWriteMask=D3D12_DEPTH_WRITE_MASK_ZERO;
        p.depth.data.DepthFunc=D3D12_COMPARISON_FUNC_ALWAYS;
        check(dev->CreatePipelineState(&stream,IID_PPV_ARGS(&hud)),"Hair lab");
        p.depth.data.DepthFunc=D3D12_COMPARISON_FUNC_GREATER_EQUAL;
        for(auto& b:p.blend.data.RenderTarget){
            b.BlendEnable=TRUE;b.SrcBlend=D3D12_BLEND_ZERO;b.DestBlend=D3D12_BLEND_INV_SRC_ALPHA;
            b.SrcBlendAlpha=D3D12_BLEND_ZERO;b.DestBlendAlpha=D3D12_BLEND_ONE;
        }
        check(dev->CreatePipelineState(&stream,IID_PPV_ARGS(&castShade)),"Hair receiver shadows");
        currentViews=views;currentSamples=samples;
        UINT64 bytes=0;
        auto buffer=[&](Resource& dst,UINT64 size,D3D12_RESOURCE_STATES state){
            D3D12_HEAP_PROPERTIES heap{};
            bool cpu=state==D3D12_RESOURCE_STATE_GENERIC_READ;
            heap.Type=cpu?D3D12_HEAP_TYPE_UPLOAD:D3D12_HEAP_TYPE_DEFAULT;
            heap.CreationNodeMask=heap.VisibleNodeMask=1;
            D3D12_RESOURCE_DESC d{};d.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;d.Width=size;
            d.Height=d.DepthOrArraySize=d.MipLevels=1;d.SampleDesc.Count=1;d.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
            if(!cpu)d.Flags=D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
            check(dev->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&d,state,nullptr,IID_PPV_ARGS(&dst)),"Groom buffer");
            bytes+=size;
        };
        for(auto& u:upload)buffer(u,1536+sizeof(Point)*(nodes)+sizeof(unsigned)*32*20,D3D12_RESOURCE_STATE_GENERIC_READ);
        // Keep the complete LSS input GPU-local, including both ends of every segment.
        wchar_t mode[4]{};
        indexed=GetEnvironmentVariableW(L"OASIS_LSS_VRAM_INDICES",mode,4)==1&&mode[0]==L'1';
        const unsigned vertices=indexed?segments+scalp+brows+axilla:2*segments;
        if(indexed){
            std::vector<unsigned> starts(segments);
            for(unsigned i=0;i<segments;i++){
                unsigned f=i<1920000?i/16:i<3120000?120000+(i-1920000)/40:150000+(i-3120000)/4;
                starts[i]=i+f;
            }
            buffer(indexStage,UINT64(segments)*4,D3D12_RESOURCE_STATE_GENERIC_READ);
            buffer(indexGPU,UINT64(segments)*4,D3D12_RESOURCE_STATE_COPY_DEST);
            write(indexStage.Get(),starts.data(),starts.size()*4);
            indexGPU->SetName(L"Social Groom static VRAM LSS indices");
        }
        buffer(dynamics,UINT64(guidePoints)*2*sizeof(Point),D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        buffer(limitsGPU,8*6*sizeof(UINT),D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        buffer(endpoints,UINT64(vertices)*16,D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        geom.type=NVAPI_D3D12_RAYTRACING_GEOMETRY_TYPE_LSS_EX;
        geom.flags=D3D12_RAYTRACING_GEOMETRY_FLAG_OPAQUE;
        endpoints->SetName(L"Social Groom LSS endpoints");
        auto& g=geom.lss;g.vertexCount=vertices;
        g.primitiveCount=segments;
        g.vertexPositionBuffer={endpoints->GetGPUVirtualAddress(),16};g.vertexPositionFormat=DXGI_FORMAT_R32G32B32_FLOAT;
        g.vertexRadiusBuffer={endpoints->GetGPUVirtualAddress()+12,16};g.vertexRadiusFormat=DXGI_FORMAT_R32_FLOAT;
        g.endcapMode=NVAPI_D3D12_RAYTRACING_LSS_ENDCAP_MODE_CHAINED;
        g.primitiveFormat=NVAPI_D3D12_RAYTRACING_LSS_PRIMITIVE_FORMAT_LIST;
        if(indexed){
            g.indexBuffer={indexGPU->GetGPUVirtualAddress(),4};
            g.indexCount=segments;g.indexFormat=DXGI_FORMAT_R32_UINT;
            g.primitiveFormat=NVAPI_D3D12_RAYTRACING_LSS_PRIMITIVE_FORMAT_SUCCESSIVE_IMPLICIT;
        }
        auto& input=bottom.inputs;input.type=D3D12_RAYTRACING_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL;
        input.numDescs=1;input.pGeometryDescs=&geom;input.geometryDescStrideInBytes=sizeof geom;
        input.flags=static_cast<decltype(input.flags)>(
            NVAPI_D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_ALLOW_UPDATE_EX |
            NVAPI_D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_PREFER_FAST_TRACE_EX);
        NVAPI_GET_RAYTRACING_ACCELERATION_STRUCTURE_PREBUILD_INFO_EX_PARAMS query{};
        query.version=NVAPI_GET_RAYTRACING_ACCELERATION_STRUCTURE_PREBUILD_INFO_EX_PARAMS_VER;
        D3D12_RAYTRACING_ACCELERATION_STRUCTURE_PREBUILD_INFO bi{},ti{};
        query.pDesc=&input;query.pInfo=&bi;
        nv(NvAPI_D3D12_GetRaytracingAccelerationStructurePrebuildInfoEx(dev,&query),"BLAS size");
        if(!bi.ResultDataMaxSizeInBytes)Fail("Empty LSS BLAS");
        buffer(blas,bi.ResultDataMaxSizeInBytes,D3D12_RESOURCE_STATE_RAYTRACING_ACCELERATION_STRUCTURE);
        bottom.destAccelerationStructureData=blas->GetGPUVirtualAddress();
        top.Inputs.Type=D3D12_RAYTRACING_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL;
        top.Inputs.NumDescs=1;top.Inputs.InstanceDescs=upload[0]->GetGPUVirtualAddress()+1280;
        dev->GetRaytracingAccelerationStructurePrebuildInfo(&top.Inputs,&ti);
        buffer(tlas,ti.ResultDataMaxSizeInBytes,D3D12_RESOURCE_STATE_RAYTRACING_ACCELERATION_STRUCTURE);
        buffer(scratch,std::max({bi.ScratchDataSizeInBytes,bi.UpdateScratchDataSizeInBytes,ti.ScratchDataSizeInBytes}),D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        blas->SetName(L"Social Groom LSS BLAS");
        tlas->SetName(L"Social Groom LSS TLAS");
        top.DestAccelerationStructureData=tlas->GetGPUVirtualAddress();
        top.ScratchAccelerationStructureData=bottom.scratchAccelerationStructureData=scratch->GetGPUVirtualAddress();
        char line[256];std::snprintf(line,sizeof line,"Lara RTX LSS prebuild guides=%u scalp=%u brow=%u axilla=%u segments=%u requested_bytes=%llu",guides,scalp,brows,axilla,segments,(unsigned long long)bytes);
        DiagnosticLine(line);
    }
    // Read only on reuse of the fenced frame slot, just like the guide upload.
    Microsoft::WRL::ComPtr<ID3D12QueryHeap> stamps,coverage;
    UINT64 passed=0;
    Resource times[3];
    UINT64 hz=0;
    bool attempted=false, pending[3]{};
    unsigned framesLogged=0;
    ULONGLONG nextLog=0;
    double peak[5]{};
    unsigned slotStyle[3]{},slotBuild[3]{},peakStyle=0,peakBuild=0;
    SocialGroom::Lab captured[3]{}, previousLab{};
    unsigned previousStyle=~0u;
    double stages[5]{};
    UINT64 peakCoverage=0;
    void overlay(unsigned char* dest,const SocialGroom::Lab& state,unsigned style){
        constexpr unsigned glyph[]={0x699996u,0x262227u,0x69124fu,0xe1611eu,0x99f111u,0xf8e11eu,0x68e996u,0xf12444u,0x696996u,0x699716u,0x699f99u,0xe9e99eu,0x788887u,0xe9999eu,0xf8e88fu,0xf8e888u,0x788b97u,0x99f999u,0x722227u,0x111196u,0x9acaa9u,0x88888fu,0x9ff999u,0x9db999u,0x699996u,0xe99e88u,0x6999b7u,0xe99ea9u,0x78611eu,0xf22222u,0x999996u,0x999966u,0x999ff9u,0x996699u,0x996222u,0xf1248fu,0x000000u,0x000022u,0x112488u,0x000f00u,0x042124u,0x069600u};
        constexpr char letters[]="0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ ./->*";
        auto row=[&](int n,const char* msg){
            for(int i=0;i<32&&msg[i];++i){
                auto ptr=std::strchr(letters,msg[i]);
                if(ptr){unsigned word=glyph[ptr-letters]|0x40000000u;std::memcpy(dest+4*(32*n+i),&word,4);}
            }
        };
        std::memset(dest,0,32*20*4);
        char buf[128];
        std::snprintf(buf,sizeof buf,"GPU %.2F MS  STYLE %u",double(SocialGroom::frameMs.load()),style);row(0,buf);
        std::snprintf(buf,sizeof buf,"RAY %.2F  SHADE %.2F",stages[3],stages[4]);row(1,buf);
        std::snprintf(buf,sizeof buf,"SIM %.2F  AS %.2F",stages[0],stages[1]+stages[2]);row(2,buf);
        for(int i=0;i<state.count;i++){
            std::snprintf(buf,sizeof buf,"%c%c%-12s %3u /%3u",state.cursor==unsigned(i)?'>':' ',state.tested&(1u<<i)?'*':' ',state.labels[i],state.value[i],state.high[i]);row(i+3,buf);
        }
        row(19,"* TESTED   0 OFF  1 ON");
    }
    void beginTiming(ID3D12Device10* dev,ID3D12CommandQueue* queue,unsigned slot){
        if(!attempted){
            attempted=true;
            D3D12_QUERY_HEAP_DESC desc{D3D12_QUERY_HEAP_TYPE_TIMESTAMP,18,0};
            D3D12_QUERY_HEAP_DESC occ{D3D12_QUERY_HEAP_TYPE_OCCLUSION,3,0};
            if(FAILED(dev->CreateQueryHeap(&occ,IID_PPV_ARGS(&coverage))))return;
            if(FAILED(queue->GetTimestampFrequency(&hz))||!hz||
               FAILED(dev->CreateQueryHeap(&desc,IID_PPV_ARGS(&stamps))))return;
            D3D12_HEAP_PROPERTIES heap{};
            heap.Type=D3D12_HEAP_TYPE_READBACK;
            heap.CreationNodeMask=heap.VisibleNodeMask=1;
            D3D12_RESOURCE_DESC d{};
            d.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;d.Width=7*sizeof(UINT64);
            d.Height=d.DepthOrArraySize=d.MipLevels=1;d.SampleDesc.Count=1;
            d.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
            for(auto& t:times)if(FAILED(dev->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&d,
                D3D12_RESOURCE_STATE_COPY_DEST,nullptr,IID_PPV_ARGS(&t)))){stamps.Reset();return;}
        }
        if(!stamps||!pending[slot])return;
        UINT64 ticks[7]{};
        D3D12_RANGE range{0,sizeof ticks},empty{};
        void* ptr=nullptr;
        if(FAILED(times[slot]->Map(0,&range,&ptr)))return;
        std::memcpy(ticks,ptr,sizeof ticks);times[slot]->Unmap(0,&empty);
        for(int i=0;i<5;i++)if(ticks[i+1]<ticks[i])return;
        const auto& state=captured[slot];
        bool change=previousLab.serial!=state.serial||previousStyle!=slotStyle[slot]||previousLab.visible!=state.visible;
        if(change){
            framesLogged=0;passed=0;for(auto& v:peak)v=0;
            previousLab=state;previousStyle=slotStyle[slot];
        }
        for(int i=0;i<5;i++)stages[i]=1000.*double(ticks[i+1]-ticks[i])/double(hz);
        if(1000.*double(ticks[4]-ticks[3])/double(hz)>=peak[3]){
            peakStyle=slotStyle[slot];peakBuild=slotBuild[slot];peakCoverage=ticks[6];
        }
        for(int i=0;i<5;i++)peak[i]=std::max(peak[i],1000.*double(ticks[i+1]-ticks[i])/double(hz));
        passed+=ticks[6];
        ++framesLogged;
        auto now=GetTickCount64();
        if(!change&&now<nextLog)return;
        nextLog=now+1000;
        wchar_t path[4096]{};
        auto len=GetEnvironmentVariableW(L"OASIS_SOCIAL_GPU_LOG",path,4096);
        FILE* fp=nullptr;
        if(len&&len<4096&&_wfopen_s(&fp,path,L"ab")==0){
            std::fprintf(fp,"rtx_lss uptime_ms=%llu samples=%u peak_ms expand=%.3f blas=%.3f tlas=%.3f primary=%.3f shadow_shade=%.3f visible_samples_avg=%llu vram_indices=%u primary_peak_style=%u primary_peak_rebuild=%u primary_peak_visible=%llu\r\n",
                now,framesLogged,peak[0],peak[1],peak[2],peak[3],peak[4],passed/framesLogged,unsigned(indexed),peakStyle,peakBuild,peakCoverage);
            std::fprintf(fp,"hair_lab uptime_ms=%llu serial=%u visible=%u row=%u tested=%u style=%u gpu_latest_ms=%.3f last_ms expand=%.3f blas=%.3f tlas=%.3f primary=%.3f shadow_shade=%.3f",now,state.serial,unsigned(state.visible),state.cursor,state.tested,slotStyle[slot],double(SocialGroom::frameMs.load()),stages[0],stages[1],stages[2],stages[3],stages[4]);
            for(int i=0;i<state.count-1;i++){
                std::fputc(' ',fp);
                for(auto key=state.labels[i];*key;++key)std::fputc(*key==' '?'_':*key,fp);
                std::fprintf(fp,"=%u",state.value[i]);
            }
            std::fprintf(fp,"\r\n");
            std::fclose(fp);
        }
        framesLogged=0;passed=0;for(auto& v:peak)v=0;
    }
    bool logged=false;
    template<class Load,class Camera,class Lights>
    void record(ID3D12Device10* dev,ID3D12CommandQueue* queue,ID3D12GraphicsCommandList7* l,Load load,unsigned views,unsigned samples,
                const Camera& camera,const Lights& lights,unsigned slot,D3D12_CPU_DESCRIPTOR_HANDLE color,D3D12_CPU_DESCRIPTOR_HANDLE depth,ID3D12Resource* zBuffer,D3D12_GPU_DESCRIPTOR_HANDLE zSrv){
        using namespace SocialGroom;
        std::unique_lock lock(SocialGroom::mutex);
        if(packet.empty())return;
        if(packet.size()!=nodes)Fail("Incomplete Lara groom packet");
        if(slot>=3||views==0||views>4)Fail("Invalid groom frame or view index");
        if(!root)init(dev,load,views,samples);
        if(currentViews!=views||currentSamples!=samples)Fail("Lara groom view configuration changed");
        auto stamp=[&](UINT i){if(stamps)l->EndQuery(stamps.Get(),D3D12_QUERY_TYPE_TIMESTAMP,6*slot+i);};
        const UINT width=camera.dimensions.x,height=camera.dimensions.y;
        const UINT64 bytes=UINT64(width)*height*views*8;
        if(!bytes)return;
        if(bytes>capacity[slot]){
            D3D12_HEAP_PROPERTIES heap{};heap.Type=D3D12_HEAP_TYPE_DEFAULT;
            heap.CreationNodeMask=heap.VisibleNodeMask=1;
            D3D12_RESOURCE_DESC d{};d.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;
            d.Width=bytes;d.Height=d.DepthOrArraySize=d.MipLevels=1;
            d.SampleDesc.Count=1;d.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
            d.Flags=D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
            hits[slot].Reset();
            check(dev->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&d,D3D12_RESOURCE_STATE_UNORDERED_ACCESS,
                nullptr,IID_PPV_ARGS(&hits[slot])),"Groom hit buffer");
            hits[slot]->SetName(L"Social Groom stereo primary hits");
            capacity[slot]=bytes;
        }
        auto u=upload[slot].Get();
        if(u->GetDesc().Width<1536+(nodes)*sizeof(Point))Fail("Groom layout changed during session");
        void* mapped=nullptr;D3D12_RANGE empty{0,0};check(u->Map(0,&empty,&mapped),"Groom frame map");
        auto data=static_cast<unsigned char*>(mapped);
        std::memcpy(data,camera.vp,views*64);std::memcpy(data+256,camera.inverseVP,views*64);
        std::memcpy(data+512,camera.eye,views*16);
        float source[4]={-2.24f,3.2f,3.18f,1};
        float best=100;
        for(auto& light:lights){
            auto v=light.position;
            float dist=v.x*v.x+(v.z-5.7f)*(v.z-5.7f);
            if(v.y>1.8f&&v.y<9&&dist<best){source[0]=v.x;source[1]=v.y;source[2]=v.z;best=dist;}
        }
        std::memcpy(data+576,source,16);
        std::memcpy(data+592,headFrame,sizeof headFrame);
        const UINT extents[4]={width,height,views,indexed?1u:0u};
        std::memcpy(data+640,extents,sizeof extents);
        const unsigned frameStyle=styleIndex;
        const auto settings=lab;
        beginTiming(dev,queue,slot);
        captured[slot]=settings;
        std::memcpy(data+816,settings.value,64);
        if(settings.visible)overlay(data+1536+sizeof(Point)*nodes,settings,frameStyle);
        const bool reset=!simulated||lastReset!=resetRevision;
        const bool advance=reset||lastRevision!=revision;
        const float step=simulationStep;
        const float args[]={step,std::exp(-6.f*step)*(lastStep>0?step/lastStep:1.f),bodyScale,float(styleIndex)};
        std::memcpy(data+656,contacts,sizeof contacts);
        std::memcpy(data+784,args,sizeof args);
        if(advance)lastStep=step;
        lastReset=resetRevision;lastRevision=revision;simulated=true;
        UINT64 tick=std::chrono::duration_cast<std::chrono::duration<UINT64,std::ratio<1,24>>>(
            std::chrono::steady_clock::now().time_since_epoch()).count();
        bool reuse=settings.value[1]&&previousLab.serial==settings.serial&&!reset&&lastSlot<3&&lastSlot!=slot&&lastWidth==width&&lastHeight==height&&tick==shadowTick&&
            std::memcmp(oldLamp,source,sizeof oldLamp)==0;
        shadowTick=tick;
        historyOwner[slot]=reuse?hits[lastSlot]:hits[slot];
        UINT temporal[]={samples,reuse?1u:0u,reset?1u:0u,advance?1u:0u};
        float accessory[4]={catBand?1.f:0.f,0,0,0};
        std::memcpy(data+800,accessory,sizeof accessory);
        std::memcpy(data+912,temporal,16);
        std::memcpy(data+928,oldVP,sizeof oldVP);
        std::memcpy(data+1184,oldEyes,sizeof oldEyes);
        std::memcpy(oldVP,camera.vp,views*64);std::memcpy(oldEyes,camera.eye,views*16);
        std::memcpy(oldLamp,source,sizeof oldLamp);
        lastSlot=slot;lastWidth=width;lastHeight=height;
        D3D12_RAYTRACING_INSTANCE_DESC inst{};
        std::memcpy(inst.Transform,headFrame,sizeof headFrame);
        inst.InstanceMask=255;inst.AccelerationStructure=bottom.destAccelerationStructureData;
        std::memcpy(data+1280,&inst,sizeof inst);
        top.Inputs.InstanceDescs=u->GetGPUVirtualAddress()+1280;
        std::memcpy(data+1536,packet.data(),(nodes)*sizeof(Point));u->Unmap(0,nullptr);lock.unlock();

        slotStyle[slot]=frameStyle;slotBuild[slot]=reset||settings.value[7];
        auto transition=[&](bool writing){
            D3D12_RESOURCE_BARRIER b{};b.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
            b.Transition.pResource=endpoints.Get();
            auto read=D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE|D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
            b.Transition.StateBefore=writing?read:D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
            b.Transition.StateAfter=writing?D3D12_RESOURCE_STATE_UNORDERED_ACCESS:read;
            l->ResourceBarrier(1,&b);
        };
        auto sync=[&](){D3D12_RESOURCE_BARRIER b{};b.Type=D3D12_RESOURCE_BARRIER_TYPE_UAV;l->ResourceBarrier(1,&b);};
        l->SetComputeRootSignature(root.Get());l->SetPipelineState(expand.Get());
        l->SetComputeRootShaderResourceView(1,u->GetGPUVirtualAddress()+1536);
        l->SetComputeRootUnorderedAccessView(4,endpoints->GetGPUVirtualAddress());
        if(indexStage&&copySlot==~0u){
            l->CopyBufferRegion(indexGPU.Get(),0,indexStage.Get(),0,UINT64(segments)*4);
            D3D12_RESOURCE_BARRIER barrier{};
            barrier.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
            barrier.Transition.pResource=indexGPU.Get();
            barrier.Transition.StateBefore=D3D12_RESOURCE_STATE_COPY_DEST;
            barrier.Transition.StateAfter=D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
            l->ResourceBarrier(1,&barrier);
            copySlot=slot;
        }else if(indexStage&&slot==copySlot)indexStage.Reset();
        l->SetComputeRootConstantBufferView(0,u->GetGPUVirtualAddress());
        stamp(0);
        l->SetComputeRootUnorderedAccessView(10,dynamics->GetGPUVirtualAddress());
        l->SetComputeRootUnorderedAccessView(11,limitsGPU->GetGPUVirtualAddress());
        l->SetComputeRoot32BitConstant(12,1,0);
        l->Dispatch(1,1,1);sync();
        l->SetComputeRoot32BitConstant(12,0,0);
        l->Dispatch((guides+brows+axilla+127)/128,1,1);sync();transition(false);stamp(1);
        // A refit preserves the old partition. Rebuild after a new groom or discontinuity.
        if(reset||settings.value[7]){
            bottom.sourceAccelerationStructureData=0;
            bottom.inputs.flags=static_cast<decltype(bottom.inputs.flags)>(bottom.inputs.flags &
                ~NVAPI_D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_PERFORM_UPDATE_EX);
        }
        NVAPI_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_EX_PARAMS b{};
        b.version=NVAPI_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_EX_PARAMS_VER;b.pDesc=&bottom;
        nv(NvAPI_D3D12_BuildRaytracingAccelerationStructureEx(l,&b),"record LSS BLAS");
        // Resume in-place refits until the next discontinuity.
        if(!bottom.sourceAccelerationStructureData){
            bottom.sourceAccelerationStructureData=bottom.destAccelerationStructureData;
            bottom.inputs.flags=static_cast<decltype(bottom.inputs.flags)>(bottom.inputs.flags |
                NVAPI_D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_PERFORM_UPDATE_EX);
        }
        sync();stamp(2);l->BuildRaytracingAccelerationStructure(&top,0,nullptr);sync();stamp(3);
        auto hitTransition=[&](bool reading){
            D3D12_RESOURCE_BARRIER barrier{};
            barrier.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
            barrier.Transition.pResource=hits[slot].Get();
            barrier.Transition.StateBefore=reading?D3D12_RESOURCE_STATE_UNORDERED_ACCESS:D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
            barrier.Transition.StateAfter=reading?D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE:D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
            l->ResourceBarrier(1,&barrier);
        };
        auto depthRead=[&](bool read){
            D3D12_TEXTURE_BARRIER z{};
            z.SyncBefore=read?D3D12_BARRIER_SYNC_DEPTH_STENCIL:D3D12_BARRIER_SYNC_COMPUTE_SHADING;
            z.SyncAfter=read?D3D12_BARRIER_SYNC_COMPUTE_SHADING:D3D12_BARRIER_SYNC_DEPTH_STENCIL;
            z.AccessBefore=read?D3D12_BARRIER_ACCESS_DEPTH_STENCIL_WRITE:D3D12_BARRIER_ACCESS_SHADER_RESOURCE;
            z.AccessAfter=read?D3D12_BARRIER_ACCESS_SHADER_RESOURCE:D3D12_BARRIER_ACCESS_DEPTH_STENCIL_WRITE;
            z.LayoutBefore=read?D3D12_BARRIER_LAYOUT_DEPTH_STENCIL_WRITE:D3D12_BARRIER_LAYOUT_SHADER_RESOURCE;
            z.LayoutAfter=read?D3D12_BARRIER_LAYOUT_SHADER_RESOURCE:D3D12_BARRIER_LAYOUT_DEPTH_STENCIL_WRITE;
            z.pResource=zBuffer;z.Subresources.IndexOrFirstMipLevel=0xffffffffu;
            D3D12_BARRIER_GROUP group{};group.Type=D3D12_BARRIER_TYPE_TEXTURE;group.NumBarriers=1;group.pTextureBarriers=&z;
            l->Barrier(1,&group);
        };
        l->OMSetRenderTargets(0,nullptr,FALSE,nullptr);depthRead(true);
        // Rebind the compute state after the vendor BLAS build.
        l->SetComputeRootSignature(root.Get());
        l->SetPipelineState(primary.Get());
        l->SetComputeRootUnorderedAccessView(11,limitsGPU->GetGPUVirtualAddress());
        l->SetComputeRootConstantBufferView(0,u->GetGPUVirtualAddress());
        l->SetComputeRootShaderResourceView(2,tlas->GetGPUVirtualAddress());
        l->SetComputeRootDescriptorTable(7,zSrv);
        l->SetComputeRootDescriptorTable(8,zSrv);
        l->SetComputeRootUnorderedAccessView(9,historyOwner[slot]->GetGPUVirtualAddress());
        l->SetComputeRootUnorderedAccessView(5,hits[slot]->GetGPUVirtualAddress());
        l->Dispatch((width+7)/8,(height+7)/8,views);
        depthRead(false);sync();stamp(4);
        if(settings.value[0]||settings.value[1]){
            l->SetPipelineState(shadowPass.Get());
            l->Dispatch((width+7)/8,(height+7)/8,views);
        }
        hitTransition(true);
        l->OMSetRenderTargets(1,&color,FALSE,&depth);l->SetGraphicsRootSignature(root.Get());l->SetPipelineState(draw.Get());
        l->SetGraphicsRootConstantBufferView(0,u->GetGPUVirtualAddress());
        l->SetGraphicsRootShaderResourceView(3,endpoints->GetGPUVirtualAddress());
        l->SetGraphicsRootShaderResourceView(6,hits[slot]->GetGPUVirtualAddress());
        l->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        l->SetGraphicsRootShaderResourceView(1,u->GetGPUVirtualAddress()+1536+sizeof(Point)*nodes);
        if(settings.value[0]){
            l->SetPipelineState(castShade.Get());l->SetGraphicsRoot32BitConstant(12,1,0);
            l->DrawInstanced(3,1,0,0);
        }
        l->SetPipelineState(draw.Get());l->SetGraphicsRoot32BitConstant(12,0,0);
        if(stamps)l->BeginQuery(coverage.Get(),D3D12_QUERY_TYPE_OCCLUSION,slot);
        l->DrawInstanced(3,1,0,0);
        if(stamps)l->EndQuery(coverage.Get(),D3D12_QUERY_TYPE_OCCLUSION,slot);
        if(settings.visible){
            l->SetPipelineState(hud.Get());l->SetGraphicsRoot32BitConstant(12,2,0);
            l->DrawInstanced(3,1,0,0);
        }
        hitTransition(false);transition(true);sync();stamp(5);
        if(stamps){
            l->ResolveQueryData(stamps.Get(),D3D12_QUERY_TYPE_TIMESTAMP,slot*6,6,times[slot].Get(),0);
            l->ResolveQueryData(coverage.Get(),D3D12_QUERY_TYPE_OCCLUSION,slot,1,times[slot].Get(),6*sizeof(UINT64));
            pending[slot]=true;
        }
        if(!logged){DiagnosticLine("Lara RTX LSS dispatch + stereo draw recorded");logged=true;}
    }
};
}
