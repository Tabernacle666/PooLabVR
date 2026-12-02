#include "GraphicsInternal.h"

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
        commands.Submit(direct);f.fenceValue=direct.Signal();f.queueFences={0,0,f.fenceValue};
        historyReady=false;dlss.historyReady=false;solarHistoryValid=false;
        ++frameNumber;active=nullptr;xr.submitted=true;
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
            Viewport(l,width,height);
        }
        l->OMSetRenderTargets(1,&target,FALSE,&ds);
        Bind(l,f,true);
        l->SetGraphicsRoot32BitConstants(1,4,params,0);
        l->SetGraphicsRoot32BitConstant(1,options.blendReflection?1u:0u,3);
        l->SetGraphicsRoot32BitConstant(1,options.dlssStatus,4);
        l->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        // The present stage always composites the native 3D frame.
        if(xr.input.organicTubeMode==2u){DrawOrganicSample(l,f,xr);return;}
        l->SetPipelineState(options.useDlss?dlssPresentPSO.Get():presentPSO.Get());
        l->DrawInstanced(3,1,0,0);
        if(xr.input.organicTubeMode==1u)DrawOrganicSample(l,f,xr);
    }
}
