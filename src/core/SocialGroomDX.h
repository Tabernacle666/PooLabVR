#pragma once
#include "SocialGroom.h"
#include <nvapi.h>
#include <cstdio>
namespace OASIS {
void DiagnosticLine(const char*) noexcept;
struct SocialGroomDX {
    using Resource=Microsoft::WRL::ComPtr<ID3D12Resource>;
    Resource endpoints,scratch,blas,tlas,instance,upload[3];
    Microsoft::WRL::ComPtr<ID3D12RootSignature> root;
    Microsoft::WRL::ComPtr<ID3D12PipelineState> expand,draw;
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
        D3D12_ROOT_PARAMETER param[5]{};
        for(unsigned i=0;i<5;i++){
            param[i].ParameterType=i==0?D3D12_ROOT_PARAMETER_TYPE_CBV:i==4?D3D12_ROOT_PARAMETER_TYPE_UAV:D3D12_ROOT_PARAMETER_TYPE_SRV;
            param[i].Descriptor.ShaderRegister=i>0&&i<4?i-1:0;
        }
        D3D12_ROOT_SIGNATURE_DESC desc{5,param,0,nullptr,D3D12_ROOT_SIGNATURE_FLAG_NONE};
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
        auto hr=dev->CreatePipelineState(&stream,IID_PPV_ARGS(&draw));
        opt.flags=0;nv(NvAPI_D3D12_SetCreatePipelineStateOptions(dev,&opt),"pipeline reset");
        check(hr,"Groom LSS pipeline");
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
        for(auto& u:upload)buffer(u,768+sizeof(Point)*nodes,D3D12_RESOURCE_STATE_GENERIC_READ);
        buffer(endpoints,UINT64(segments)*32,D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        geom.type=NVAPI_D3D12_RAYTRACING_GEOMETRY_TYPE_LSS_EX;
        geom.flags=D3D12_RAYTRACING_GEOMETRY_FLAG_OPAQUE;
        auto& g=geom.lss;g.vertexCount=2*segments;g.primitiveCount=segments;
        g.vertexPositionBuffer={endpoints->GetGPUVirtualAddress(),16};g.vertexPositionFormat=DXGI_FORMAT_R32G32B32_FLOAT;
        g.vertexRadiusBuffer={endpoints->GetGPUVirtualAddress()+12,16};g.vertexRadiusFormat=DXGI_FORMAT_R32_FLOAT;
        g.endcapMode=NVAPI_D3D12_RAYTRACING_LSS_ENDCAP_MODE_CHAINED;
        g.primitiveFormat=NVAPI_D3D12_RAYTRACING_LSS_PRIMITIVE_FORMAT_LIST;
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
        D3D12_RAYTRACING_INSTANCE_DESC inst{};inst.Transform[0][0]=inst.Transform[1][1]=inst.Transform[2][2]=1;
        inst.AccelerationStructure=bottom.destAccelerationStructureData;inst.InstanceMask=255;
        buffer(instance,sizeof inst,D3D12_RESOURCE_STATE_GENERIC_READ);write(instance.Get(),&inst,sizeof inst);
        top.Inputs.Type=D3D12_RAYTRACING_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL;
        top.Inputs.NumDescs=1;top.Inputs.InstanceDescs=instance->GetGPUVirtualAddress();
        dev->GetRaytracingAccelerationStructurePrebuildInfo(&top.Inputs,&ti);
        buffer(tlas,ti.ResultDataMaxSizeInBytes,D3D12_RESOURCE_STATE_RAYTRACING_ACCELERATION_STRUCTURE);
        buffer(scratch,std::max({bi.ScratchDataSizeInBytes,bi.UpdateScratchDataSizeInBytes,ti.ScratchDataSizeInBytes}),D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        top.DestAccelerationStructureData=tlas->GetGPUVirtualAddress();
        top.ScratchAccelerationStructureData=bottom.scratchAccelerationStructureData=scratch->GetGPUVirtualAddress();
        char line[256];std::snprintf(line,sizeof line,"Lara RTX LSS prebuild guides=%u scalp=%u brow=%u axilla=%u segments=%u requested_bytes=%llu",guides,scalp,brows,axilla,segments,(unsigned long long)bytes);
        DiagnosticLine(line);
    }
    // Read only on reuse of the fenced frame slot, just like the guide upload.
    Microsoft::WRL::ComPtr<ID3D12QueryHeap> stamps;
    Resource times[3];
    UINT64 hz=0;
    bool attempted=false, pending[3]{};
    unsigned framesLogged=0;
    ULONGLONG nextLog=0;
    double peak[4]{};
    void beginTiming(ID3D12Device10* dev,ID3D12CommandQueue* queue,unsigned slot){
        if(!attempted){
            attempted=true;
            D3D12_QUERY_HEAP_DESC desc{D3D12_QUERY_HEAP_TYPE_TIMESTAMP,15,0};
            if(FAILED(queue->GetTimestampFrequency(&hz))||!hz||
               FAILED(dev->CreateQueryHeap(&desc,IID_PPV_ARGS(&stamps))))return;
            D3D12_HEAP_PROPERTIES heap{};
            heap.Type=D3D12_HEAP_TYPE_READBACK;
            heap.CreationNodeMask=heap.VisibleNodeMask=1;
            D3D12_RESOURCE_DESC d{};
            d.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;d.Width=5*sizeof(UINT64);
            d.Height=d.DepthOrArraySize=d.MipLevels=1;d.SampleDesc.Count=1;
            d.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
            for(auto& t:times)if(FAILED(dev->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&d,
                D3D12_RESOURCE_STATE_COPY_DEST,nullptr,IID_PPV_ARGS(&t)))){stamps.Reset();return;}
        }
        if(!stamps||!pending[slot])return;
        UINT64 ticks[5]{};
        D3D12_RANGE range{0,sizeof ticks},empty{};
        void* ptr=nullptr;
        if(FAILED(times[slot]->Map(0,&range,&ptr)))return;
        std::memcpy(ticks,ptr,sizeof ticks);times[slot]->Unmap(0,&empty);
        for(int i=0;i<4;i++)if(ticks[i+1]<ticks[i])return;
        for(int i=0;i<4;i++)peak[i]=std::max(peak[i],1000.*double(ticks[i+1]-ticks[i])/double(hz));
        ++framesLogged;
        auto now=GetTickCount64();
        if(now<nextLog)return;
        nextLog=now+1000;
        wchar_t path[4096]{};
        auto len=GetEnvironmentVariableW(L"OASIS_SOCIAL_GPU_LOG",path,4096);
        FILE* fp=nullptr;
        if(len&&len<4096&&_wfopen_s(&fp,path,L"ab")==0){
            std::fprintf(fp,"rtx_lss uptime_ms=%llu samples=%u peak_ms expand=%.3f blas=%.3f tlas=%.3f rays_shadows=%.3f\r\n",
                now,framesLogged,peak[0],peak[1],peak[2],peak[3]);
            std::fclose(fp);
        }
        framesLogged=0;for(auto& v:peak)v=0;
    }
    bool logged=false;
    template<class Load,class Camera,class Lights>
    void record(ID3D12Device10* dev,ID3D12CommandQueue* queue,ID3D12GraphicsCommandList7* l,Load load,unsigned views,unsigned samples,
                const Camera& camera,const Lights& lights,unsigned slot,D3D12_CPU_DESCRIPTOR_HANDLE color,D3D12_CPU_DESCRIPTOR_HANDLE depth){
        using namespace SocialGroom;
        std::unique_lock lock(SocialGroom::mutex);
        if(packet.empty())return;
        if(packet.size()!=nodes)Fail("Incomplete Lara groom packet");
        if(!root)init(dev,load,views,samples);
        if(currentViews!=views||currentSamples!=samples)Fail("Lara groom view configuration changed");
        auto stamp=[&](UINT i){if(stamps)l->EndQuery(stamps.Get(),D3D12_QUERY_TYPE_TIMESTAMP,5*slot+i);};
        auto u=upload[slot].Get();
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
        std::memcpy(data+768,packet.data(),nodes*sizeof(Point));u->Unmap(0,nullptr);lock.unlock();
        beginTiming(dev,queue,slot);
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
        l->SetComputeRootShaderResourceView(1,u->GetGPUVirtualAddress()+768);
        l->SetComputeRootUnorderedAccessView(4,endpoints->GetGPUVirtualAddress());
        stamp(0);
        l->Dispatch((segments+127)/128,1,1);transition(false);stamp(1);
        NVAPI_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_EX_PARAMS b{};
        b.version=NVAPI_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_EX_PARAMS_VER;b.pDesc=&bottom;
        nv(NvAPI_D3D12_BuildRaytracingAccelerationStructureEx(l,&b),"record LSS BLAS");
        // First recording builds the BLAS. All subsequent recordings refit it in place.
        if(!bottom.sourceAccelerationStructureData){
            bottom.sourceAccelerationStructureData=bottom.destAccelerationStructureData;
            bottom.inputs.flags=static_cast<decltype(bottom.inputs.flags)>(bottom.inputs.flags |
                NVAPI_D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_PERFORM_UPDATE_EX);
        }
        sync();stamp(2);l->BuildRaytracingAccelerationStructure(&top,0,nullptr);sync();stamp(3);
        l->OMSetRenderTargets(1,&color,FALSE,&depth);l->SetGraphicsRootSignature(root.Get());l->SetPipelineState(draw.Get());
        l->SetGraphicsRootConstantBufferView(0,u->GetGPUVirtualAddress());
        l->SetGraphicsRootShaderResourceView(2,tlas->GetGPUVirtualAddress());
        l->SetGraphicsRootShaderResourceView(3,endpoints->GetGPUVirtualAddress());
        l->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        l->DrawInstanced(3,1,0,0);transition(true);sync();stamp(4);
        if(stamps){
            l->ResolveQueryData(stamps.Get(),D3D12_QUERY_TYPE_TIMESTAMP,slot*5,5,times[slot].Get(),0);
            pending[slot]=true;
        }
        if(!logged){DiagnosticLine("Lara RTX LSS dispatch + stereo draw recorded");logged=true;}
    }
};
}
