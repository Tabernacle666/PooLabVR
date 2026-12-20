#pragma once
#include "Torque.h"
#include "mg2/Mg2Gpu.h"
#include <cstdio>
#include <cstring>

namespace OASIS::Torque {
using MG2::ComPtr;
using MG2::Hr;
struct Display {float tangent[2][4]{};uint32_t sampling{};};
struct Reading {
    ComPtr<ID3D12Resource> panel,read;
    uint64_t version{},source{};
    float level{};
    double time{};
    uint32_t instances{};
    bool pending{},sampled{};
};
struct Panel {
    static constexpr uint32_t bytes=1024*256*4;
    ComPtr<ID3D12Resource> ledger;
    ComPtr<ID3D12RootSignature> signature;
    ComPtr<ID3D12PipelineState> clear;
    ComPtr<ID3D12QueryHeap> clock;
    uint64_t hz{},version{};
    HDC dc{};
    HBITMAP image{},previous{};
    HFONT valueFont{},labelFont{};
    void* pixels{};
    double painted=-1,lastFrame{},lastSample=-1;
    std::FILE* report{};
    double origin{};
    ~Panel(){
        if(report)std::fclose(report);
        if(dc&&previous)SelectObject(dc,previous);
        if(image)DeleteObject(image);
        if(dc)DeleteDC(dc);
        if(valueFont)DeleteObject(valueFont);
        if(labelFont)DeleteObject(labelFont);
    }
    static ComPtr<ID3D12Resource> Buffer(ID3D12Device* device,UINT64 length,D3D12_HEAP_TYPE type,D3D12_RESOURCE_STATES state){
        D3D12_HEAP_PROPERTIES props{};props.Type=type;props.CreationNodeMask=props.VisibleNodeMask=1;
        D3D12_RESOURCE_DESC desc{D3D12_RESOURCE_DIMENSION_BUFFER,0,length,1,1,1,DXGI_FORMAT_UNKNOWN,{1,0},D3D12_TEXTURE_LAYOUT_ROW_MAJOR,
            type==D3D12_HEAP_TYPE_DEFAULT?D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS:D3D12_RESOURCE_FLAG_NONE};
        ComPtr<ID3D12Resource> result;
        Hr(device->CreateCommittedResource(&props,D3D12_HEAP_FLAG_NONE,&desc,state,nullptr,IID_PPV_ARGS(&result)),"Torque buffer");
        return result;
    }
    void Open(ID3D12Device* device,ID3D12CommandQueue* queue,const MG2::ShaderLoader& shader){
        report=std::fopen("torque.csv","w");
        if(report)std::fputs("time_s,slider_pct,instances,source_triangles,mg2_triangles,visible_stereo_unique,lower_bound,gpu_sample_ms,gpu_regular_ema_ms,submit_fps_ema\n",report);
        Hr(queue->GetTimestampFrequency(&hz),"GPU frequency");
        D3D12_QUERY_HEAP_DESC queries{D3D12_QUERY_HEAP_TYPE_TIMESTAMP,6,0};
        Hr(device->CreateQueryHeap(&queries,IID_PPV_ARGS(&clock)),"GPU clock");
        ledger=Buffer(device,16+4194304ull*8,D3D12_HEAP_TYPE_DEFAULT,D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        D3D12_ROOT_PARAMETER uav{};uav.ParameterType=D3D12_ROOT_PARAMETER_TYPE_UAV;
        D3D12_ROOT_SIGNATURE_DESC desc{1,&uav,0,nullptr,D3D12_ROOT_SIGNATURE_FLAG_NONE};
        ComPtr<ID3DBlob> blob,errors;
        Hr(D3D12SerializeRootSignature(&desc,D3D_ROOT_SIGNATURE_VERSION_1,&blob,&errors),"Torque signature");
        Hr(device->CreateRootSignature(0,blob->GetBufferPointer(),blob->GetBufferSize(),IID_PPV_ARGS(&signature)),"Torque root");
        auto code=shader(L"ClearLedger");
        D3D12_COMPUTE_PIPELINE_STATE_DESC pso{};pso.pRootSignature=signature.Get();pso.CS={code.data(),code.size()};
        Hr(device->CreateComputePipelineState(&pso,IID_PPV_ARGS(&clear)),"Torque clear");
        dc=CreateCompatibleDC(nullptr);
        BITMAPINFO info{};info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
        info.bmiHeader.biWidth=1024;info.bmiHeader.biHeight=-256;
        info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;
        image=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&pixels,nullptr,0);
        auto font=[](int height){return CreateFontW(-height,0,0,0,FW_BOLD,0,0,0,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,DEFAULT_PITCH,L"Consolas");};
        valueFont=font(40);labelFont=font(26);
        if(!dc||!image||!pixels||!valueFont||!labelFont)throw std::runtime_error("Torque HUD");
        previous=static_cast<HBITMAP>(SelectObject(dc,image));
        SetBkMode(dc,TRANSPARENT);
    }
    void Paint(const Meter& m){
        const auto mint=RGB(64,240,210),amber=RGB(255,185,85),white=RGB(239,247,255),slate=RGB(157,184,201);
        auto rect=[&](int x,int y,int w,int h,COLORREF color){
            RECT r{x,y,x+w,y+h};SetDCBrushColor(dc,color);FillRect(dc,&r,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
        };
        auto label=[&](int x,int y,COLORREF color,HFONT font,const char* format,auto... values){
            char s[96];std::snprintf(s,sizeof(s),format,values...);
            SelectObject(dc,font);SetTextColor(dc,color);TextOutA(dc,x,y,s,int(std::strlen(s)));
        };
        auto number=[](uint64_t n){
            auto s=std::to_string(n);
            for(int i=int(s.size())-3;i>0;i-=3)s.insert(i," ");
            return s;
        };
        rect(0,0,1024,256,RGB(6,17,31));rect(0,0,1024,4,mint);
        label(24,12,mint,valueFont,"TORQUE");
        label(222,19,slate,labelFont,"OASIS / MG2");
        label(525,18,white,labelFont,"%5.1f IPS",m.fps);
        label(742,18,m.gpuMs>13.89?amber:mint,labelFont,"GPU %6.2f ms",m.gpuMs);
        rect(24,61,976,2,RGB(40,64,78));
        label(24,73,slate,labelFont,"TRI. VISIBLES VR");
        label(345,73,slate,labelFont,"TRI. MG2");
        label(683,73,slate,labelFont,"TRI. SOURCE");
        label(24,102,mint,valueFont,"%s%s",m.overflow?">=":"",m.valid?number(m.visible).c_str():"...");
        label(345,102,white,valueFont,"%s",m.valid?number(m.selected).c_str():"...");
        label(683,102,white,valueFont,"%s",m.valid?number(m.source).c_str():"...");
        label(24,157,amber,labelFont,"CHARGE %3.0f %%",m.level*100);
        label(315,157,white,labelFont,"%s INSTANCES",m.valid?number(m.instances).c_str():"...");
        label(795,157,slate,labelFont,"STICK  <  >");
        int x=int(959*m.level);
        rect(32,213,960,10,RGB(47,70,88));rect(32,213,x,10,amber);
        for(int i=0;i<=12;++i)rect(32+80*i,209,2,18,slate);
        rect(24+x,201,16,34,white);
        GdiFlush();++version;
    }
    void Begin(ID3D12Device* device,ID3D12GraphicsCommandList4* l,Reading& r,MG2::FrameWork& work,
               uint32_t slot,Meter& m,double now,Display& display){
        if(!r.read){
            r.read=Buffer(device,32,D3D12_HEAP_TYPE_READBACK,D3D12_RESOURCE_STATE_COPY_DEST);
            r.panel=Buffer(device,bytes,D3D12_HEAP_TYPE_UPLOAD,D3D12_RESOURCE_STATE_GENERIC_READ);
        }
        if(r.pending){
            void* raw{};D3D12_RANGE range{0,32};
            Hr(r.read->Map(0,&range,&raw),"Torque readback");
            const auto* times=static_cast<const uint64_t*>(raw);
            if(r.sampled){
                auto stats=static_cast<const uint32_t*>(raw);
                m.instances=r.instances;m.selected=work.selected;m.visible=stats[4];m.overflow=stats[5]!=0;
                m.source=r.source;
                if(report){
                    std::fprintf(report,"%.4f,%.2f,%u,%llu,%u,%u,%u,%.4f,%.4f,%.3f\n",
                        r.time,r.level*100,m.instances,static_cast<unsigned long long>(m.source),m.selected,
                        m.visible,unsigned(m.overflow),(times[1]-times[0])*1000./hz,m.gpuMs,m.fps);
                    std::fflush(report);
                }
                m.valid=true;
            }else{
                double dt=(times[1]-times[0])*1000./hz;
                m.gpuMs=m.gpuMs?.9*m.gpuMs+.1*dt:dt;
            }
            D3D12_RANGE none{};r.read->Unmap(0,&none);
        }
        if(lastFrame&&now>lastFrame){
            const double rate=1./(now-lastFrame);
            m.fps=m.fps?.9*m.fps+.1*rate:rate;
        }
        lastFrame=now;
        if(!version||now-painted>=.08){Paint(m);painted=now;}
        if(r.version!=version){
            void* out{};D3D12_RANGE none{};
            Hr(r.panel->Map(0,&none,&out),"Torque panel");
            std::memcpy(out,pixels,bytes);r.panel->Unmap(0,nullptr);r.version=version;
        }
        r.pending=true;r.sampled=now-lastSample>=.5;display.sampling=r.sampled;
        if(!origin)origin=now;
        r.time=now-origin;r.level=m.level;r.source=m.authored;
        r.instances=m.pages*256+10;
        l->EndQuery(clock.Get(),D3D12_QUERY_TYPE_TIMESTAMP,slot*2);
        if(r.sampled){
            lastSample=now;
            l->SetComputeRootSignature(signature.Get());l->SetPipelineState(clear.Get());
            l->SetComputeRootUnorderedAccessView(0,ledger->GetGPUVirtualAddress());
            l->Dispatch(8193,1,1);
            D3D12_RESOURCE_BARRIER b{};b.Type=D3D12_RESOURCE_BARRIER_TYPE_UAV;b.UAV.pResource=ledger.Get();l->ResourceBarrier(1,&b);
        }
    }
    void Bind(ID3D12GraphicsCommandList4* l,Reading& r,const Display& display){
        l->SetGraphicsRootUnorderedAccessView(13,ledger->GetGPUVirtualAddress());
        l->SetGraphicsRootShaderResourceView(14,r.panel->GetGPUVirtualAddress());
        l->SetGraphicsRoot32BitConstants(15,9,&display,0);
    }
    void End(ID3D12GraphicsCommandList4* l,Reading& r,uint32_t slot){
        l->EndQuery(clock.Get(),D3D12_QUERY_TYPE_TIMESTAMP,slot*2+1);
        l->ResolveQueryData(clock.Get(),D3D12_QUERY_TYPE_TIMESTAMP,slot*2,2,r.read.Get(),0);
        if(r.sampled){
            D3D12_RESOURCE_BARRIER b{};b.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
            b.Transition={ledger.Get(),0,D3D12_RESOURCE_STATE_UNORDERED_ACCESS,D3D12_RESOURCE_STATE_COPY_SOURCE};
            l->ResourceBarrier(1,&b);l->CopyBufferRegion(r.read.Get(),16,ledger.Get(),0,16);
            std::swap(b.Transition.StateBefore,b.Transition.StateAfter);l->ResourceBarrier(1,&b);
        }
    }
};
}
