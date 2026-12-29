#pragma once
#include "NativeTrees.h"
#include "CanopyVS.h"
#include "CanopyPS.h"
#include <wrl/client.h>
#include <d3d12.h>
namespace Relief {
struct ForestDXR {
    using Buffer=Microsoft::WRL::ComPtr<ID3D12Resource>;
    Microsoft::WRL::ComPtr<ID3D12Device5> device;
    Microsoft::WRL::ComPtr<ID3D12GraphicsCommandList4> cmd;
    Microsoft::WRL::ComPtr<ID3D12RootSignature> root;
    Microsoft::WRL::ComPtr<ID3D12PipelineState> pipeline;
    Buffer geometry[4],normals,stand[2];
    float radii[4]{},heights[4]{};
    unsigned offsets[4]{},counts[4]{};
    std::vector<Buffer> pending;
    void init(ID3D12Device* dev,ID3D12GraphicsCommandList* list,D3D12_GRAPHICS_PIPELINE_STATE_DESC desc){
        using OASIS::Hr;
        Hr(dev->QueryInterface(IID_PPV_ARGS(&device)),"Acuité / périphérique DXR");
        Hr(list->QueryInterface(IID_PPV_ARGS(&cmd)),"Acuité / commandes DXR");
        D3D12_FEATURE_DATA_D3D12_OPTIONS5 options{};
        Hr(device->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS5,&options,sizeof(options)),"DXR");
        if(options.RaytracingTier<D3D12_RAYTRACING_TIER_1_1)OASIS::Fail("Acuité 4 : DXR 1.1 requis pour la forêt OASIS");
        D3D12_ROOT_PARAMETER params[3]{};
        params[0].ParameterType=D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;params[0].Constants={0,0,36};
        for(unsigned i=1;i<=2;++i){
            params[i].ParameterType=D3D12_ROOT_PARAMETER_TYPE_SRV;params[i].Descriptor={i-1,0};
        }
        D3D12_ROOT_SIGNATURE_DESC rs{};rs.NumParameters=3;rs.pParameters=params;
        Microsoft::WRL::ComPtr<ID3DBlob> sig;
        Hr(D3D12SerializeRootSignature(&rs,D3D_ROOT_SIGNATURE_VERSION_1,&sig,nullptr),"Signature forêt");
        Hr(device->CreateRootSignature(0,sig->GetBufferPointer(),sig->GetBufferSize(),IID_PPV_ARGS(&root)),"Signature forêt");
        desc.pRootSignature=root.Get();
        desc.VS={canopyVS,sizeof(canopyVS)};desc.PS={canopyPS,sizeof(canopyPS)};
        Hr(device->CreateGraphicsPipelineState(&desc,IID_PPV_ARGS(&pipeline)),"Pipeline forêt DXR");
    }
    Buffer buffer(UINT64 bytes,D3D12_RESOURCE_STATES state){
        Buffer b;
        D3D12_HEAP_PROPERTIES heap{};
        bool upload=state==D3D12_RESOURCE_STATE_GENERIC_READ;
        heap.Type=upload?D3D12_HEAP_TYPE_UPLOAD:D3D12_HEAP_TYPE_DEFAULT;
        D3D12_RESOURCE_DESC d{};d.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;d.Width=bytes;
        d.Height=d.DepthOrArraySize=d.MipLevels=d.SampleDesc.Count=1;d.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        if(!upload)d.Flags=D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
        OASIS::Hr(device->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&d,state,nullptr,IID_PPV_ARGS(&b)),"Mémoire forêt");
        return b;
    }
    template<class T> Buffer upload(const std::vector<T>& data){
        const auto bytes=data.size()*sizeof(T);auto b=buffer(bytes,D3D12_RESOURCE_STATE_GENERIC_READ);
        void* ptr{};D3D12_RANGE none{};
        OASIS::Hr(b->Map(0,&none,&ptr),"Envoi forêt");std::memcpy(ptr,data.data(),bytes);b->Unmap(0,nullptr);
        return b;
    }
    Buffer build(D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_INPUTS in){
        D3D12_RAYTRACING_ACCELERATION_STRUCTURE_PREBUILD_INFO info{};
        device->GetRaytracingAccelerationStructurePrebuildInfo(&in,&info);
        if(!info.ResultDataMaxSizeInBytes)OASIS::Fail("Acuité / structure DXR vide");
        Buffer out=buffer(info.ResultDataMaxSizeInBytes,D3D12_RESOURCE_STATE_RAYTRACING_ACCELERATION_STRUCTURE);
        pending.push_back(buffer(info.ScratchDataSizeInBytes,D3D12_RESOURCE_STATE_UNORDERED_ACCESS));
        D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_DESC desc{};
        desc.Inputs=in;desc.DestAccelerationStructureData=out->GetGPUVirtualAddress();
        desc.ScratchAccelerationStructureData=pending.back()->GetGPUVirtualAddress();
        cmd->BuildRaytracingAccelerationStructure(&desc,0,nullptr);
        D3D12_RESOURCE_BARRIER wait{};wait.Type=D3D12_RESOURCE_BARRIER_TYPE_UAV;wait.UAV.pResource=out.Get();
        cmd->ResourceBarrier(1,&wait);return out;
    }
    void loadModels(){
        std::vector<uint32_t> attributes;
        for(unsigned k=0;k<4;++k){
            auto model=nativeBroadleaf(k);
            radii[k]=model.radius;heights[k]=model.height;
            offsets[k]=unsigned(attributes.size());counts[k]=unsigned(model.normals.size());
            attributes.insert(attributes.end(),model.normals.begin(),model.normals.end());
            if(offsets[k]>0xffffffu)OASIS::Fail("Acuité / adresse de modèle hors format DXR");
            D3D12_RAYTRACING_GEOMETRY_DESC desc{};
            desc.Type=D3D12_RAYTRACING_GEOMETRY_TYPE_TRIANGLES;
            desc.Flags=D3D12_RAYTRACING_GEOMETRY_FLAG_OPAQUE;
            auto& tri=desc.Triangles;
            pending.push_back(upload(model.positions));
            tri.VertexBuffer={pending.back()->GetGPUVirtualAddress(),sizeof(TreePoint)};
            pending.push_back(upload(model.indices));
            tri.IndexBuffer=pending.back()->GetGPUVirtualAddress();
            tri.VertexCount=UINT(model.positions.size());tri.IndexCount=UINT(model.indices.size());
            tri.VertexFormat=DXGI_FORMAT_R32G32B32_FLOAT;tri.IndexFormat=DXGI_FORMAT_R32_UINT;
            D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_INPUTS in{};
            in.Type=D3D12_RAYTRACING_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL;
            in.Flags=D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_PREFER_FAST_TRACE;
            in.NumDescs=1;in.pGeometryDescs=&desc;
            geometry[k]=build(in);
        }
        normals=upload(attributes);
    }
    void plant(int side,const std::vector<Tree>& trees){
        stand[side].Reset();
        if(trees.empty())return;
        std::vector<D3D12_RAYTRACING_INSTANCE_DESC> instances(trees.size());
        for(size_t i=0;i<trees.size();++i){
            const auto& tree=trees[i];auto& item=instances[i];
            const float c=tree.scale*cosf(tree.phase),s=tree.scale*sinf(tree.phase);
            item.Transform[0][0]=c;item.Transform[0][2]=s;item.Transform[0][3]=tree.root.x;
            item.Transform[1][1]=tree.scale;item.Transform[1][3]=tree.root.y;
            item.Transform[2][0]=-s;item.Transform[2][2]=c;item.Transform[2][3]=tree.root.z;
            item.InstanceID=offsets[tree.model];item.InstanceMask=255;
            item.AccelerationStructure=geometry[tree.model]->GetGPUVirtualAddress();
        }
        pending.push_back(upload(instances));
        D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_INPUTS in{};
        in.Type=D3D12_RAYTRACING_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL;
        in.Flags=D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_PREFER_FAST_TRACE;
        in.NumDescs=UINT(instances.size());in.InstanceDescs=pending.back()->GetGPUVirtualAddress();
        stand[side]=build(in);
    }
    void draw(int side,const DirectX::XMMATRIX& model,const OASIS::XRFrame& f,UINT eye){
        if(!stand[side])return;
        using namespace DirectX;
        struct { XMFLOAT4X4 vp,inverse; XMFLOAT3 eye;float reach; } camera{};
        auto vp=model*XMLoadFloat4x4(&f.vp[eye]);
        XMStoreFloat4x4(&camera.vp,vp);XMStoreFloat4x4(&camera.inverse,XMMatrixInverse(nullptr,vp));
        XMStoreFloat3(&camera.eye,XMVector3TransformCoord(XMLoadFloat3(&f.eyes[eye]),XMMatrixInverse(nullptr,model)));
        camera.reach=f.input.SceneFarZ();
        cmd->SetPipelineState(pipeline.Get());cmd->SetGraphicsRootSignature(root.Get());
        cmd->SetGraphicsRoot32BitConstants(0,36,&camera,0);
        cmd->SetGraphicsRootShaderResourceView(1,stand[side]->GetGPUVirtualAddress());
        cmd->SetGraphicsRootShaderResourceView(2,normals->GetGPUVirtualAddress());
        cmd->DrawInstanced(3,1,0,0);
    }
};
}
