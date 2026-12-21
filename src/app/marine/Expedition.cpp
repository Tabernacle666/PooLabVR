#include "Reef.h"
#include "Graphics.h"
#include "VrInputMapping.h"
#include <wrl/client.h>
#include <fstream>
#include <mmreg.h>
#include <xaudio2.h>

namespace marine {
using namespace OASIS;
using Microsoft::WRL::ComPtr;
namespace {
V vec(XMFLOAT3 p){return {p.x,p.y,p.z};}
struct Rig {
    Dive s;
    double previous{};
    bool centered{};
    V reference{};
    float zero{};
    static bool update(void* context,FrameInput& f,const Pose* raw,bool,XMFLOAT4X4& tracking){
        auto& self=*static_cast<Rig*>(context);
        auto& d=self.s;
        const auto& a=StandardVrActions();
        float dt=self.previous?float(f.time-self.previous):1.f/72;
        self.previous=f.time;
        if(!raw||!f.focused){
            for(int i=0;i<2;i++){d.valid[i]=false;d.release(i);d.strength[i]=0;}
            return false;
        }
        auto dir=TransformDirection({0,0,1},Matrix(*raw));
        float bearing=std::atan2(dir.x,dir.z);
        if(!self.centered||f.Pressed(a.recenter)||f.Pressed(a.capture)){
            self.reference=vec(raw->p);self.zero=bearing;self.centered=true;
            d.yaw=d.pitch=0;d.velocity={};
            for(int i=0;i<2;i++){d.valid[i]=false;d.release(i);}
        }
        Controls c;
        c.heading=bearing-self.zero;
        auto m=f.Vector(a.move),r=f.Vector(a.turn);
        c.forward=m.y;c.strafe=m.x;c.turn=r.x;c.lift=r.y;
        c.next=f.Pressed(a.vehicleRearBrake,1);c.back=f.Pressed(a.shuttle,1);
        c.home=f.Pressed(a.capture,0);c.lamp=f.Pressed(a.gravity,0);
        c.assist=f.Pressed(a.noclip,1);
        for(unsigned i=0;i<2;i++){
            const auto& p=f.PoseState(a.handPose,i);
            c.hand[i]={rotate(vec(p.pose.p)-self.reference,-self.zero),p.tracked,
                f.Down(a.grab,i),f.Down(i?a.secondary:a.primary,i)};
        }
        d.step(c,dt);
        auto q=self.reference;
        // Move the room, preserving physical head motion and native eye separation.
        auto world=XMMatrixTranslation(-q.x,-q.y,-q.z)*XMMatrixRotationY(-self.zero)*
            XMMatrixRotationX(-d.pitch)*XMMatrixRotationY(d.yaw)*
            XMMatrixTranslation(d.eye.x,d.eye.y,d.eye.z);
        XMStoreFloat4x4(&tracking,world);
        f.head=FromMatrix(Matrix(*raw)*world);
        return f.Pressed(a.quit,0);
    }
    static void event(void* context,TrackingEvent e){
        if(e!=TrackingEvent::ReferenceSpaceRebased)static_cast<Rig*>(context)->centered=false;
    }
};
struct Camera {
    XMFLOAT4X4 vp;
    V eye;float time;
    V beam;float lamp;
    float dx,dy,in,out;
};
static_assert(sizeof(Camera)==112&&sizeof(Vertex)==40);
std::vector<char> shader(const char* path){
    std::ifstream file(path,std::ios::binary|std::ios::ate);
    if(!file||file.tellg()<=0)Fail(path);
    std::vector<char> bytes(static_cast<size_t>(file.tellg()));
    file.seekg(0);if(!file.read(bytes.data(),bytes.size()))Fail(path);
    return bytes;
}
struct Buffer {
    ComPtr<ID3D12Resource> resource;
    D3D12_VERTEX_BUFFER_VIEW view{};
    void upload(ID3D12Device* device,const Mesh& mesh){
        auto n=UINT(mesh.verts.size()*sizeof(Vertex));
        if(!resource||resource->GetDesc().Width<n){
            D3D12_HEAP_PROPERTIES hp{};hp.Type=D3D12_HEAP_TYPE_UPLOAD;
            hp.CreationNodeMask=hp.VisibleNodeMask=1;
            D3D12_RESOURCE_DESC b{};b.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;
            b.Width=std::max(n,4u*1024u*1024u);b.Height=b.DepthOrArraySize=b.MipLevels=1;
            b.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;b.SampleDesc.Count=1;
            resource.Reset();
            Hr(device->CreateCommittedResource(&hp,D3D12_HEAP_FLAG_NONE,&b,D3D12_RESOURCE_STATE_GENERIC_READ,
                nullptr,IID_PPV_ARGS(&resource)),"Marine VB");
        }
        void* data=nullptr;D3D12_RANGE empty{};
        Hr(resource->Map(0,&empty,&data),"Marine upload");
        std::memcpy(data,mesh.verts.data(),n);
        resource->Unmap(0,nullptr);
        view={resource->GetGPUVirtualAddress(),n,sizeof(Vertex)};
    }
};
struct Renderer {
    ID3D12Device* device;
    ID3D12CommandQueue* queue;
    ComPtr<ID3D12RootSignature> root;
    ComPtr<ID3D12PipelineState> pipeline;
    ComPtr<ID3D12DescriptorHeap> colors,depths;
    ComPtr<ID3D12Fence> fence;
    UINT64 serial{};
    struct EyeSurface {
        bool wet{};
        float entered=-100,left=-100;
    } water[MaxViews];
    Buffer landscape;
    Mesh animation;
    struct Slot {
        Buffer live;
        ComPtr<ID3D12CommandAllocator> allocator;
        ComPtr<ID3D12GraphicsCommandList> list;
        UINT64 last{};
    } ring[3];
    D3D12_CPU_DESCRIPTOR_HANDLE handle(ID3D12DescriptorHeap* heap,UINT slot){
        auto h=heap->GetCPUDescriptorHandleForHeapStart();
        h.ptr+=slot*device->GetDescriptorHandleIncrementSize(heap->GetDesc().Type);
        return h;
    }
    Renderer(Graphics& g,XR& xr,Dive& dive):device(g.Device()),queue(g.Queue()){
        Mesh land;land.landscape(dive);landscape.upload(device,land);
        D3D12_ROOT_PARAMETER p{};p.ParameterType=D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
        p.Constants.Num32BitValues=sizeof(Camera)/4;
        D3D12_ROOT_SIGNATURE_DESC sig{};sig.NumParameters=1;sig.pParameters=&p;
        sig.Flags=D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;
        ComPtr<ID3DBlob> blob;
        Hr(D3D12SerializeRootSignature(&sig,D3D_ROOT_SIGNATURE_VERSION_1,&blob,nullptr),"Marine signature");
        Hr(device->CreateRootSignature(0,blob->GetBufferPointer(),blob->GetBufferSize(),IID_PPV_ARGS(&root)),"Marine root");
        D3D12_INPUT_ELEMENT_DESC layout[]={
            {"POSITION",0,DXGI_FORMAT_R32G32B32_FLOAT,0,0,D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,0},
            {"NORMAL",0,DXGI_FORMAT_R32G32B32_FLOAT,0,12,D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,0},
            {"COLOR",0,DXGI_FORMAT_R32G32B32_FLOAT,0,24,D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,0},
            {"TEXCOORD",0,DXGI_FORMAT_R32_FLOAT,0,36,D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,0}};
        auto vs=shader("shaders/MarineVS.cso"),ps=shader("shaders/MarinePS.cso");
        D3D12_GRAPHICS_PIPELINE_STATE_DESC o{};
        o.InputLayout={layout,4};o.pRootSignature=root.Get();
        o.VS={vs.data(),vs.size()};o.PS={ps.data(),ps.size()};
        o.RasterizerState.FillMode=D3D12_FILL_MODE_SOLID;o.RasterizerState.CullMode=D3D12_CULL_MODE_NONE;
        o.RasterizerState.DepthClipEnable=TRUE;
        auto& blend=o.BlendState.RenderTarget[0];
        blend.SrcBlend=blend.SrcBlendAlpha=D3D12_BLEND_ONE;
        blend.DestBlend=blend.DestBlendAlpha=D3D12_BLEND_ZERO;
        blend.BlendOp=blend.BlendOpAlpha=D3D12_BLEND_OP_ADD;
        blend.LogicOp=D3D12_LOGIC_OP_NOOP;blend.RenderTargetWriteMask=D3D12_COLOR_WRITE_ENABLE_ALL;
        o.DepthStencilState.DepthEnable=TRUE;o.DepthStencilState.DepthWriteMask=D3D12_DEPTH_WRITE_MASK_ALL;
        o.DepthStencilState.DepthFunc=D3D12_COMPARISON_FUNC_GREATER_EQUAL;
        o.DSVFormat=DXGI_FORMAT_D32_FLOAT;o.SampleDesc.Count=1;o.SampleMask=UINT_MAX;
        o.PrimitiveTopologyType=D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        o.NumRenderTargets=1;o.RTVFormats[0]=xr.Format();
        Hr(device->CreateGraphicsPipelineState(&o,IID_PPV_ARGS(&pipeline)),"Marine PSO");
        D3D12_DESCRIPTOR_HEAP_DESC heap{};
        heap.Type=D3D12_DESCRIPTOR_HEAP_TYPE_RTV;heap.NumDescriptors=UINT(xr.Colors().size())*xr.ViewCount();
        Hr(device->CreateDescriptorHeap(&heap,IID_PPV_ARGS(&colors)),"Marine RTV");
        heap.Type=D3D12_DESCRIPTOR_HEAP_TYPE_DSV;heap.NumDescriptors=UINT(xr.Depths().size())*xr.ViewCount();
        Hr(device->CreateDescriptorHeap(&heap,IID_PPV_ARGS(&depths)),"Marine DSV");
        for(UINT i=0;i<xr.ViewCount();i++){
            D3D12_RENDER_TARGET_VIEW_DESC r{};r.Format=xr.Format();
            r.ViewDimension=D3D12_RTV_DIMENSION_TEXTURE2DARRAY;r.Texture2DArray.FirstArraySlice=i;r.Texture2DArray.ArraySize=1;
            for(UINT j=0;j<xr.Colors().size();j++)
                device->CreateRenderTargetView(xr.Colors()[j].texture,&r,handle(colors.Get(),j*xr.ViewCount()+i));
            D3D12_DEPTH_STENCIL_VIEW_DESC d{};d.Format=DXGI_FORMAT_D32_FLOAT;
            d.ViewDimension=D3D12_DSV_DIMENSION_TEXTURE2DARRAY;d.Texture2DArray.FirstArraySlice=i;d.Texture2DArray.ArraySize=1;
            for(UINT j=0;j<xr.Depths().size();j++)
                device->CreateDepthStencilView(xr.Depths()[j].texture,&d,handle(depths.Get(),j*xr.ViewCount()+i));
        }
        Hr(device->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(&fence)),"Marine fence");
        for(auto& s:ring){
            Hr(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,IID_PPV_ARGS(&s.allocator)),"Marine allocator");
            Hr(device->CreateCommandList(0,D3D12_COMMAND_LIST_TYPE_DIRECT,s.allocator.Get(),nullptr,IID_PPV_ARGS(&s.list)),"Marine list");
            Hr(s.list->Close(),"Marine close");
        }
    }
    void wait(UINT64 target){
        if(fence->GetCompletedValue()<target)Hr(fence->SetEventOnCompletion(target,nullptr),"Marine fence wait");
    }
    ~Renderer(){wait(serial);}
    void draw(XR& xr,XRFrame& f,const Dive& dive){
        auto& s=ring[serial%3];
        animation.frame(dive);
        wait(s.last);s.live.upload(device,animation);
        Hr(s.allocator->Reset(),"Marine allocator reset");
        auto* cmd=s.list.Get();Hr(cmd->Reset(s.allocator.Get(),pipeline.Get()),"Marine reset");
        cmd->SetGraphicsRootSignature(root.Get());
        cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        D3D12_VIEWPORT viewport{0,0,float(xr.Width()),float(xr.Height()),0,1};
        D3D12_RECT rect{0,0,LONG(xr.Width()),LONG(xr.Height())};
        cmd->RSSetViewports(1,&viewport);cmd->RSSetScissorRects(1,&rect);
        auto beam=vec(TransformDirection({0,0,1},Matrix(f.input.head)));
        for(UINT i=0;i<f.viewCount;i++){
            auto color=handle(colors.Get(),f.color*f.viewCount+i);
            auto depth=handle(depths.Get(),f.depth*f.viewCount+i);
            const float black[]={0,0,0,1};
            cmd->ClearRenderTargetView(color,black,0,nullptr);
            cmd->ClearDepthStencilView(depth,D3D12_CLEAR_FLAG_DEPTH,0,0,0,nullptr);
            cmd->OMSetRenderTargets(1,&color,FALSE,&depth);
            V eye=vec(f.eyes[i]);
            auto& state=water[i];
            bool below=eye.y<surface(eye,dive.time);
            if(below!=state.wet){
                (below?state.entered:state.left)=dive.time;
                state.wet=below;
            }
            Camera camera{f.vp[i],eye,dive.time,beam,float(dive.lamp),
                1.f/xr.Width(),1.f/xr.Height(),dive.time-state.entered,dive.time-state.left};
            cmd->SetGraphicsRoot32BitConstants(0,sizeof(Camera)/4,&camera,0);
            for(auto* b:{&landscape,&s.live}){
                cmd->IASetVertexBuffers(0,1,&b->view);
                cmd->DrawInstanced(b->view.SizeInBytes/sizeof(Vertex),1,0,0);
            }
        }
        Hr(cmd->Close(),"Marine submit");
        ID3D12CommandList* batch[]={cmd};queue->ExecuteCommandLists(1,batch);
        Hr(queue->Signal(fence.Get(),++serial),"Marine signal");s.last=serial;
        f.submitted=true;
    }
};
// Two continuous procedural beds, plus the transient of a water crossing.
struct Sound {
    ComPtr<IXAudio2> engine;
    IXAudio2MasteringVoice* master{};
    IXAudio2SourceVoice* voice[3]{};
    std::vector<float> samples[3];
    bool submerged{};
    Sound(){
        if(FAILED(XAudio2Create(&engine))||FAILED(engine->CreateMasteringVoice(&master)))return;
        WAVEFORMATEX format{WAVE_FORMAT_IEEE_FLOAT,1,24000,96000,4,32,0};
        unsigned seed=11;
        float low=0,high=0;
        for(int i=0;i<24000*8;i++){
            seed=seed*1664525u+1013904223u;
            float noise=2*float(seed>>8)/16777216.f-1;
            low+=.019f*(noise-low);high+=.26f*(noise-high);
            float t=i/24000.f;
            samples[0].push_back((high*.122f+low*.34f)*(.66f+.33f*std::sin(t*tau*.25f)));
            samples[1].push_back(.24f*low+.015f*std::sin(t*tau*83+3*std::sin(t*tau*.375f)));
            if(i<18000)samples[2].push_back((.32f*high+.052f*std::sin(t*tau*(230+300*t)))*std::exp(-5*t));
        }
        for(int i=0;i<3;i++){
            if(FAILED(engine->CreateSourceVoice(&voice[i],&format)))continue;
            XAUDIO2_BUFFER b{};b.AudioBytes=UINT32(samples[i].size()*4);
            b.pAudioData=reinterpret_cast<BYTE*>(samples[i].data());b.LoopCount=XAUDIO2_LOOP_INFINITE;
            voice[i]->SetVolume(0);
            if(i<2){voice[i]->SubmitSourceBuffer(&b);voice[i]->Start();}
        }
    }
    void tick(const Dive& d){
        float wet=sat(.5f+(surface(d.eye,d.time)-d.eye.y)*7);
        if(voice[0])voice[0]->SetVolume((1-wet)*(.22f+.76f*sat(1-std::abs(d.eye.z)*.11f)));
        if(voice[1])voice[1]->SetVolume(wet);
        if(voice[2]&&submerged!=d.wet){
            voice[2]->Stop();voice[2]->FlushSourceBuffers();
            XAUDIO2_BUFFER b{};b.AudioBytes=UINT32(samples[2].size()*4);
            b.pAudioData=reinterpret_cast<BYTE*>(samples[2].data());
            voice[2]->SubmitSourceBuffer(&b);voice[2]->SetVolume(.72f);voice[2]->Start();
        }
        submerged=d.wet;
    }
    ~Sound(){
        for(auto* v:voice)if(v)v->DestroyVoice();
        if(master)master->DestroyVoice();
    }
};
}
int expedition(std::atomic<bool>& stop,std::atomic<bool>& seen){
    struct Apartment {
        Apartment(){Hr(CoInitializeEx(nullptr,COINIT_MULTITHREADED),"Marine COM");}
        ~Apartment(){CoUninitialize();}
    } apartment;
    std::ofstream log("../../../.oasis-local/marine-latest.log");
    log<<"marine test=1 route=forest,lagoon,300,10900\n"<<std::flush;
    InputSystem input;DeclareStandardVrInputActions(input);
    if(!input.LoadConfiguration(L"input.ini"))Fail("Marine input.ini");
    Rig rig;
    Graphics graphics;
    XR xr;
    xr.InitializeInstance({"OASIS Marine","OASIS",1},input,{&rig,Rig::update,Rig::event});
    graphics.Initialize(xr.GraphicsRequirements());
    xr.InitializeSession(graphics.Device(),graphics.Queue());
    Renderer render(graphics,xr,rig.s);
    Sound sound;
    double start=Clock();unsigned frames=0,split=0;
    while(!stop.load()&&!xr.ExitRequested()){
        xr.PollEvents();
        if(!xr.Running()){Sleep(8);continue;}
        XRFrame f{};
        if(!xr.BeginFrame(f))continue;
        auto& d=rig.s;
        if(f.input.focused&&f.headValid){
            sound.tick(d);
            for(unsigned i=0;i<2;i++)if(d.strength[i]>0)
                xr.Haptic({i,d.strength[i],.044f,f.input.frameId,StandardVrActions().feedback});
        }
        if(f.render&&f.headValid){
            xr.LocateLate(f);
            if(f.tracked&&xr.AcquireSwapchains(f)){
                render.draw(xr,f,d);
                if(f.viewCount==2){
                    auto wet=[&](int i){V p=vec(f.eyes[i]);return p.y<surface(p,d.time);};
                    if(wet(0)!=wet(1))++split;
                }
            }
        }
        xr.EndFrame(f);
        if(f.submitted){seen.store(true);++frames;}
        double now=Clock();
        if(now-start>=1){
            log<<"seconds="<<d.time<<" submitted_Hz="<<frames/(now-start)
               <<" depth_m="<<-d.eye.y<<" z="<<d.eye.z<<" split_eye_frames="<<split
               <<" moving="<<d.moving<<" grip="<<d.hold[0]<<","<<d.hold[1]
               <<" shell_buried="<<d.items[0].buried<<std::endl;
            frames=split=0;start=now;
        }
    }
    return 0;
}
}
