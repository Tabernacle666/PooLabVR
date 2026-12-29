#pragma once
#include "XR.h"
#include "Scene.h"
#include "ForestDXR.h"
#include <wrl/client.h>
#include <dxgi1_6.h>
#include <d3dcompiler.h>
#include <string>
namespace Relief {
using Microsoft::WRL::ComPtr;
using namespace DirectX;
using OASIS::Hr;
using OASIS::Fail;
constexpr float sand[]={.237f,.179f,.137f,1.f};
constexpr char shader[]=R"hlsl(
cbuffer Draw : register(b0) {row_major float4x4 vp; float clock; float opacity; float ui; float pad;};
ByteAddressBuffer data : register(t0);
struct V {float4 p : SV_POSITION; float3 c : COLOR; float2 uv : TEXCOORD;};
V vs(uint id:SV_VertexID){
    V o;
    if(ui>0){
        float2 q=float2(id==1||id==4||id==5,id==2||id==3||id==5);
        o.uv=q;o.c=0;
        o.p=mul(float4((q.x-.5)*1.78,(.5-q.y)*.445,0,1),vp);
    }else{
        uint address=id*28;
        float3 p=asfloat(data.Load3(address));
        float flex=asfloat(data.Load(address+24));
        float sway=sin(dot(p.xz,float2(.88,.39))-clock*1.43)+.43*sin(p.z*1.9-p.x-clock*2.21);
        p.xz+=flex*float2(.16,.05)*sway;
        o.uv=p.xz;o.c=asfloat(data.Load3(address+12));o.p=mul(float4(p,1),vp);
    }
    return o;
}
float3 readpixel(int2 p){
    uint b=data.Load(4*(clamp(p.x,0,1535)+1536*clamp(p.y,0,383)));
    return float3((b>>16)&255,(b>>8)&255,b&255)/255.;
}
float4 ps(V i):SV_TARGET{
    if(ui>0){
        float2 p=i.uv*float2(1536,384);
        float2 r=max(abs(p-float2(768,192))-float2(730,154),0);
        clip(38-length(r));
        p-=.5;int2 xy=int2(floor(p));float2 a=frac(p);
        float3 c=lerp(lerp(readpixel(xy),readpixel(xy+int2(1,0)),a.x),
                      lerp(readpixel(xy+int2(0,1)),readpixel(xy+int2(1,1)),a.x),a.y);
        return float4(pow(abs(c),2.2),1);
    }
    float grain=.982+.018*sin(i.uv.x*14.+sin(i.uv.y*8.))*sin(i.uv.y*17.);
    return float4(lerp(float3(.237,.179,.137),i.c*grain,opacity),1);
}
)hlsl";
struct Panel {
    static constexpr int w=1536,h=384;
    HDC dc=CreateCompatibleDC(nullptr);
    HBITMAP bitmap{};
    HGDIOBJ old{};
    void* bits{};
    Panel(){
        BITMAPINFO info{};info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
        info.bmiHeader.biWidth=w;info.bmiHeader.biHeight=-h;info.bmiHeader.biPlanes=1;
        info.bmiHeader.biBitCount=32;
        bitmap=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&bits,nullptr,0);
        if(!dc||!bitmap)Fail("Atelier - panneau");
        old=SelectObject(dc,bitmap);SetBkMode(dc,TRANSPARENT);
    }
    ~Panel(){SelectObject(dc,old);DeleteObject(bitmap);DeleteDC(dc);}
    void box(int x,int y,int dx,int dy,COLORREF color){
        auto brush=CreateSolidBrush(color);auto prev=SelectObject(dc,brush);
        auto pen=SelectObject(dc,GetStockObject(NULL_PEN));
        RoundRect(dc,x,y,x+dx,y+dy,38,38);
        SelectObject(dc,pen);SelectObject(dc,prev);DeleteObject(brush);
    }
    void line(std::wstring text,int x,int y,int width,int size,COLORREF color){
        RECT bounds{x,y,x+width,y+size+16};
        auto font=CreateFontW(-size,0,0,0,FW_SEMIBOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,0,0,ANTIALIASED_QUALITY,0,L"Segoe UI");
        auto last=SelectObject(dc,font);SetTextColor(dc,color);
        DrawTextW(dc,text.c_str(),-1,&bounds,DT_SINGLELINE|DT_VCENTER|DT_CENTER|DT_NOPREFIX);
        SelectObject(dc,last);DeleteObject(font);
    }
    void paint(std::wstring title,std::wstring sub,std::wstring hint,int selected,bool choices){
        const auto cream=RGB(255,237,207),mint=RGB(166,220,197),ink=RGB(39,43,43);
        box(-40,-40,w+80,h+80,ink);
        line(title,0,13,w,54,cream);line(sub,0,92,w,40,mint);
        if(choices){
            const wchar_t* names[]={L"A   Oui",L"B   Non",L"X   Négligeable",L"Y   Répéter"};
            const int ids[]={Yes,No,Unsure,Pending};
            for(int i=0;i<4;i++){
                bool hot=selected&&ids[i]==selected;int l=40+366*i;
                box(l,174,356,102,hot?mint:RGB(68,76,73));
                line(names[i],l,193,356,44,hot?ink:cream);
            }
        }
        line(hint,0,choices?299:219,w,choices?35:42,cream);GdiFlush();
    }
};
struct Renderer {
    ComPtr<ID3D12Device> device;ComPtr<ID3D12CommandQueue> queue;
    ComPtr<ID3D12CommandAllocator> allocator;ComPtr<ID3D12GraphicsCommandList> list;
    ComPtr<ID3D12RootSignature> root;ComPtr<ID3D12PipelineState> pipeline;
    ComPtr<ID3D12DescriptorHeap> rtv,dsv;
    ComPtr<ID3D12Fence> fence;
    UINT64 submitted{};
    HANDLE event=CreateEventW(nullptr,FALSE,FALSE,nullptr);
    ComPtr<ID3D12Resource> meshes[2],panel;
    unsigned sizes[2]{},groundSize{};
    ComPtr<ID3D12PipelineState> countGround;
    ComPtr<ID3D12QueryHeap> queries;
    ComPtr<ID3D12Resource> readback;
    double exposed=-1;
    Panel art;
    ForestDXR forest;
    std::vector<Tree> planting[2];
    bool replant=false;
    uint64_t treeTriangles{};
    void submitAndWait(){
        Hr(list->Close(),"Fin commandes");
        ID3D12CommandList* work[]={list.Get()};queue->ExecuteCommandLists(1,work);
        Hr(queue->Signal(fence.Get(),++submitted),"Fence");
        if(fence->GetCompletedValue()<submitted){
            Hr(fence->SetEventOnCompletion(submitted,event),"Fence wait");
            if(WaitForSingleObject(event,INFINITE)!=WAIT_OBJECT_0)Fail("Atelier - attente GPU");
        }
        forest.pending.clear();
    }
    ~Renderer(){if(event)CloseHandle(event);}
    void init(OASIS::XR& xr){
        auto req=xr.GraphicsRequirements();
        ComPtr<IDXGIFactory4> factory;ComPtr<IDXGIAdapter1> adapter;
        Hr(CreateDXGIFactory1(IID_PPV_ARGS(&factory)),"DXGI");
        Hr(factory->EnumAdapterByLuid(req.adapterLuid,IID_PPV_ARGS(&adapter)),"Adaptateur du casque");
        Hr(D3D12CreateDevice(adapter.Get(),req.minFeatureLevel,IID_PPV_ARGS(&device)),"Atelier D3D12");
        D3D12_COMMAND_QUEUE_DESC q{};
        Hr(device->CreateCommandQueue(&q,IID_PPV_ARGS(&queue)),"File de rendu");
        xr.InitializeSession(device.Get(),queue.Get());
        Hr(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,IID_PPV_ARGS(&allocator)),"Allocator");
        Hr(device->CreateCommandList(0,D3D12_COMMAND_LIST_TYPE_DIRECT,allocator.Get(),nullptr,IID_PPV_ARGS(&list)),"Commands");
        Hr(list->Close(),"Initialisation");Hr(device->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(&fence)),"Fence");
        D3D12_ROOT_PARAMETER params[2]{};
        params[0].ParameterType=D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;params[0].Constants={0,0,20};
        params[1].ParameterType=D3D12_ROOT_PARAMETER_TYPE_SRV;params[1].Descriptor={0,0};
        D3D12_ROOT_SIGNATURE_DESC rs{};rs.NumParameters=2;rs.pParameters=params;
        ComPtr<ID3DBlob> sig;
        Hr(D3D12SerializeRootSignature(&rs,D3D_ROOT_SIGNATURE_VERSION_1,&sig,nullptr),"Signature");
        Hr(device->CreateRootSignature(0,sig->GetBufferPointer(),sig->GetBufferSize(),IID_PPV_ARGS(&root)),"Signature");
        auto compile=[](const char* entry,const char* target){
            ComPtr<ID3DBlob> blob,errors;
            auto result=D3DCompile(shader,sizeof(shader)-1,"Atelier",nullptr,nullptr,entry,target,D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&blob,&errors);
            if(FAILED(result)&&errors)Fail(static_cast<const char*>(errors->GetBufferPointer()));
            Hr(result,"Shaders");return blob;
        };
        auto vs=compile("vs","vs_5_1"),ps=compile("ps","ps_5_1");
        D3D12_GRAPHICS_PIPELINE_STATE_DESC d{};d.pRootSignature=root.Get();
        d.VS={vs->GetBufferPointer(),vs->GetBufferSize()};d.PS={ps->GetBufferPointer(),ps->GetBufferSize()};
        d.PrimitiveTopologyType=D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        d.RasterizerState.FillMode=D3D12_FILL_MODE_SOLID;d.RasterizerState.CullMode=D3D12_CULL_MODE_NONE;
        d.RasterizerState.DepthClipEnable=TRUE;
        d.DepthStencilState.DepthEnable=TRUE;d.DepthStencilState.DepthWriteMask=D3D12_DEPTH_WRITE_MASK_ALL;
        d.DepthStencilState.DepthFunc=D3D12_COMPARISON_FUNC_GREATER_EQUAL;
        d.SampleMask=UINT_MAX;d.SampleDesc.Count=1;d.NumRenderTargets=1;
        d.RTVFormats[0]=xr.Format();d.DSVFormat=DXGI_FORMAT_D32_FLOAT;
        auto& blend=d.BlendState.RenderTarget[0];
        blend.SrcBlend=blend.SrcBlendAlpha=D3D12_BLEND_ONE;
        blend.DestBlend=blend.DestBlendAlpha=D3D12_BLEND_ZERO;
        blend.BlendOp=blend.BlendOpAlpha=D3D12_BLEND_OP_ADD;
        blend.LogicOp=D3D12_LOGIC_OP_NOOP;blend.RenderTargetWriteMask=D3D12_COLOR_WRITE_ENABLE_ALL;
        d.DepthStencilState.FrontFace=d.DepthStencilState.BackFace={D3D12_STENCIL_OP_KEEP,
            D3D12_STENCIL_OP_KEEP,D3D12_STENCIL_OP_KEEP,D3D12_COMPARISON_FUNC_ALWAYS};
        Hr(device->CreateGraphicsPipelineState(&d,IID_PPV_ARGS(&pipeline)),"Pipeline");
        forest.init(device.Get(),list.Get(),d);
        // One observation per reference. Count the nearest terrain samples before
        // and after vegetation using the same rasterization and current XR view.
        d.DepthStencilState.DepthWriteMask=D3D12_DEPTH_WRITE_MASK_ZERO;
        d.DepthStencilState.DepthFunc=D3D12_COMPARISON_FUNC_EQUAL;
        blend.RenderTargetWriteMask=0;
        Hr(device->CreateGraphicsPipelineState(&d,IID_PPV_ARGS(&countGround)),"Mesure du sol");
        D3D12_QUERY_HEAP_DESC qh{};qh.Type=D3D12_QUERY_HEAP_TYPE_OCCLUSION;qh.Count=2;
        Hr(device->CreateQueryHeap(&qh,IID_PPV_ARGS(&queries)),"Mesure de visibilité");
        D3D12_HEAP_PROPERTIES hp{};hp.Type=D3D12_HEAP_TYPE_READBACK;
        D3D12_RESOURCE_DESC rb{};rb.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;rb.Width=2*sizeof(UINT64);
        rb.Height=rb.DepthOrArraySize=rb.MipLevels=rb.SampleDesc.Count=1;rb.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        Hr(device->CreateCommittedResource(&hp,D3D12_HEAP_FLAG_NONE,&rb,D3D12_RESOURCE_STATE_COPY_DEST,
            nullptr,IID_PPV_ARGS(&readback)),"Lecture de visibilité");
        Hr(allocator->Reset(),"Préparation forêt");Hr(list->Reset(allocator.Get(),nullptr),"Préparation DXR");
        forest.loadModels();submitAndWait();
        auto viewHeap=[&](D3D12_DESCRIPTOR_HEAP_TYPE type,unsigned n,ComPtr<ID3D12DescriptorHeap>& heap){
            D3D12_DESCRIPTOR_HEAP_DESC desc{type,n*xr.ViewCount(),D3D12_DESCRIPTOR_HEAP_FLAG_NONE,0};
            Hr(device->CreateDescriptorHeap(&desc,IID_PPV_ARGS(&heap)),"Vues XR");
        };
        viewHeap(D3D12_DESCRIPTOR_HEAP_TYPE_RTV,unsigned(xr.Colors().size()),rtv);
        viewHeap(D3D12_DESCRIPTOR_HEAP_TYPE_DSV,unsigned(xr.Depths().size()),dsv);
        for(UINT eye=0;eye<xr.ViewCount();++eye){
            D3D12_RENDER_TARGET_VIEW_DESC c{};c.Format=xr.Format();c.ViewDimension=D3D12_RTV_DIMENSION_TEXTURE2DARRAY;
            c.Texture2DArray={0,eye,1,0};
            for(UINT i=0;i<xr.Colors().size();++i)
                device->CreateRenderTargetView(xr.Colors()[i].texture,&c,handle(rtv,i*xr.ViewCount()+eye));
            D3D12_DEPTH_STENCIL_VIEW_DESC z{};z.Format=DXGI_FORMAT_D32_FLOAT;z.ViewDimension=D3D12_DSV_DIMENSION_TEXTURE2DARRAY;
            z.Texture2DArray={0,eye,1};
            for(UINT i=0;i<xr.Depths().size();++i)
                device->CreateDepthStencilView(xr.Depths()[i].texture,&z,handle(dsv,i*xr.ViewCount()+eye));
        }
    }
    D3D12_CPU_DESCRIPTOR_HANDLE handle(const ComPtr<ID3D12DescriptorHeap>& heap,UINT index){
        auto h=heap->GetCPUDescriptorHandleForHeapStart();
        h.ptr+=size_t(index)*device->GetDescriptorHandleIncrementSize(heap->GetDesc().Type);return h;
    }
    void upload(ComPtr<ID3D12Resource>& resource,const void* bytes,size_t len){
        if(!resource||resource->GetDesc().Width<len){
            D3D12_HEAP_PROPERTIES heap{};heap.Type=D3D12_HEAP_TYPE_UPLOAD;heap.CreationNodeMask=heap.VisibleNodeMask=1;
            D3D12_RESOURCE_DESC d{};d.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;d.Width=len;
            d.Height=d.DepthOrArraySize=d.MipLevels=d.SampleDesc.Count=1;d.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
            resource.Reset();
            Hr(device->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&d,D3D12_RESOURCE_STATE_GENERIC_READ,
                nullptr,IID_PPV_ARGS(&resource)),"Geometrie");
        }
        void* dst=nullptr;D3D12_RANGE range{};
        Hr(resource->Map(0,&range,&dst),"Upload");std::memcpy(dst,bytes,len);resource->Unmap(0,nullptr);
    }
    float spread{};
    XMMATRIX placement(const XMMATRIX& anchor,const Trial& t,int part)const{
        return XMMatrixRotationX(-XMConvertToRadians(t.angle()))*
               XMMatrixTranslation(0,0,t.distance())*XMMatrixRotationY(part?spread:-spread)*
               XMMatrixRotationX(-XMConvertToRadians(4))*anchor;
    }
    void scenes(const Trial& t){
        spread=0;replant=true;treeTriangles=0;exposed=-1;
        Pair pair(t);
        for(int j=0;j<2;++j){
            Scene scene((j!=0)!=t.reverse?pair.alt:pair.ref,t);
            if(t.side())for(auto& vertex:scene.mesh)
                spread=std::max(spread,halfWidth(t,vertex)+XMConvertToRadians(1));
            for(const auto& tree:scene.trees){
                if(j==0)treeTriangles+=forest.counts[tree.model];
                if(t.side())spread=std::max(spread,crownWidth(t,tree,forest.radii[tree.model],forest.heights[tree.model])+XMConvertToRadians(1));
            }
            planting[j]=std::move(scene.trees);
            groundSize=UINT(scene.groundVertices);
            sizes[j]=unsigned(scene.mesh.size());
            upload(meshes[j],scene.mesh.data(),sizes[j]*sizeof(Vertex));
        }
    }
    void updatePanel(){upload(panel,art.bits,Panel::w*Panel::h*4);}
    void draw(OASIS::XR& xr,OASIS::XRFrame& f,const XMMATRIX& anchor,const Trial& t,int view,float time,bool showPanel){
        Hr(allocator->Reset(),"Reset");Hr(list->Reset(allocator.Get(),pipeline.Get()),"Reset commands");
        if(replant){
            for(int j=0;j<2;++j)forest.plant(j,planting[j]);
            replant=false;
        }
        list->SetGraphicsRootSignature(root.Get());list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        D3D12_VIEWPORT vp{0,0,float(xr.Width()),float(xr.Height()),0,1};
        D3D12_RECT sc{0,0,LONG(xr.Width()),LONG(xr.Height())};
        list->RSSetViewports(1,&vp);list->RSSetScissorRects(1,&sc);
        auto barrier=[&](ID3D12Resource* r,D3D12_RESOURCE_STATES s,bool release){
            D3D12_RESOURCE_BARRIER b{};b.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
            b.Transition={r,D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,D3D12_RESOURCE_STATE_COMMON,s};
            if(release)std::swap(b.Transition.StateBefore,b.Transition.StateAfter);
            list->ResourceBarrier(1,&b);
        };
        auto states=[&](bool end){
            barrier(xr.Colors()[f.color].texture,D3D12_RESOURCE_STATE_RENDER_TARGET,end);
            barrier(xr.Depths()[f.depth].texture,D3D12_RESOURCE_STATE_DEPTH_WRITE,end);
        };
        states(false);
        bool observed=false;
        auto card=XMMatrixTranslation(0,0,1.76f)*anchor;
        for(UINT i=0;i<f.viewCount;++i){
            auto c=handle(rtv,f.color*xr.ViewCount()+i),z=handle(dsv,f.depth*xr.ViewCount()+i);
            list->OMSetRenderTargets(1,&c,FALSE,&z);list->ClearRenderTargetView(c,sand,0,nullptr);
            list->ClearDepthStencilView(z,D3D12_CLEAR_FLAG_DEPTH,0.f,0,0,nullptr);
            auto paint=[&](const XMMATRIX& m,ID3D12Resource* r,UINT n,bool ui,UINT start=0,bool count=false){
                list->SetPipelineState(count?countGround.Get():pipeline.Get());list->SetGraphicsRootSignature(root.Get());
                struct {XMFLOAT4X4 matrix;float seconds,opacity,isPanel,pad;} data{};
                XMStoreFloat4x4(&data.matrix,m*XMLoadFloat4x4(&f.vp[i]));
                data.seconds=time;data.opacity=1;data.isPanel=ui?1.f:0.f;
                list->SetGraphicsRoot32BitConstants(0,20,&data,0);
                list->SetGraphicsRootShaderResourceView(1,r->GetGPUVirtualAddress());list->DrawInstanced(n,1,start,0);
            };
            if(view>=0)for(int j=0;j<2;++j){
                if(t.side()||j==view){
                    auto model=placement(anchor,t,j);
                    if(i==0&&j==int(t.reverse)&&exposed<0){
                        auto count=[&](UINT index){
                            list->BeginQuery(queries.Get(),D3D12_QUERY_TYPE_OCCLUSION,index);
                            paint(model,meshes[j].Get(),groundSize,false,0,true);
                            list->EndQuery(queries.Get(),D3D12_QUERY_TYPE_OCCLUSION,index);
                        };
                        paint(model,meshes[j].Get(),groundSize,false);
                        count(0);
                        if(sizes[j]>groundSize)paint(model,meshes[j].Get(),sizes[j]-groundSize,false,groundSize);
                        forest.draw(j,model,f,i);
                        count(1);
                        list->ResolveQueryData(queries.Get(),D3D12_QUERY_TYPE_OCCLUSION,0,2,readback.Get(),0);
                        observed=true;
                    }else{
                        paint(model,meshes[j].Get(),sizes[j],false);
                        forest.draw(j,model,f,i);
                    }
                }
            }
            if(showPanel&&view<0)paint(card,panel.Get(),6,true);
        }
        states(true);submitAndWait();
        if(observed){
            void* ptr{};D3D12_RANGE range{0,2*sizeof(UINT64)};
            Hr(readback->Map(0,&range,&ptr),"Lecture du sol visible");
            auto values=static_cast<const UINT64*>(ptr);
            if(values[0])exposed=100.*double(values[1])/double(values[0]);
            D3D12_RANGE none{};readback->Unmap(0,&none);
        }
        f.presentationFence=submitted;f.submitted=true;
    }
};
}
