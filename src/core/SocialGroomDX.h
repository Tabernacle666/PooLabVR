#pragma once
#include "SocialGroom.h"
#include <cstdio>
namespace OASIS {
void DiagnosticLine(const char*) noexcept;
struct SocialGroomDX {
    using Resource=Microsoft::WRL::ComPtr<ID3D12Resource>;
    Resource endpoints,upload[3];
    Microsoft::WRL::ComPtr<ID3D12RootSignature> root;
    Microsoft::WRL::ComPtr<ID3D12PipelineState> expand,draw;
    unsigned currentViews=0,currentSamples=0;
    static void check(HRESULT hr,const char* label){if(FAILED(hr))Fail(label);}
    template<class Load> void init(ID3D12Device10* dev,Load load,unsigned views,unsigned samples){
        using namespace SocialGroom;
        D3D12_ROOT_PARAMETER param[5]{};
        for(unsigned i=0;i<5;i++){
            param[i].ParameterType=i==0?D3D12_ROOT_PARAMETER_TYPE_CBV:i==4?D3D12_ROOT_PARAMETER_TYPE_UAV:D3D12_ROOT_PARAMETER_TYPE_SRV;
            param[i].Descriptor.ShaderRegister=i>0&&i<4?i-1:0;
        }
        param[2].ParameterType=D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
        param[2].Constants={1,0,1};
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
        auto hr=dev->CreatePipelineState(&stream,IID_PPV_ARGS(&draw));
        check(hr,"Groom strip pipeline");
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
        buffer(endpoints,UINT64(segments+scalp+brows+axilla)*16,D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        char line[256];std::snprintf(line,sizeof line,"Lara DX12 strip prebuild guides=%u scalp=%u brow=%u axilla=%u segments=%u requested_bytes=%llu",guides,scalp,brows,axilla,segments,(unsigned long long)bytes);
        DiagnosticLine(line);
    }
    bool logged=false;
    template<class Load,class Camera,class Lights>
    void record(ID3D12Device10* dev,ID3D12GraphicsCommandList7* l,Load load,unsigned views,unsigned samples,
                const Camera& camera,const Lights& lights,unsigned slot,D3D12_CPU_DESCRIPTOR_HANDLE color,D3D12_CPU_DESCRIPTOR_HANDLE depth){
        using namespace SocialGroom;
        std::unique_lock lock(SocialGroom::mutex);
        if(packet.empty())return;
        if(packet.size()!=nodes)Fail("Incomplete Lara groom packet");
        if(!root)init(dev,load,views,samples);
        if(currentViews!=views||currentSamples!=samples)Fail("Lara groom view configuration changed");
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
        auto transition=[&](bool writing){
            D3D12_RESOURCE_BARRIER b{};b.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
            b.Transition.pResource=endpoints.Get();
            auto read=D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE|D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
            b.Transition.StateBefore=writing?read:D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
            b.Transition.StateAfter=writing?D3D12_RESOURCE_STATE_UNORDERED_ACCESS:read;
            l->ResourceBarrier(1,&b);
        };
        l->SetComputeRootSignature(root.Get());l->SetPipelineState(expand.Get());
        l->SetComputeRootShaderResourceView(1,u->GetGPUVirtualAddress()+768);
        l->SetComputeRootUnorderedAccessView(4,endpoints->GetGPUVirtualAddress());
        l->Dispatch((segments+127)/128,1,1);transition(false);
        l->OMSetRenderTargets(1,&color,FALSE,&depth);l->SetGraphicsRootSignature(root.Get());l->SetPipelineState(draw.Get());
        l->SetGraphicsRootConstantBufferView(0,u->GetGPUVirtualAddress());
        l->SetGraphicsRootShaderResourceView(3,endpoints->GetGPUVirtualAddress());
        l->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
        l->SetGraphicsRoot32BitConstant(2,0,0);
        l->DrawInstanced(34,120000,0,0);
        l->SetGraphicsRoot32BitConstant(2,1,0);
        l->DrawInstanced(82,30000,0,0);
        l->SetGraphicsRoot32BitConstant(2,2,0);
        l->DrawInstanced(10,brows+axilla,0,0);
        l->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        transition(true);
        if(!logged){DiagnosticLine("Lara DX12 strip dispatch + stereo draw recorded");logged=true;}
    }
};
}
