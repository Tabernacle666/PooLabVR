#pragma once
#include "maree/Stage.h"
#include "Panel.h"
#include "mg2/Mg2Gpu.h"
#include <dxgi1_6.h>
#include <filesystem>
#include <fstream>
#include <cstring>

namespace OASIS {
using MG2::ComPtr;
using MG2::Hr;

inline std::vector<std::byte> Shader(const wchar_t* name){
    auto path=std::filesystem::path("shaders")/(std::wstring(name)+L".cso");
    std::ifstream file(path,std::ios::binary|std::ios::ate);
    if(!file||file.tellg()<=0)throw std::runtime_error(path.string());
    std::vector<std::byte> bytes(static_cast<size_t>(file.tellg()));
    file.seekg(0);
    if(!file.read(reinterpret_cast<char*>(bytes.data()),bytes.size()))throw std::runtime_error(path.string());
    return bytes;
}

template<D3D12_PIPELINE_STATE_SUBOBJECT_TYPE Tag,class T>
struct alignas(void*) Field {D3D12_PIPELINE_STATE_SUBOBJECT_TYPE type=Tag;T data{};};
struct Pipeline {
    Field<D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_ROOT_SIGNATURE,ID3D12RootSignature*> root;
    Field<D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_VS,D3D12_SHADER_BYTECODE> vs;
    Field<D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_PS,D3D12_SHADER_BYTECODE> ps;
    Field<D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_BLEND,D3D12_BLEND_DESC> blend;
    Field<D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_RASTERIZER,D3D12_RASTERIZER_DESC> raster;
    Field<D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_DEPTH_STENCIL,D3D12_DEPTH_STENCIL_DESC> depth;
    Field<D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_PRIMITIVE_TOPOLOGY,D3D12_PRIMITIVE_TOPOLOGY_TYPE> topology;
    Field<D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_RENDER_TARGET_FORMATS,D3D12_RT_FORMAT_ARRAY> formats;
    Field<D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_DEPTH_STENCIL_FORMAT,DXGI_FORMAT> depthFormat;
    Field<D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_SAMPLE_MASK,UINT> mask;
    Field<D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_SAMPLE_DESC,DXGI_SAMPLE_DESC> samples;
    Field<D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_VIEW_INSTANCING,D3D12_VIEW_INSTANCING_DESC> views;
};

struct Renderer {
    struct Slot {
        ComPtr<ID3D12CommandAllocator> allocator;
        ComPtr<ID3D12GraphicsCommandList4> list;
        MG2::FrameWork work;
        ComPtr<ID3D12Resource> ground,board;
        Torque::Reading reading;
        uint64_t done{};
    };
    ComPtr<ID3D12Device5> device;
    ComPtr<ID3D12CommandQueue> queue;
    ComPtr<ID3D12Fence> fence;
    ComPtr<ID3D12DescriptorHeap> extension,targets;
    ComPtr<ID3D12RootSignature> root;
    ComPtr<ID3D12PipelineState> rays,surface;
    ComPtr<ID3D12Resource> depth;
    ComPtr<ID3D12DescriptorHeap> dsv;
    MG2::Engine engine;
    Slot slots[3];
    std::unique_ptr<Torque::Panel> panel;
    Torque::Display display;
    uint64_t serial{};
    UINT width{},height{};
    DXGI_FORMAT format{};
    bool nv{};
    ~Renderer(){
        if(nv)NvAPI_Unload();
    }
    void Open(LUID adapterId,D3D_FEATURE_LEVEL level){
        ComPtr<IDXGIFactory4> factory;
        Hr(CreateDXGIFactory2(0,IID_PPV_ARGS(&factory)),"DXGI");
        ComPtr<IDXGIAdapter1> adapter;
        Hr(factory->EnumAdapterByLuid(adapterId,IID_PPV_ARGS(&adapter)),"OpenXR adapter");
        Hr(D3D12CreateDevice(adapter.Get(),level,IID_PPV_ARGS(&device)),"D3D12");
        D3D12_COMMAND_QUEUE_DESC desc{};
        Hr(device->CreateCommandQueue(&desc,IID_PPV_ARGS(&queue)),"Direct queue");
        Hr(device->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(&fence)),"Fence");
        for(auto& slot:slots){
            Hr(device->CreateCommandAllocator(desc.Type,IID_PPV_ARGS(&slot.allocator)),"Allocator");
            Hr(device->CreateCommandList(0,desc.Type,slot.allocator.Get(),nullptr,IID_PPV_ARGS(&slot.list)),"List");
            Hr(slot.list->Close(),"Initial list");
        }
        nv=NvAPI_Initialize()==NVAPI_OK;
        NVAPI_D3D12_RAYTRACING_CLUSTER_OPERATIONS_CAPS cluster{};
        NVAPI_D3D12_RAYTRACING_PARTITIONED_TLAS_CAPS ptlas{};
        if(!nv||NvAPI_D3D12_GetRaytracingCaps(device.Get(),NVAPI_D3D12_RAYTRACING_CAPS_TYPE_CLUSTER_OPERATIONS,&cluster,sizeof(cluster))!=NVAPI_OK||
           !(cluster&NVAPI_D3D12_RAYTRACING_CLUSTER_OPERATIONS_CAP_STANDARD)||
           NvAPI_D3D12_GetRaytracingCaps(device.Get(),NVAPI_D3D12_RAYTRACING_CAPS_TYPE_PARTITIONED_TLAS,&ptlas,sizeof(ptlas))!=NVAPI_OK||
           !(ptlas&NVAPI_D3D12_RAYTRACING_PARTITIONED_TLAS_CAP_STANDARD))throw std::runtime_error("MG2 requires NVIDIA CLAS and PTLAS");
        const NVAPI_D3D12_SET_CREATE_PIPELINE_STATE_OPTIONS_PARAMS options{
            NVAPI_D3D12_SET_CREATE_PIPELINE_STATE_OPTIONS_PARAMS_VER,NVAPI_D3D12_PIPELINE_CREATION_STATE_FLAGS_ENABLE_CLUSTER_SUPPORT};
        if(NvAPI_D3D12_SetCreatePipelineStateOptions(device.Get(),&options)!=NVAPI_OK)throw std::runtime_error("CLAS pipeline");
    }
    void Wait(uint64_t value){
        if(fence->GetCompletedValue()<value)Hr(fence->SetEventOnCompletion(value,nullptr),"Frame fence");
        Hr(device->GetDeviceRemovedReason(),"GPU");
    }
    Slot& Begin(){
        auto& s=slots[serial%3];
        Wait(s.done);
        Hr(s.allocator->Reset(),"Allocator reset");
        Hr(s.list->Reset(s.allocator.Get(),nullptr),"List reset");
        return s;
    }
    void Submit(Slot& s){
        Hr(s.list->Close(),"List close");
        ID3D12CommandList* lists[]{s.list.Get()};
        queue->ExecuteCommandLists(1,lists);
        Hr(queue->Signal(fence.Get(),serial+1),"GPU signal");
        s.done=++serial;
    }
    ComPtr<ID3D12DescriptorHeap> Heap(D3D12_DESCRIPTOR_HEAP_TYPE type,UINT count,bool visible=false){
        D3D12_DESCRIPTOR_HEAP_DESC desc{type,count,visible?D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE:D3D12_DESCRIPTOR_HEAP_FLAG_NONE,0};
        ComPtr<ID3D12DescriptorHeap> out;
        Hr(device->CreateDescriptorHeap(&desc,IID_PPV_ARGS(&out)),"Descriptors");
        return out;
    }
    D3D12_CPU_DESCRIPTOR_HANDLE Target(UINT i){
        auto h=targets->GetCPUDescriptorHandleForHeapStart();
        h.ptr+=SIZE_T(i)*device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
        return h;
    }
    void Init(Scene& scene,const std::vector<ID3D12Resource*>& images){
        targets=Heap(D3D12_DESCRIPTOR_HEAP_TYPE_RTV,UINT(images.size()));
        D3D12_RENDER_TARGET_VIEW_DESC view{};
        view.Format=format;view.ViewDimension=D3D12_RTV_DIMENSION_TEXTURE2DARRAY;view.Texture2DArray.ArraySize=2;
        for(UINT i=0;i<images.size();++i)device->CreateRenderTargetView(images[i],&view,Target(i));
        if(scene.surface){
            scene.world->stock.body=scene.surface->body;
            if(!scene.surface->color)throw std::invalid_argument("Missing surface color");
            dsv=Heap(D3D12_DESCRIPTOR_HEAP_TYPE_DSV,1);
            D3D12_HEAP_PROPERTIES heap{};heap.Type=D3D12_HEAP_TYPE_DEFAULT;heap.CreationNodeMask=heap.VisibleNodeMask=1;
            D3D12_RESOURCE_DESC d{D3D12_RESOURCE_DIMENSION_TEXTURE2D,0,width,height,2,1,DXGI_FORMAT_D32_FLOAT,{1,0},D3D12_TEXTURE_LAYOUT_UNKNOWN,D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL};
            D3D12_CLEAR_VALUE clear{};clear.Format=d.Format;
            Hr(device->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&d,D3D12_RESOURCE_STATE_DEPTH_WRITE,&clear,IID_PPV_ARGS(&depth)),"Depth");
            device->CreateDepthStencilView(depth.Get(),nullptr,dsv->GetCPUDescriptorHandleForHeapStart());
        }
        std::array<D3D12_ROOT_PARAMETER,16> params{};
        for(UINT i=0;i<10;++i){params[i].ParameterType=D3D12_ROOT_PARAMETER_TYPE_SRV;params[i].Descriptor.ShaderRegister=i;}
        params[10].ParameterType=D3D12_ROOT_PARAMETER_TYPE_UAV;
        params[11].ParameterType=D3D12_ROOT_PARAMETER_TYPE_CBV;
        D3D12_DESCRIPTOR_RANGE range{D3D12_DESCRIPTOR_RANGE_TYPE_UAV,1,7,15,0};
        params[12].ParameterType=D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        params[12].DescriptorTable={1,&range};
        if(scene.meter){
            panel=std::make_unique<Torque::Panel>();
            panel->Open(device.Get(),queue.Get(),Shader);
            params[13].ParameterType=D3D12_ROOT_PARAMETER_TYPE_UAV;params[13].Descriptor.ShaderRegister=1;
            params[14].ParameterType=D3D12_ROOT_PARAMETER_TYPE_SRV;params[14].Descriptor.ShaderRegister=10;
            params[15].ParameterType=D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;params[15].Constants={1,0,9};
        }
        if(scene.game){
            params[13].ParameterType=D3D12_ROOT_PARAMETER_TYPE_SRV;
            params[13].Descriptor.ShaderRegister=10;
            for(auto& slot:slots)slot.board=Torque::Panel::Buffer(device.Get(),sizeof(Maree::Console),
                D3D12_HEAP_TYPE_UPLOAD,D3D12_RESOURCE_STATE_GENERIC_READ);
        }
        D3D12_ROOT_SIGNATURE_DESC desc{panel?16u:scene.game?14u:13u,params.data(),0,nullptr,D3D12_ROOT_SIGNATURE_FLAG_NONE};
        ComPtr<ID3DBlob> blob,error;
        Hr(D3D12SerializeRootSignature(&desc,D3D_ROOT_SIGNATURE_VERSION_1,&blob,&error),"Stereo root");
        Hr(device->CreateRootSignature(0,blob->GetBufferPointer(),blob->GetBufferSize(),IID_PPV_ARGS(&root)),"Stereo signature");
        extension=Heap(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV,1,true);
        D3D12_UNORDERED_ACCESS_VIEW_DESC uav{};uav.ViewDimension=D3D12_UAV_DIMENSION_BUFFER;
        uav.Buffer.NumElements=1;uav.Buffer.StructureByteStride=256;
        device->CreateUnorderedAccessView(nullptr,nullptr,&uav,extension->GetCPUDescriptorHandleForHeapStart());
        Pipeline p;
        p.root.data=root.Get();p.samples.data={1,0};p.mask.data=UINT_MAX;
        p.raster.data.FillMode=D3D12_FILL_MODE_SOLID;p.raster.data.CullMode=D3D12_CULL_MODE_NONE;
        p.raster.data.DepthClipEnable=TRUE;
        p.depth.data.DepthEnable=bool(depth);p.depth.data.DepthWriteMask=D3D12_DEPTH_WRITE_MASK_ALL;
        p.depth.data.DepthFunc=D3D12_COMPARISON_FUNC_GREATER_EQUAL;
        p.depthFormat.data=depth?DXGI_FORMAT_D32_FLOAT:DXGI_FORMAT_UNKNOWN;
        p.topology.data=D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        p.formats.data.NumRenderTargets=1;p.formats.data.RTFormats[0]=format;
        D3D12_VIEW_INSTANCE_LOCATION locations[]{{0,0},{0,1}};
        p.views.data={2,locations,D3D12_VIEW_INSTANCING_FLAG_NONE};
        for(auto& b:p.blend.data.RenderTarget){
            b.SrcBlend=b.SrcBlendAlpha=D3D12_BLEND_ONE;
            b.DestBlend=b.DestBlendAlpha=D3D12_BLEND_ZERO;
            b.BlendOp=b.BlendOpAlpha=D3D12_BLEND_OP_ADD;
            b.LogicOp=D3D12_LOGIC_OP_NOOP;b.RenderTargetWriteMask=D3D12_COLOR_WRITE_ENABLE_ALL;
        }
        auto create=[&](const wchar_t* vertex,const wchar_t* pixel,ComPtr<ID3D12PipelineState>& state){
            auto vs=Shader(vertex),ps=Shader(pixel);
            p.vs.data={vs.data(),vs.size()};p.ps.data={ps.data(),ps.size()};
            D3D12_PIPELINE_STATE_STREAM_DESC stream{sizeof(p),&p};
            Hr(device->CreatePipelineState(&stream,IID_PPV_ARGS(&state)),"Stereo pipeline");
        };
        if(depth)create(L"SurfaceVS",L"SurfacePS",surface);
        if(!scene.models.empty()){
            if(NvAPI_D3D12_SetNvShaderExtnSlotSpaceLocalThread(device.Get(),7,15)!=NVAPI_OK)throw std::runtime_error("NV shader slot");
            create(L"Mg2RayVS",panel?L"TorquePS":scene.game?L"MareePS":L"Mg2RayPS",rays);
            if(NvAPI_D3D12_SetNvShaderExtnSlotSpaceLocalThread(device.Get(),UINT_MAX,0)!=NVAPI_OK)throw std::runtime_error("NV reset");
            auto& slot=Begin();
            auto publication=engine.Initialize(device.Get(),queue.Get(),slot.list.Get(),scene.models,scene.world,Shader);
            Submit(slot);Wait(slot.done);
            scene.models.clear();
        }
    }
    void DrawSurface(Slot& slot,const PlanetSurface& planet,WorldPoint origin,const MG2::Mg2RayFrame& frame,bool bound){
        struct Point {RelativePoint position;PlanetSurface::Color color;};
        std::vector<Point> points;
        const double projection=std::max(frame.eyes[0][3],frame.eyes[1][3])/frame.params[0];
        const auto add=[&](WorldPoint p){points.push_back({RelativeTo(planet.Warp(p),origin),planet.color(p)});};
        planet.Select(origin,2.01*Planet::Radius,projection,{},[&](auto a,auto b,auto c){add(a);add(b);add(c);});
        if(points.empty())return;
        const size_t bytes=points.size()*sizeof(Point);
        if(!slot.ground||slot.ground->GetDesc().Width<bytes+256){
            D3D12_HEAP_PROPERTIES heap{};heap.Type=D3D12_HEAP_TYPE_UPLOAD;heap.CreationNodeMask=heap.VisibleNodeMask=1;
            D3D12_RESOURCE_DESC d{D3D12_RESOURCE_DIMENSION_BUFFER,0,(bytes+256+65535)&~65535ull,1,1,1,DXGI_FORMAT_UNKNOWN,{1,0},D3D12_TEXTURE_LAYOUT_ROW_MAJOR,D3D12_RESOURCE_FLAG_NONE};
            slot.ground.Reset();
            Hr(device->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&d,D3D12_RESOURCE_STATE_GENERIC_READ,nullptr,IID_PPV_ARGS(&slot.ground)),"Surface");
        }
        void* dst{};D3D12_RANGE noRead{};
        Hr(slot.ground->Map(0,&noRead,&dst),"Surface upload");
        std::memcpy(dst,frame.vp,sizeof(frame.vp));
        std::memcpy(static_cast<std::byte*>(dst)+256,points.data(),bytes);
        slot.ground->Unmap(0,nullptr);
        auto* l=slot.list.Get();
        if(!bound)l->SetGraphicsRootSignature(root.Get());
        l->SetGraphicsRootShaderResourceView(0,slot.ground->GetGPUVirtualAddress()+256);
        l->SetGraphicsRootConstantBufferView(11,slot.ground->GetGPUVirtualAddress());
        l->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        l->SetPipelineState(surface.Get());
        l->DrawInstanced(UINT(points.size()),1,0,0);
    }
    void Draw(Scene& scene,UINT image,MG2::Mg2RayFrame& frame,int64_t time){
        auto& slot=Begin();
        auto& work=slot.work;
        auto* l=slot.list.Get();
        auto target=Target(image);
        D3D12_CPU_DESCRIPTOR_HANDLE d{};
        if(depth){
            d=dsv->GetCPUDescriptorHandleForHeapStart();
            l->ClearDepthStencilView(d,D3D12_CLEAR_FLAG_DEPTH,0,0,0,nullptr);
        }
        D3D12_VIEWPORT viewport{0,0,float(width),float(height),0,1};
        D3D12_RECT rect{0,0,LONG(width),LONG(height)};
        l->RSSetViewports(1,&viewport);l->RSSetScissorRects(1,&rect);
        l->OMSetRenderTargets(1,&target,FALSE,depth?&d:nullptr);
        bool visible=false;
        if(rays){
            engine.CollectFrame(work);
            if(scene.update)scene.update(time,[&](auto id,auto yaw,auto pitch,auto roll){return engine.SetOrientation(id,yaw,pitch,roll);});
            visible=engine.PrepareFrame(work,frame,scene.origin);
        }
        if(visible){
            if(panel)panel->Begin(device.Get(),l,slot.reading,work,UINT(serial%3),*scene.meter,
                std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(),display);
            engine.BeginFrame(queue.Get(),l,work,frame);
            ID3D12DescriptorHeap* heaps[]{extension.Get()};
            l->SetDescriptorHeaps(1,heaps);
            engine.BindRay(l,work,root.Get(),extension->GetGPUDescriptorHandleForHeapStart());
            if(panel)panel->Bind(l,slot.reading,display);
            if(scene.game){
                void* dst{};D3D12_RANGE none{};
                Hr(slot.board->Map(0,&none,&dst),"Maree display");
                std::memcpy(dst,&scene.game->console,sizeof(Maree::Console));
                slot.board->Unmap(0,nullptr);
                l->SetGraphicsRootShaderResourceView(13,slot.board->GetGPUVirtualAddress());
            }
            l->SetPipelineState(rays.Get());
            l->DrawInstanced(3,1,0,0);
            engine.FinishFrame(l,work);
            if(panel)panel->End(l,slot.reading,UINT(serial%3));
        }else{
            const float clear[]{.008f,.013f,.024f,1};
            l->ClearRenderTargetView(target,clear,0,nullptr);
        }
        if(scene.surface)DrawSurface(slot,*scene.surface,scene.origin,frame,visible);
        Submit(slot);
    }
};
}
