#include "GraphicsInternal.h"
#include "LeanStatus.h"
#include "World50Snake.h"
#include "HydroReach.h"
#include <cwchar>

namespace OASIS {
    void DiagnosticLine(const char*) noexcept;
    void Graphics::Impl::PrepareOrganicConstants(Constants& c,const FrameInput& input){
        if(!input.organicTubeMode)return;
        const auto p=input.organicPortalCenter;
        c.organicPortal={p.x,p.y,p.z,float(input.organicTubeMode)};
        c.organicParams={input.organicTubeTime,1.555f,.055f,input.organicPortalYaw};
        c.organicPortalToTube=input.organicPortalToTube;
        c.organicOptics={atmosphere.organicCrystals,atmosphere.organicFog,0.f,0.f};
        // Same liquid equations and default optical signature. Integrate the
        // idle phase so a live speed change never jumps the membrane pattern.
        const float time=input.organicTubeTime;
        if(!organicFilmClockValid||time<organicFilmLastTime){
            organicFilmPhase=double(time)*atmosphere.organicFilmPattern;
            organicFilmClockValid=true;
        }else organicFilmPhase+=double(time-organicFilmLastTime)*atmosphere.organicFilmPattern;
        organicFilmLastTime=time;
        c.organicFilmAnimation={float(organicFilmPhase),0.f,atmosphere.organicRippleDuration,atmosphere.organicRippleStrength};
        c.organicFilmOptics={atmosphere.organicFilmOpacity,atmosphere.organicFilmRefraction,0.f,0.f};
        c.organicFilmTint={atmosphere.organicFilmTintR,atmosphere.organicFilmTintG,atmosphere.organicFilmTintB,1.f};
    }
    void Graphics::Impl::CollectOrganicSample(Frame& f){
        const auto slot=size_t(&f-frames.data());if(!organicSampleMode[slot])return;
        const D3D12_RANGE range{slot*24,slot*24+24};void* data=nullptr;
        Hr(organicReadback->Map(0,&range,&data),"organic timing readback");
        const auto values=static_cast<const UINT64*>(data)+slot*3;
        char line[220];std::snprintf(line,sizeof(line),"organic_gpu frame=%llu mode=%s pixels=%llu ms=%.3f\r\n",
            static_cast<unsigned long long>(organicSampleFrame[slot]),
            organicSampleMode[slot]==2?"tube":values[2]?"aperture_visible":"aperture_masked",
            static_cast<unsigned long long>(values[2]),1000.*double(values[1]-values[0])/double(organicFrequency));
        DiagnosticLine(line);
        const D3D12_RANGE written{0,0};organicReadback->Unmap(0,&written);organicSampleMode[slot]=0;
    }
    void Graphics::Impl::DrawOrganicSample(ID3D12GraphicsCommandList7* l,Frame& f,const XRFrame& xr){
        const auto mode=xr.input.organicTubeMode;const auto slot=UINT(&f-frames.data());
        l->SetPipelineState(mode==2?organicInsidePSO.Get():organicPortalPSO.Get());
        const auto now=QpcCounter();
        const bool sample=!organicSampleMode[slot]&&(!organicLastSample||now-organicLastSample>=QpcFrequency());
        if(sample){
            organicLastSample=now;
            l->EndQuery(organicTimestamps.Get(),D3D12_QUERY_TYPE_TIMESTAMP,slot*2);
            l->BeginQuery(organicVisibility.Get(),D3D12_QUERY_TYPE_OCCLUSION,slot);
        }
        l->DrawInstanced(3,1,0,0);
        if(sample){
            l->EndQuery(organicVisibility.Get(),D3D12_QUERY_TYPE_OCCLUSION,slot);
            l->EndQuery(organicTimestamps.Get(),D3D12_QUERY_TYPE_TIMESTAMP,slot*2+1);
            l->ResolveQueryData(organicTimestamps.Get(),D3D12_QUERY_TYPE_TIMESTAMP,slot*2,2,organicReadback.Get(),slot*24);
            l->ResolveQueryData(organicVisibility.Get(),D3D12_QUERY_TYPE_OCCLUSION,slot,1,organicReadback.Get(),slot*24+16);
            organicSampleFrame[slot]=xr.input.frameId;organicSampleMode[slot]=mode;
        }
    }
    void Graphics::Impl::RenderOrganicTube(XRFrame& xr){
        if(!xr.ready||!xr.tracked)return;
        auto& f=*active;auto& c=*f.constants;
        for(uint32_t i=0;i<xr.viewCount;++i){
            c.vp[i]=xr.vp[i];c.inverseVP[i]=xr.inverseVP[i];
            const auto p=xr.eyes[i];c.eye[i]={p.x,p.y,p.z,1};
        }
        const auto now=QpcCounter();
        if(!hudStart)hudStart=now;
        else if(++hudFrames&&now-hudStart>=QpcFrequency()){
            hudFps=float(double(hudFrames)*double(QpcFrequency())/double(now-hudStart));
            hudFrames=0;hudStart=now;
        }
        c.hud={hudFps,-1.f,-1000.f,developerMode?1.f:0.f};
        const auto viewModels=PrepareVrViewModels(f,xr);
        auto& commands=organicCommands[size_t(&f-frames.data())];commands.Reset();
        auto* l=commands.list.Get();uint32_t params[4]{};
        DrawPresentComposite(l,f,xr,params,{});
        if(viewModels)DrawVrViewModels(l,viewModels);
        RecordCapture(l,xrColorTargets[xr.color].Get());
        if(spectator.mode)RecordSpectator(l,xrColorTargets[xr.color].Get(),xr,viewModels);
        commands.Submit(direct);f.fenceValue=direct.Signal();f.queueFences={0,0,f.fenceValue};
        historyReady=false;dlss.historyReady=false;solarHistoryValid=false;
        ++frameNumber;active=nullptr;xr.submitted=true;
    }
    // Prepare outside the recording callbacks, as for the other frame-slot SRVs.
    // One immutable allocation may be referenced by several in-flight frames.
    void Graphics::Impl::PrepareReliefCables(Frame& f,const XRFrame& xr){
        const auto* net=Lean::state.cables.load();
        const auto* entry=Lean::state.reach.load();
        const auto* reach=entry?entry->hydro:nullptr;
        if(!reach&&f.reach){
            if(f.hydroSRV.Valid())ReleaseDescriptor(f.hydroSRV);
            f.hydroUpload.Reset();f.reach=nullptr;
        }
        if(reach&&(f.reach!=reach||f.measured!=entry->observed)){
            f.hydroUpload.Reset();
            for(const auto& other:frames)if(other.reach==reach&&other.measured==entry->observed&&other.hydroUpload){
                f.hydroUpload=other.hydroUpload;break;
            }
            const auto& vertices=reach->projected[entry->observed];
            const auto count=uint32_t(vertices.size()+reach->faces.size());
            const auto stride=uint32_t(sizeof(HydroReach::Vertex));
            if(!f.hydroUpload){
                const size_t bytes=size_t(count)*stride;
                f.hydroUpload=Host(bytes,D3D12_HEAP_TYPE_UPLOAD);
                void* data{};const D3D12_RANGE empty{0,0};
                Hr(f.hydroUpload->Map(0,&empty,&data),"hydrography");
                std::memcpy(data,vertices.data(),vertices.size()*stride);
                auto* index=static_cast<uint32_t*>(data)+4*vertices.size();
                for(const auto& face:reach->faces){
                    *index++=face.a;*index++=face.b;*index++=face.c;*index++=0;
                }
                const D3D12_RANGE written{0,bytes};f.hydroUpload->Unmap(0,&written);
            }
            f.hydroSRV=Srv(f.hydroUpload.Get(),count,stride,f.hydroSRV);
            f.reach=reach;f.measured=entry->observed;
        }
        f.cableRanges.clear();
        auto releaseDetail=[&]{
            if(f.snakeSRV.Valid())ReleaseDescriptor(f.snakeSRV);
            f.snakeUpload.Reset();f.snakeDetail.reset();
        };
        if(f.cableOwner!=net)releaseDetail();
        if(!net||net->segments.empty()){
            if(f.cableSRV.Valid())ReleaseDescriptor(f.cableSRV);
            f.cableOwner=net;f.cableUpload.Reset();
            if(!reach)return;
        }
        if(!reach&&f.cableOwner!=net){
            f.cableUpload.Reset();
            for(const auto& other:frames)if(other.cableOwner==net){
                f.cableUpload=other.cableUpload;break;
            }
            if(!f.cableUpload){
                const size_t bytes=net->segments.size()*sizeof(ReliefCables::Segment);
                f.cableUpload=Host(bytes,D3D12_HEAP_TYPE_UPLOAD);
                void* data{};const D3D12_RANGE empty{0,0};
                Hr(f.cableUpload->Map(0,&empty,&data),"relief network");
                std::memcpy(data,net->segments.data(),bytes);
                const D3D12_RANGE written{0,bytes};f.cableUpload->Unmap(0,&written);
            }
            f.cableSRV=Srv(f.cableUpload.Get(),uint32_t(net->segments.size()),sizeof(ReliefCables::Segment),f.cableSRV);
            f.cableOwner=net;
        }
        struct alignas(256) Views {
            XMFLOAT4X4 vp[MaxViews];
            XMFLOAT4 eye[MaxViews],screen[MaxViews];
        } v{};
        static_assert(MaxViews==4);
        const float zn=xr.input.SceneNearZ(),zf=xr.input.SceneFarZ();
        Snake::View request{};
        request.count=xr.viewCount;
        WorldPoint eyes[MaxViews]{};
        double distances[MaxViews]{};
        const double r2=reach?0.:net->floorRadius*net->floorRadius;
        for(uint32_t i=0;i<xr.viewCount;++i){
            const auto p=xr.eyes[i];
            const auto e=(xr.worldEyesValid?xr.worldEyes[i]:WorldPoint{p.x,p.y,p.z})-Planet{}.center;
            eyes[i]=e;distances[i]=e.Length();
            auto vp=XMLoadFloat4x4(&xr.vp[i]);
            vp.r[3]=XMVectorSet(0,0,zn*zf/(zf-zn),0);
            XMStoreFloat4x4(&v.vp[i],vp);
            if(reach){
                const auto delta=RelativeTo(e,reach->origin);
                v.eye[i]={delta.x,delta.y,delta.z,0.f};
                const auto u=reach->up;
                v.screen[i]={float(u.x),float(u.y),float(u.z),0.f};
                continue;
            }
            v.eye[i]={float(e.x),float(e.y),float(e.z),float(std::sqrt(std::max(0.,EarthGeo::Dot(e,e)-r2)))};
            const auto rect=xr.presentRects[i].extent;
            const bool cropped=!outputSurface.desktop&&rect.width>0;
            v.screen[i]={.5f*(cropped?float(rect.width):float(width)),.5f*(cropped?float(rect.height):float(height)),
                         zn,float(net->floorRadius)};
            if(net->snake){
                const auto& m=v.vp[i];
                const WorldPoint x{m._11,m._21,m._31},y{m._12,m._22,m._32},w{m._14,m._24,m._34};
                auto unit=[](WorldPoint n){const auto r=n.Length();return r>0.?n*(1./r):WorldPoint{};};
                auto& eye=request.eyes[i];
                eye.position=e;eye.forward=unit(w);
                eye.planes={unit(w+x),unit(w-x),unit(w+y),unit(w-y)};
                eye.pixelsPerRadian=std::max(x.Length()*v.screen[i].x,y.Length()*v.screen[i].y);
                eye.error=atmosphere.mg2PixelError;
            }
        }
        if(!reach&&net->snake){
            auto detail=net->snake->Request(request);
            if(detail!=f.snakeDetail){
                releaseDetail();
                if(detail&&!detail->segments.empty()){
                    for(const auto& other:frames)if(other.snakeDetail==detail){
                        f.snakeUpload=other.snakeUpload;break;
                    }
                    if(!f.snakeUpload){
                        const auto bytes=detail->segments.size()*sizeof(ReliefCables::Segment);
                        f.snakeUpload=Host(bytes,D3D12_HEAP_TYPE_UPLOAD);
                        void* data{};const D3D12_RANGE empty{0,0};
                        Hr(f.snakeUpload->Map(0,&empty,&data),"World50Snake detail");
                        std::memcpy(data,detail->segments.data(),bytes);
                        const D3D12_RANGE written{0,bytes};f.snakeUpload->Unmap(0,&written);
                    }
                    f.snakeSRV=Srv(f.snakeUpload.Get(),uint32_t(detail->segments.size()),sizeof(ReliefCables::Segment));
                }
                f.snakeDetail=std::move(detail);
            }
        }
        const auto offset=Reserve(f,sizeof(v),256);
        std::memcpy(f.uploadGeneration->mapped+offset,&v,sizeof(v));
        f.cableViews=f.uploadGeneration->resource->GetGPUVirtualAddress()+offset;
        if(reach)return;
        // A whole degree outside both eyes' horizons can be skipped together.
        // Merge adjacent spans. The shader handles individual horizon crossings.
        for(const auto& bin:net->packets){
            bool visible=false;
            for(uint32_t i=0;i<xr.viewCount&&!visible;++i)
                visible=EarthGeo::Dot(eyes[i],bin.center)+bin.radius*distances[i]+
                        v.eye[i].w*bin.tangent>=r2;
            if(!visible)continue;
            auto& ranges=f.cableRanges;
            if(!ranges.empty()&&ranges.back().first+ranges.back().second==bin.first)
                ranges.back().second+=bin.count;
            else ranges.emplace_back(bin.first,bin.count);
        }
    }
    void Graphics::Impl::DrawPresentComposite(ID3D12GraphicsCommandList7* l,Frame& f,const XRFrame& xr,
                                              const uint32_t (&params)[4],const PresentComposite& options){
        const auto target=Rtv(xrRTV[xr.color]),ds=Dsv(xrDSV[xr.depth]);
        if(!outputSurface.desktop&&xr.presentRects[0].extent.width>0){
            // The scene buffers stay cropped. Only the acquired swapchain
            // receives a full-surface constant clear and per-eye viewports.
            const float black[]{0.f,0.f,0.f,1.f};
            l->ClearRenderTargetView(target,black,0,nullptr);
            l->ClearDepthStencilView(ds,D3D12_CLEAR_FLAG_DEPTH,0.f,0,0,nullptr);
            std::array<D3D12_VIEWPORT,MaxViews> viewports{};
            std::array<D3D12_RECT,MaxViews> scissors{};
            for(uint32_t i=0;i<viewCount;++i){
                const auto& r=xr.presentRects[i];
                viewports[i]={float(r.offset.x),float(r.offset.y),float(r.extent.width),float(r.extent.height),0.f,1.f};
                scissors[i]={r.offset.x,r.offset.y,r.offset.x+r.extent.width,r.offset.y+r.extent.height};
            }
            l->RSSetViewports(viewCount,viewports.data());
            l->RSSetScissorRects(viewCount,scissors.data());
        }else{
            // Present PSOs map view i to viewport i and array slice i.
            // Full FOV still requires both viewport indices to be valid.
            std::array<D3D12_VIEWPORT,MaxViews> viewports{};
            std::array<D3D12_RECT,MaxViews> scissors{};
            for(uint32_t i=0;i<viewCount;++i){
                viewports[i]={0.f,0.f,float(width),float(height),0.f,1.f};
                scissors[i]={0,0,LONG(width),LONG(height)};
            }
            l->RSSetViewports(viewCount,viewports.data());
            l->RSSetScissorRects(viewCount,scissors.data());
        }
        l->OMSetRenderTargets(1,&target,FALSE,&ds);
        Bind(l,f,true);
        l->SetGraphicsRoot32BitConstants(1,4,params,0);
        l->SetGraphicsRoot32BitConstant(1,options.blendReflection?1u:0u,3);
        l->SetGraphicsRoot32BitConstant(1,options.dlssStatus,4);
        l->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        if((f.reach||f.cableOwner)&&xr.input.organicTubeMode!=2u){
            if(outputSurface.desktop||xr.presentRects[0].extent.width<=0){
                const float black[]{0.f,0.f,0.f,1.f};
                l->ClearRenderTargetView(target,black,0,nullptr);
                l->ClearDepthStencilView(ds,D3D12_CLEAR_FLAG_DEPTH,0.f,0,0,nullptr);
            }
            if(f.reach){
                l->SetPipelineState(hydroPSO.Get());
                l->SetGraphicsRootConstantBufferView(0,f.cableViews);
                const uint32_t args[]={Physical(f.hydroSRV),uint32_t(f.reach->nodes.size()),f.reach->water};
                l->SetGraphicsRoot32BitConstants(1,3,args,0);
                l->DrawInstanced(3,uint32_t(f.reach->faces.size()),0,0);
                return;
            }
            if(f.cableRanges.empty()&&!f.snakeSRV.Valid())return;
            l->SetPipelineState(cablePSO.Get());
            l->SetGraphicsRootConstantBufferView(0,f.cableViews);
            l->SetGraphicsRoot32BitConstant(1,Physical(f.cableSRV),0);
            l->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
            for(auto [first,count]:f.cableRanges){
                l->SetGraphicsRoot32BitConstant(1,first,1);
                l->DrawInstanced(4,count,0,0);
            }
            if(f.snakeSRV.Valid()){
                l->SetGraphicsRoot32BitConstant(1,Physical(f.snakeSRV),0);
                l->SetGraphicsRoot32BitConstant(1,0,1);
                l->DrawInstanced(4,uint32_t(f.snakeDetail->segments.size()),0,0);
            }
            l->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
            return;
        }
        if(xr.input.organicTubeMode==2u){DrawOrganicSample(l,f,xr);return;}
        l->SetPipelineState(options.useDlss?dlssPresentPSO.Get():presentPSO.Get());
        l->DrawInstanced(3,1,0,0);
        if(xr.input.organicTubeMode==1u)DrawOrganicSample(l,f,xr);
    }

    // SPECTATOR-01. The desktop backing canvas is fixed, and DXGI_SCALING_NONE
    // crops it to the current mode's window; HOME never resizes GPU resources.
    bool Graphics::Impl::SetSpectator(HWND window,unsigned mode){
        auto& s=spectator;
        if(outputSurface.desktop||!outputConfigured||mode>2u)return mode==0u;
        if(mode==s.mode)return true;
        if(!mode){
            s.mode=0;s.recorded=false;PostMessageW(window,WM_APP+2,0,0);return true;
        }
        try{
            if(!s.swapchain){
                if(xrColorTargets.empty()||!width||!height)Fail("Spectator source");
                const auto source=xrColorTargets.front()->GetDesc();
                if(source.SampleDesc.Count!=1||source.Width>UINT_MAX)Fail("Spectator format");
                s.eyeWidth=640u;
                s.eyeHeight=std::max(1u,uint32_t(std::lround(640.0*height/width)));
                // 5.68 x 2.90 authored units, each .034 m (PhosphorOrbitModel).
                // Windows DPI is an estimate; optional physical-PPI calibration.
                double ppi=double(GetDpiForWindow(window));
                if(ppi<=0.)ppi=96.;
                wchar_t calibration[32]{};
                const DWORD count=GetEnvironmentVariableW(L"OASIS_SPECTATOR_PPI",calibration,32);
                if(count&&count<32){const double v=std::wcstod(calibration,nullptr);if(v>=50.&&v<=300.)ppi=v;}
                s.toolWidth=uint32_t(std::lround(5.68*.034/0.0254*ppi));
                s.toolHeight=uint32_t(std::lround(2.90*.034/0.0254*ppi));
                const auto heap=Heap(D3D12_HEAP_TYPE_DEFAULT);
                const auto eyeDesc=Texture(UINT(source.Width),source.Height,colorFormat);
                Hr(device->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&eyeDesc,
                    D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,nullptr,IID_PPV_ARGS(&s.eye)),"Spectator eye copy");
                s.eyeSrv=TextureSrv(s.eye.Get(),colorFormat);
                const auto vs=Shader(L"SpectatorVertex");
                auto pipeline=[&](const wchar_t* shader,const wchar_t* name){
                    const auto ps=Shader(shader);
                    PresentPipeline p{};
                    p.root.data=root.Get();p.vs.data={vs.data(),vs.size()};p.ps.data={ps.data(),ps.size()};
                    p.mask.data=UINT_MAX;
                    p.raster.data.FillMode=D3D12_FILL_MODE_SOLID;p.raster.data.CullMode=D3D12_CULL_MODE_NONE;
                    p.raster.data.DepthClipEnable=TRUE;
                    p.depth.data.DepthEnable=FALSE;p.depth.data.DepthWriteMask=D3D12_DEPTH_WRITE_MASK_ZERO;
                    p.depth.data.DepthFunc=D3D12_COMPARISON_FUNC_ALWAYS;
                    p.topology.data=D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
                    p.formats.data.NumRenderTargets=1;p.formats.data.RTFormats[0]=DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
                    p.samples.data={1,0};
                    auto& b=p.blend.data.RenderTarget[0];
                    b.SrcBlend=D3D12_BLEND_ONE;b.DestBlend=D3D12_BLEND_ZERO;b.BlendOp=D3D12_BLEND_OP_ADD;
                    b.SrcBlendAlpha=D3D12_BLEND_ONE;b.DestBlendAlpha=D3D12_BLEND_ZERO;b.BlendOpAlpha=D3D12_BLEND_OP_ADD;
                    b.LogicOp=D3D12_LOGIC_OP_NOOP;b.RenderTargetWriteMask=D3D12_COLOR_WRITE_ENABLE_ALL;
                    const D3D12_PIPELINE_STATE_STREAM_DESC stream{sizeof(p),&p};
                    return Pipeline(name,stream,Hash(ps,Hash(vs)));
                };
                s.eyePSO=pipeline(L"SpectatorEyePixel",L"spectator_eye");
                s.toolPSO=pipeline(L"SpectatorToolPixel",L"spectator_tool");
                ComPtr<IDXGIFactory4> factory;Hr(CreateDXGIFactory2(0,IID_PPV_ARGS(&factory)),"Spectator DXGI");
                DXGI_SWAP_CHAIN_DESC1 desc{};
                desc.Width=s.eyeWidth+s.toolWidth;desc.Height=std::max(s.eyeHeight,s.toolHeight);
                desc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;desc.SampleDesc.Count=1;
                desc.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;desc.BufferCount=UINT(s.buffers.size());
                desc.Scaling=DXGI_SCALING_NONE;desc.SwapEffect=DXGI_SWAP_EFFECT_FLIP_DISCARD;
                desc.AlphaMode=DXGI_ALPHA_MODE_IGNORE;
                ComPtr<IDXGISwapChain1> created;
                Hr(factory->CreateSwapChainForHwnd(direct.queue.Get(),window,&desc,nullptr,nullptr,&created),"Spectator swapchain");
                Hr(created.As(&s.swapchain),"Spectator swapchain interface");
                factory->MakeWindowAssociation(window,DXGI_MWA_NO_ALT_ENTER);
                D3D12_DESCRIPTOR_HEAP_DESC hd{};hd.Type=D3D12_DESCRIPTOR_HEAP_TYPE_RTV;hd.NumDescriptors=desc.BufferCount;
                Hr(device->CreateDescriptorHeap(&hd,IID_PPV_ARGS(&s.rtvHeap)),"Spectator RTV heap");
                auto rtv=s.rtvHeap->GetCPUDescriptorHandleForHeapStart();
                const UINT stride=device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
                D3D12_RENDER_TARGET_VIEW_DESC rd{};rd.Format=DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
                rd.ViewDimension=D3D12_RTV_DIMENSION_TEXTURE2D;
                for(UINT n=0;n<desc.BufferCount;++n){
                    Hr(s.swapchain->GetBuffer(n,IID_PPV_ARGS(&s.buffers[n])),"Spectator backbuffer");
                    device->CreateRenderTargetView(s.buffers[n].Get(),&rd,rtv);rtv.ptr+=stride;
                }
                s.window=window;
            }
            s.mode=mode;s.nextFrame=0;
            const UINT w=s.eyeWidth+(mode==2u?s.toolWidth:0u);
            const UINT h=mode==2u?std::max(s.eyeHeight,s.toolHeight):s.eyeHeight;
            PostMessageW(window,WM_APP+2,mode,MAKELPARAM(w,h));
            DiagnosticLine(mode==2u?"spectator=with_tool\r\n":"spectator=eye\r\n");
            return true;
        }catch(...){
            // Creation is optional; do not abort the VR session.
            ResetSpectator();PostMessageW(window,WM_APP+2,0,0);
            DiagnosticLine("spectator=initialization_failed\r\n");return false;
        }
    }

    void Graphics::Impl::ResetSpectator(){
        if(spectator.eyeSrv.Valid())ReleaseDescriptor(spectator.eyeSrv);
        spectator={};
    }

    void Graphics::Impl::RecordSpectator(ID3D12GraphicsCommandList7* l,ID3D12Resource* target,
                                          const XRFrame& xr,const VrViewModelDraws& models){
        auto& s=spectator;
        if(!s.mode||!s.swapchain||!target||s.recorded||xr.captureOnly||
           GetTickCount64()<s.nextFrame||direct.fence->GetCompletedValue()<s.fence||
           !IsWindowVisible(s.window)||IsIconic(s.window))return;
        const auto sd=target->GetDesc(),ed=s.eye->GetDesc();
        if(sd.Width!=ed.Width||sd.Height!=ed.Height||sd.SampleDesc.Count!=1)return;
        const auto rect=xr.presentRects[0];
        const UINT x=rect.extent.width>0?UINT(rect.offset.x):0u;
        const UINT y=rect.extent.height>0?UINT(rect.offset.y):0u;
        const UINT w=rect.extent.width>0?UINT(rect.extent.width):UINT(sd.Width);
        const UINT h=rect.extent.height>0?UINT(rect.extent.height):sd.Height;
        if(!w||!h||uint64_t(x)+w>sd.Width||uint64_t(y)+h>sd.Height)return;
        const auto index=s.swapchain->GetCurrentBackBufferIndex();
        auto* back=s.buffers[index].Get();
        auto rtv=s.rtvHeap->GetCPUDescriptorHandleForHeapStart();
        rtv.ptr+=SIZE_T(index)*device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
        auto barrier=[&](ID3D12Resource* resource,D3D12_BARRIER_SYNC before,D3D12_BARRIER_SYNC after,
                         D3D12_BARRIER_ACCESS accessBefore,D3D12_BARRIER_ACCESS accessAfter,
                         D3D12_BARRIER_LAYOUT layoutBefore,D3D12_BARRIER_LAYOUT layoutAfter){
            D3D12_TEXTURE_BARRIER b{};b.pResource=resource;b.SyncBefore=before;b.SyncAfter=after;
            b.AccessBefore=accessBefore;b.AccessAfter=accessAfter;
            b.LayoutBefore=layoutBefore;b.LayoutAfter=layoutAfter;
            D3D12_BARRIER_GROUP g{};g.Type=D3D12_BARRIER_TYPE_TEXTURE;g.NumBarriers=1;g.pTextureBarriers=&b;l->Barrier(1,&g);
        };
        const bool simultaneous=(sd.Flags&D3D12_RESOURCE_FLAG_ALLOW_SIMULTANEOUS_ACCESS)!=0;
        const auto rt=simultaneous?D3D12_BARRIER_LAYOUT_COMMON:D3D12_BARRIER_LAYOUT_RENDER_TARGET;
        const auto copySrc=simultaneous?D3D12_BARRIER_LAYOUT_COMMON:D3D12_BARRIER_LAYOUT_COPY_SOURCE;
        barrier(target,D3D12_BARRIER_SYNC_RENDER_TARGET,D3D12_BARRIER_SYNC_COPY,
                D3D12_BARRIER_ACCESS_RENDER_TARGET,D3D12_BARRIER_ACCESS_COPY_SOURCE,rt,copySrc);
        barrier(s.eye.Get(),D3D12_BARRIER_SYNC_PIXEL_SHADING,D3D12_BARRIER_SYNC_COPY,
                D3D12_BARRIER_ACCESS_SHADER_RESOURCE,D3D12_BARRIER_ACCESS_COPY_DEST,
                D3D12_BARRIER_LAYOUT_SHADER_RESOURCE,D3D12_BARRIER_LAYOUT_COPY_DEST);
        D3D12_TEXTURE_COPY_LOCATION src{};src.pResource=target;src.Type=D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
        D3D12_TEXTURE_COPY_LOCATION dst{};dst.pResource=s.eye.Get();dst.Type=D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
        const D3D12_BOX box{x,y,0,x+w,y+h,1};
        l->CopyTextureRegion(&dst,x,y,0,&src,&box); // subresource zero = left eye
        barrier(target,D3D12_BARRIER_SYNC_COPY,D3D12_BARRIER_SYNC_RENDER_TARGET,
                D3D12_BARRIER_ACCESS_COPY_SOURCE,D3D12_BARRIER_ACCESS_RENDER_TARGET,copySrc,rt);
        barrier(s.eye.Get(),D3D12_BARRIER_SYNC_COPY,D3D12_BARRIER_SYNC_PIXEL_SHADING,
                D3D12_BARRIER_ACCESS_COPY_DEST,D3D12_BARRIER_ACCESS_SHADER_RESOURCE,
                D3D12_BARRIER_LAYOUT_COPY_DEST,D3D12_BARRIER_LAYOUT_SHADER_RESOURCE);
        barrier(back,D3D12_BARRIER_SYNC_NONE,D3D12_BARRIER_SYNC_RENDER_TARGET,
                D3D12_BARRIER_ACCESS_NO_ACCESS,D3D12_BARRIER_ACCESS_RENDER_TARGET,
                D3D12_BARRIER_LAYOUT_PRESENT,D3D12_BARRIER_LAYOUT_RENDER_TARGET);
        const float black[]{0,0,0,1};l->ClearRenderTargetView(rtv,black,0,nullptr);
        l->OMSetRenderTargets(1,&rtv,FALSE,nullptr);
        auto viewport=[&](UINT left,UINT top,UINT vw,UINT vh){
            const D3D12_VIEWPORT v{float(left),float(top),float(vw),float(vh),0,1};
            const D3D12_RECT sc{LONG(left),LONG(top),LONG(left+vw),LONG(top+vh)};
            l->RSSetViewports(1,&v);l->RSSetScissorRects(1,&sc);
        };
        l->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        viewport(0,0,s.eyeWidth,s.eyeHeight);
        const uint32_t args[]{Physical(s.eyeSrv),x,y,w,h};
        l->SetGraphicsRoot32BitConstants(1,5,args,0);
        l->SetPipelineState(s.eyePSO.Get());l->DrawInstanced(3,1,0,0);
        if(s.mode==2u&&models.spectatorOrbit&&phosphorOrbit.plateSrv.Valid()){
            viewport(s.eyeWidth,0,s.toolWidth,s.toolHeight);
            l->SetGraphicsRootConstantBufferView(0,models.spectatorOrbit);
            l->SetGraphicsRoot32BitConstant(1,Physical(phosphorOrbit.plateSrv),2);
            l->SetPipelineState(s.toolPSO.Get());l->DrawInstanced(3,1,0,0);
        }
        barrier(back,D3D12_BARRIER_SYNC_RENDER_TARGET,D3D12_BARRIER_SYNC_NONE,
                D3D12_BARRIER_ACCESS_RENDER_TARGET,D3D12_BARRIER_ACCESS_NO_ACCESS,
                D3D12_BARRIER_LAYOUT_RENDER_TARGET,D3D12_BARRIER_LAYOUT_PRESENT);
        s.recorded=true;s.nextFrame=GetTickCount64()+50u;
    }

    void Graphics::Impl::PresentSpectator(bool submitted){
        auto& s=spectator;
        if(!s.recorded)return;
        s.recorded=false;
        if(!submitted)return;
        s.fence=direct.serial;
        if(!s.mode||!s.swapchain)return;
        const HRESULT hr=s.swapchain->Present(0,DXGI_PRESENT_DO_NOT_WAIT);
        if(FAILED(hr)&&hr!=DXGI_ERROR_WAS_STILL_DRAWING){
            s.mode=0;PostMessageW(s.window,WM_APP+2,0,0);
            DiagnosticLine("spectator=present_failed\r\n");
        }
    }

}
