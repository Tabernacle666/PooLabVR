#pragma once
#include "HairScene.h"
#include <cstdio>
#include <numeric>
#include <bit>
namespace OASIS {
struct Hair02DX {
    using BufferPtr=Microsoft::WRL::ComPtr<ID3D12Resource>;
    using Pipe=Microsoft::WRL::ComPtr<ID3D12PipelineState>;
    struct FrameData {
        XMFLOAT4X4 vp[4],glove[2];
        XMFLOAT4 eye[4],translation,extent;
        XMUINT4 first,config,counts,landmarks;
        XMFLOAT4 physics,padBounds,ground;
        XMUINT4 fabric;
    };
    static_assert(sizeof(FrameData)==608);
    struct Stats {bool valid=false;unsigned level{},weather{},length{};Hair02::OutfitSample outfit{};};
    static constexpr unsigned points=38,eventCount=9;
    Microsoft::WRL::ComPtr<ID3D12RootSignature> signature;
    Microsoft::WRL::ComPtr<ID3D12QueryHeap> timestamps;
    UINT64 freq=0;
    Pipe faces,parents,solve,draw;
    BufferPtr vertexBuffer,source,tree,triangles,motion,rootBuffer,guideBuffer,contacts;
    std::array<BufferPtr,3> uniforms,times;
    std::array<Stats,3> samples{};
    std::vector<BufferPtr> staging;
    unsigned uploadSlot=0,leafCount=0,numTriangles=0,previousParts=0,previousLength=~0u;
    double lastTime=-1;
    FILE* log=nullptr;
    ~Hair02DX(){if(log)std::fclose(log);}
    std::shared_ptr<Hair02::Layout> layout;
    static void check(HRESULT hr,const char* label){
        if(FAILED(hr))Fail(label);
    }
    static BufferPtr buffer(ID3D12Device10* dev,UINT64 bytes,D3D12_HEAP_TYPE type,D3D12_RESOURCE_STATES state){
        D3D12_HEAP_PROPERTIES heap{};heap.Type=type;heap.CreationNodeMask=heap.VisibleNodeMask=1;
        D3D12_RESOURCE_DESC d{};d.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;
        d.Width=bytes;d.Height=d.DepthOrArraySize=d.MipLevels=1;d.SampleDesc.Count=1;
        d.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        if(state==D3D12_RESOURCE_STATE_UNORDERED_ACCESS)d.Flags=D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
        BufferPtr b;
        check(dev->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&d,state,nullptr,IID_PPV_ARGS(&b)),"Hair02 buffer");
        return b;
    }
    static void copy(ID3D12Resource* b,const void* src,size_t bytes){
        void* p=nullptr;D3D12_RANGE empty{0,0};
        check(b->Map(0,&empty,&p),"Hair02 upload");
        std::memcpy(p,src,bytes);b->Unmap(0,nullptr);
    }
    static void transition(ID3D12GraphicsCommandList7* l,ID3D12Resource* b,D3D12_RESOURCE_STATES from,D3D12_RESOURCE_STATES to){
        D3D12_RESOURCE_BARRIER bar{};bar.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        bar.Transition={b,D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,from,to};l->ResourceBarrier(1,&bar);
    }
    static void order(ID3D12GraphicsCommandList7* l,ID3D12Resource* b){
        D3D12_RESOURCE_BARRIER bar{};bar.Type=D3D12_RESOURCE_BARRIER_TYPE_UAV;
        bar.UAV.pResource=b;l->ResourceBarrier(1,&bar);
    }
    template<class T> BufferPtr immutable(ID3D12Device10* d,ID3D12GraphicsCommandList7* l,const std::vector<T>& a){
        const auto n=sizeof(T)*a.size();
        auto u=buffer(d,n,D3D12_HEAP_TYPE_UPLOAD,D3D12_RESOURCE_STATE_GENERIC_READ);
        copy(u.Get(),a.data(),n);staging.push_back(u);
        auto dst=buffer(d,n,D3D12_HEAP_TYPE_DEFAULT,D3D12_RESOURCE_STATE_COPY_DEST);
        l->CopyBufferRegion(dst.Get(),0,u.Get(),0,n);
        transition(l,dst.Get(),D3D12_RESOURCE_STATE_COPY_DEST,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
        return dst;
    }
    template<class Load>
    void init(ID3D12Device10* dev,ID3D12CommandQueue* q,ID3D12GraphicsCommandList7* l,
              Load load,UINT views,UINT msaa,unsigned slot){
        layout=Hair02::model;uploadSlot=slot;
        wchar_t path[32768];auto len=GetEnvironmentVariableW(L"OASIS_SOCIAL_GPU_LOG",path,32768);
        if(len&&len<32768)_wfopen_s(&log,path,L"ab");
        if(log){
            auto& h=layout->hair;
            std::fprintf(log,"Hair02 Lara17 regions_cm2=%.6f,%.6f,%.6f,%.6f guides=%zu points=%u gloves=%zu,%zu\r\n",
                h.area[0],h.area[1],h.area[2],h.area[3],h.guides.size(),points,
                Hair02::gloves[0].triangles.size(),Hair02::gloves[1].triangles.size());
        }
        D3D12_ROOT_PARAMETER params[12]{};
        params[0].ParameterType=D3D12_ROOT_PARAMETER_TYPE_CBV;
        for(UINT i=1;i<=6;i++){
            params[i].ParameterType=D3D12_ROOT_PARAMETER_TYPE_SRV;
            params[i].Descriptor.ShaderRegister=i-1;
        }
        for(UINT i=7;i<=9;i++){
            params[i].ParameterType=D3D12_ROOT_PARAMETER_TYPE_UAV;
            params[i].Descriptor.ShaderRegister=i-7;
        }
        params[10].ParameterType=D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
        params[10].Constants={1,0,1};
        params[11].ParameterType=D3D12_ROOT_PARAMETER_TYPE_UAV;
        params[11].Descriptor.ShaderRegister=3;
        D3D12_ROOT_SIGNATURE_DESC desc{12,params,0,nullptr,D3D12_ROOT_SIGNATURE_FLAG_NONE};
        ComPtr<ID3DBlob> blob;
        check(D3D12SerializeRootSignature(&desc,D3D_ROOT_SIGNATURE_VERSION_1,&blob,nullptr),"Hair02 signature");
        check(dev->CreateRootSignature(0,blob->GetBufferPointer(),blob->GetBufferSize(),IID_PPV_ARGS(&signature)),"Hair02 root");
        auto kernel=[&](const wchar_t* id,Pipe& pipeline){
            auto code=load(id);
            D3D12_COMPUTE_PIPELINE_STATE_DESC d{};d.pRootSignature=signature.Get();
            d.CS={code.data(),code.size()};
            check(dev->CreateComputePipelineState(&d,IID_PPV_ARGS(&pipeline)),"Hair02 compute");
        };
        kernel(L"HairFaces",faces);kernel(L"HairParents",parents);kernel(L"HairSolve",solve);
        auto vs=load(L"HairVS"),ps=load(L"HairPS");
        graphics_internal::PresentPipeline p{};
        p.root.data=signature.Get();p.vs.data={vs.data(),vs.size()};p.ps.data={ps.data(),ps.size()};
        p.mask.data=UINT_MAX;p.raster.data.FillMode=D3D12_FILL_MODE_SOLID;p.raster.data.CullMode=D3D12_CULL_MODE_NONE;
        p.raster.data.DepthClipEnable=TRUE;p.raster.data.MultisampleEnable=msaa>1;
        p.depth.data.DepthEnable=TRUE;p.depth.data.DepthWriteMask=D3D12_DEPTH_WRITE_MASK_ALL;
        p.depth.data.DepthFunc=D3D12_COMPARISON_FUNC_GREATER_EQUAL;
        p.topology.data=D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        p.formats.data.NumRenderTargets=1;p.formats.data.RTFormats[0]=DXGI_FORMAT_R16G16B16A16_FLOAT;
        p.depthFormat.data=DXGI_FORMAT_D32_FLOAT;p.samples.data={msaa,0};
        auto& b=p.blend.data.RenderTarget[0];b.BlendEnable=FALSE;
        b.SrcBlend=b.SrcBlendAlpha=D3D12_BLEND_ONE;
        b.DestBlend=b.DestBlendAlpha=D3D12_BLEND_ZERO;
        b.BlendOp=b.BlendOpAlpha=D3D12_BLEND_OP_ADD;b.LogicOp=D3D12_LOGIC_OP_NOOP;
        b.RenderTargetWriteMask=D3D12_COLOR_WRITE_ENABLE_ALL;
        D3D12_VIEW_INSTANCE_LOCATION eyes[4]{};
        for(UINT i=0;i<views;i++)eyes[i]={0,i};
        p.views.data={views,eyes,D3D12_VIEW_INSTANCING_FLAG_NONE};
        D3D12_PIPELINE_STATE_STREAM_DESC stream{sizeof p,&p};
        check(dev->CreatePipelineState(&stream,IID_PPV_ARGS(&draw)),"Hair02 stereo");
        auto items=layout->items;
        std::vector<XMFLOAT3> hands;
        for(auto& glove:Hair02::gloves){
            auto offset=unsigned(hands.size());
            for(auto v:glove.vertices)hands.push_back({float(v.x),float(v.y),float(v.z)});
            for(auto tri:glove.triangles){
                auto c=(glove.vertices[tri.a]+glove.vertices[tri.b]+glove.vertices[tri.c])*(1./3);
                tri.a+=offset;tri.b+=offset;tri.c+=offset;
                items.push_back({tri,c});
            }
        }
        if(hands.empty())hands.push_back({});
        Hair02::partition(items,0,items.size());
        std::vector<Hair02::Triangle> ids;ids.reserve(items.size());
        for(const auto& item:items)ids.push_back(item.triangle);
        numTriangles=unsigned(ids.size());leafCount=std::bit_ceil(numTriangles);
        vertexBuffer=immutable(dev,l,hands);source=immutable(dev,l,ids);
        rootBuffer=immutable(dev,l,layout->hair.roots);guideBuffer=immutable(dev,l,layout->hair.guides);
        auto writable=[&](UINT64 bytes){return buffer(dev,bytes,D3D12_HEAP_TYPE_DEFAULT,D3D12_RESOURCE_STATE_UNORDERED_ACCESS);};
        tree=writable(2ull*leafCount*32);triangles=writable(UINT64(numTriangles)*64);
        motion=writable(layout->hair.guides.size()*points*32ull);
        contacts=writable(eventCount*sizeof(UINT));
        D3D12_QUERY_HEAP_DESC query{D3D12_QUERY_HEAP_TYPE_TIMESTAMP,12,0};
        if(log&&SUCCEEDED(q->GetTimestampFrequency(&freq))&&freq)dev->CreateQueryHeap(&query,IID_PPV_ARGS(&timestamps));
        for(unsigned i=0;i<3;i++){
            uniforms[i]=buffer(dev,(sizeof(FrameData)+255)&~size_t(255),D3D12_HEAP_TYPE_UPLOAD,D3D12_RESOURCE_STATE_GENERIC_READ);
            if(timestamps)times[i]=buffer(dev,4*sizeof(UINT64)+eventCount*sizeof(UINT),D3D12_HEAP_TYPE_READBACK,D3D12_RESOURCE_STATE_COPY_DEST);
        }
    }
    void report(unsigned slot){
        auto s=samples[slot];if(!s.valid||!timestamps)return;
        UINT64 tick[4];void* mapped=nullptr;
        UINT hits[eventCount];
        D3D12_RANGE range{0,sizeof tick+sizeof hits},empty{0,0};
        check(times[slot]->Map(0,&range,&mapped),"Hair02 timestamps");
        std::memcpy(tick,mapped,sizeof tick);
        std::memcpy(hits,static_cast<char*>(mapped)+sizeof tick,sizeof hits);
        times[slot]->Unmap(0,&empty);
        double k=1000./double(freq);
        if(log){
            auto& c=layout->hair.counts[s.level];
            std::fprintf(log,"xpbd level=%u roots=%u guides=%zu nodes=%u style=%u weather=%u cotton=%u cloth_cpu_ms=%.4f skin=%u glove=%u cloth=%u stick=%u slip=%u floor=%u max_err_before_mm=%.6f max_err_after_mm=%.6f max_tip_step_mm=%.6f surface_ms=%.4f solve_ms=%.4f draw_ms=%.4f total_ms=%.4f\r\n",
                s.level,c[0]+c[1]+c[2]+c[3],layout->hair.guides.size(),points,s.length,s.weather,s.outfit.method,s.outfit.milliseconds,hits[0],hits[1],hits[8],hits[2],hits[3],hits[4],
                1000.*std::bit_cast<float>(hits[5]),1000.*std::bit_cast<float>(hits[6]),1000.*std::bit_cast<float>(hits[7]),
                (tick[1]-tick[0])*k,(tick[2]-tick[1])*k,(tick[3]-tick[2])*k,(tick[3]-tick[0])*k);
        }
    }
    template<class Load,class Frame>
    void record(ID3D12Device10* dev,ID3D12CommandQueue* q,ID3D12GraphicsCommandList7* l,Load load,
        UINT views,UINT msaa,Frame& f,const MeshData& meshes,const XRFrame& xr,unsigned slot,
        D3D12_CPU_DESCRIPTOR_HANDLE color,D3D12_CPU_DESCRIPTOR_HANDLE depth){
        FrameData data{};
        unsigned parts=0;
        auto& body=Hair02::model->body;
        for(unsigned i=0;i<f.dynamicCount;i++){
            auto& o=f.objects[i];
            for(unsigned k=0;k<2;k++){
                const auto& piece=Hair02::model->fabric[k];
                if(o.mesh>=piece.mesh&&o.mesh-piece.mesh<piece.variants){
                    (k?data.fabric.y:data.fabric.x)=meshes.ranges[o.mesh].firstVertex;
                    parts|=1u<<(5+k);
                }
            }
            for(unsigned k=0;k<3;k++)if(o.mesh>=body[k].mesh&&o.mesh-body[k].mesh<body[k].variants){
                if(k==0){auto v=o.positionRadius;data.translation={v.x,v.y,v.z,0};data.first.x=meshes.ranges[o.mesh].firstVertex;}
                if(k==1)data.first.y=meshes.ranges[o.mesh].firstVertex;
                if(k==2)data.first.z=meshes.ranges[o.mesh].firstVertex;
                parts|=1u<<k;
            }
        }
        // Only the scalp mesh owns roots. Missing face/pose geometry must
        // neither suppress the whole groom nor reuse a stale collider.
        if(!(parts&1u)){lastTime=-1;return;}
        if(!signature)init(dev,q,l,load,views,msaa,slot);
        else if(slot==uploadSlot)staging.clear();
        report(slot);
        auto& c=*f.constants;
        std::memcpy(data.vp,c.vp,views*sizeof(XMFLOAT4X4));
        std::memcpy(data.eye,c.eye,views*sizeof(XMFLOAT4));
        for(unsigned i=0;i<2;i++)if(xr.input.focused&&xr.glovePoses[i]){
            parts|=1u<<(3+i);
            auto u=xr.input.sceneUnitsPerMeter;
            XMStoreFloat4x4(&data.glove[i],XMMatrixScaling(u,u,u)*Matrix(*xr.glovePoses[i]));
        }
        const unsigned level=Hair02::density.load(),style=Hair02::lengthMode.load();
        const unsigned weather=unsigned(Hair02::wind.load())+2u*unsigned(Hair02::rain.load());
        double dt=xr.input.time-lastTime;
        const bool restart=Hair02::reset.exchange(false)||lastTime<0||style!=previousLength;
        if(restart||!xr.input.focused||dt<=0)dt=0;
        dt=std::min(dt,Hair02::maxFrameTime);
        const auto& pad=Hair02::pad;
        const auto& street=Hair02::street;
        data.padBounds={pad.x,pad.z,pad.width*.5f,pad.depth*.5f};
        data.ground={pad.y+pad.height*.5f,street.y+street.height*.5f,street.width*.5f,street.depth*.5f};
        data.extent={float(c.dimensions.x),float(c.dimensions.y),float(dt),float(layout->hair.rim[0].y)};
        data.first.w=parts;
        data.config={unsigned(restart),previousParts,1u<<(29u+level),weather};
        data.counts={leafCount,numTriangles,unsigned(layout->hair.guides.size()),points};
        auto& hair=layout->hair;
        data.landmarks={hair.left,hair.right,hair.front,hair.rear};
        const float span=float(layout->hair.rim[0].y-layout->hair.tip);
        const float crown=float(layout->hair.rim[Hair02::Scalp::ring/2].y-layout->hair.tip);
        data.translation.w=std::sqrt(2.f*9.81f*crown);
        data.physics={style==0?1.f-span/crown:style==2?1.f+span/crown:1.f,9.81f,1300.f,4.0e9f};
        previousLength=style;previousParts=parts;lastTime=xr.input.time;
        copy(uniforms[slot].Get(),&data,sizeof data);
        samples[slot]={true,level,weather,style,Hair02::outfit.load()};
        auto stamp=[&](unsigned i){if(timestamps)l->EndQuery(timestamps.Get(),D3D12_QUERY_TYPE_TIMESTAMP,4*slot+i);};
        auto addr=[](const BufferPtr& u){return u->GetGPUVirtualAddress();};
        auto cb=addr(uniforms[slot]);
        l->SetComputeRootSignature(signature.Get());
        l->SetComputeRootConstantBufferView(0,cb);
        l->SetComputeRootShaderResourceView(1,f.dynamicVertices->GetGPUVirtualAddress());
        l->SetComputeRootShaderResourceView(2,addr(vertexBuffer));
        l->SetComputeRootShaderResourceView(3,addr(source));
        l->SetComputeRootShaderResourceView(4,addr(guideBuffer));
        l->SetComputeRootUnorderedAccessView(7,addr(tree));
        l->SetComputeRootUnorderedAccessView(8,addr(triangles));
        l->SetComputeRootUnorderedAccessView(9,addr(motion));
        l->SetComputeRootUnorderedAccessView(11,addr(contacts));
        stamp(0);
        l->SetPipelineState(faces.Get());l->Dispatch((leafCount+63)/64,1,1);
        order(l,triangles.Get());order(l,contacts.Get());
        l->SetPipelineState(parents.Get());
        for(unsigned n=leafCount/2;n;n>>=1){
            order(l,tree.Get());l->SetComputeRoot32BitConstant(10,n,0);
            l->Dispatch((n+63)/64,1,1);
        }
        order(l,tree.Get());stamp(1);
        l->SetPipelineState(solve.Get());l->Dispatch(data.counts.z,1,1);
        transition(l,motion.Get(),D3D12_RESOURCE_STATE_UNORDERED_ACCESS,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
        stamp(2);
        l->OMSetRenderTargets(1,&color,FALSE,&depth);
        l->SetGraphicsRootSignature(signature.Get());l->SetPipelineState(draw.Get());
        l->SetGraphicsRootConstantBufferView(0,cb);
        l->SetGraphicsRootShaderResourceView(1,f.dynamicVertices->GetGPUVirtualAddress());
        l->SetGraphicsRootShaderResourceView(4,addr(guideBuffer));
        l->SetGraphicsRootShaderResourceView(5,addr(rootBuffer));
        l->SetGraphicsRootShaderResourceView(6,addr(motion));
        l->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
        l->DrawInstanced(points*2,unsigned(layout->hair.roots.size()),0,0);
        l->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        transition(l,motion.Get(),D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE,D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        order(l,tree.Get());order(l,triangles.Get());stamp(3);
        if(timestamps){
            l->ResolveQueryData(timestamps.Get(),D3D12_QUERY_TYPE_TIMESTAMP,4*slot,4,times[slot].Get(),0);
            transition(l,contacts.Get(),D3D12_RESOURCE_STATE_UNORDERED_ACCESS,D3D12_RESOURCE_STATE_COPY_SOURCE);
            l->CopyBufferRegion(times[slot].Get(),4*sizeof(UINT64),contacts.Get(),0,eventCount*sizeof(UINT));
            transition(l,contacts.Get(),D3D12_RESOURCE_STATE_COPY_SOURCE,D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        }else order(l,contacts.Get());
    }
};
}
