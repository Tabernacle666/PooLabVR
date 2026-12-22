#include "GraphicsInternal.h"
#include <cmath>
#include <cstdio>

namespace OASIS {
    void DiagnosticLine(const char*) noexcept;
    bool RtxTimelineEnabled() noexcept;
    bool EmptyCostEnabled() noexcept;
    void RtxTimelineRecord(const char*) noexcept;
    void Graphics::SetCutDiagnostic(bool enabled){impl_->cutDiagnosticEnabled=enabled;}
    void Graphics::SetOpticalDiagnostic(bool enabled){impl_->opticalDiagnosticEnabled=enabled;}

    size_t Graphics::ReadCutDiagnostics(std::array<CutDiagnosticSample,6>& samples){
        if(!impl_->cutDiagnosticEnabled)return 0;
        const auto completed=impl_->direct.fence->GetCompletedValue();
        size_t count=0;
        for(auto& frame:impl_->frames){
            if(!frame.cutDiagnosticFence||frame.cutDiagnosticFence>completed)continue;
            constexpr size_t stride=Impl::CutDiagnosticStride/sizeof(uint32_t);
            const D3D12_RANGE range{0,2u*Impl::CutDiagnosticStride};
            void* mapped{};
            Hr(frame.cutDiagnosticReadback->Map(0,&range,&mapped),"map cut diagnostic");
            const auto* data=static_cast<const uint32_t*>(mapped);
            for(uint32_t kind=0;kind<2u;++kind){
                if((frame.cutDiagnosticMask&(1u<<kind))==0u)continue;
                const auto* words=data+kind*stride;
                if(frame.cutDiagnosticPoolCapacity==impl_->cutCachePoolCapacity&&
                   words[9]==Graphics::Impl::CutPoolFull)impl_->cutCacheNeedsGrowth=true;
                if(frame.cutDiagnosticScratchCapacity==impl_->cutCapacity&&
                   words[9]==Graphics::Impl::CutScratchFull)impl_->cutScratchNeedsGrowth=true;
                if(words[4]==0u)continue;
                // Snapshot layout: output control, cache work, published state.
                samples[count++]={frame.cutDiagnosticFrame,words[18],words[1],words[9],
                                  words[0],words[2],words[3],words[4],
                                  words[12],words[13],words[14],words[15],kind==1u};
            }
            const D3D12_RANGE noWrite{0,0};
            frame.cutDiagnosticReadback->Unmap(0,&noWrite);
            frame.cutDiagnosticFence=0;
        }
        std::sort(samples.begin(),samples.begin()+count,[](const auto& a,const auto& b){
            return a.frame!=b.frame?a.frame<b.frame:a.laser<b.laser;
        });
        return count;
    }

    size_t Graphics::ReadDepthDiagnostics(std::array<DepthDiagnosticSample,6>& samples){
        const auto completedCompute=impl_->compute.fence->GetCompletedValue();
        const auto completedDirect=impl_->direct.fence->GetCompletedValue();
        if(completedCompute==UINT64_MAX||completedDirect==UINT64_MAX)return 0;
        size_t count=0;
        for(auto& frame:impl_->frames){
            if(count==samples.size())break;
            if(!frame.depthSampleFence||frame.depthSampleFence>(frame.depthSampleDirect?completedDirect:completedCompute))continue;
            const D3D12_RANGE range{0,Impl::DepthStatWords*sizeof(uint32_t)},noWrite{0,0};
            void* mapped{};
            if(SUCCEEDED(frame.depthStatsReadback->Map(0,&range,&mapped))&&mapped){
                auto& sample=samples[count++];sample={};sample.frame=frame.depthSampleFrame;
                const auto* words=static_cast<const uint32_t*>(mapped);
                for(uint32_t counter=0;counter<sample.counts.size();++counter)
                    for(uint32_t stripe=0;stripe<64u;++stripe)
                        sample.counts[counter]+=words[counter*64u+stripe];
                frame.depthStatsReadback->Unmap(0,&noWrite);
            }
            frame.depthSampleFence=0;
        }
        return count;
    }

    size_t Graphics::ReadOpticalDiagnostics(std::array<OpticalDiagnosticSample,6>& samples){
        const auto completed=impl_->direct.fence->GetCompletedValue();
        size_t count=0;
        for(auto& frame:impl_->frames){
            if(count==samples.size())break;
            if(!frame.opticalSampleFence||frame.opticalSampleFence>completed)continue;
            const D3D12_RANGE range{0,Impl::OpticalStatWords*sizeof(uint32_t)},noWrite{0,0};
            void* mapped{};
            if(SUCCEEDED(frame.opticalStatsReadback->Map(0,&range,&mapped))){
                auto& sample=samples[count++];sample={};sample.frame=frame.opticalSampleFrame;
                const auto* words=static_cast<const uint32_t*>(mapped);
                for(uint32_t counter=0;counter<sample.counts.size();++counter)
                    for(uint32_t stripe=0;stripe<64u;++stripe)
                        sample.counts[counter]+=words[counter*64u+stripe];
                frame.opticalStatsReadback->Unmap(0,&noWrite);
            }
            frame.opticalSampleFence=0;
        }
        std::sort(samples.begin(),samples.begin()+count,[](const auto& a,const auto& b){return a.frame<b.frame;});
        return count;
    }

    void Graphics::Impl::CollectGpuTimings(){
        std::array<QueueState*,GraphQueueCount> queues{&copy,&compute,&direct};
        for(auto& sample:timerSamples){
            if(!sample.pending)continue;
            bool ready=true;
            for(uint32_t q=0;q<GraphQueueCount;++q)
                if(sample.counts[q]&&queues[q]->fence->GetCompletedValue()<sample.fences[q])ready=false;
            if(!ready)continue;
            bool valid=true;double gpuMs=0.;
            const bool diagnosticSample=dlssDiagnosticEnabled&&
                sample.diagnosticFrame>dlssDiagnostic.gpuFrame;
            std::array<float,GraphQueueCount> queueMs{},peakMs{};
            std::array<uint32_t,GraphQueueCount> peakBatch{};
            float dlssGpuMs=-1.f;
            SphereGpuTimings timings;
            // Reuse resolved batch timestamps for the live Tool too, even
            // when the optional per-pass diagnostic queries are disabled.
            bool calibrated=true;
            std::array<std::array<std::pair<double,double>,GpuBatchTimer::MaxBatches>,GraphQueueCount> intervals{};
            double firstGlobal=std::numeric_limits<double>::infinity(),lastGlobal=-firstGlobal,lastDirect=-firstGlobal;
            for(uint32_t q=0;q<GraphQueueCount;++q){
                if(!sample.counts[q])continue;
                auto& t=timerQueues[q];
                const SIZE_T begin=SIZE_T(sample.slot)*GpuBatchTimer::QueriesPerSlot*sizeof(UINT64);
                const uint32_t passMask=q==QI(GraphQueue::Direct)?sample.directPassMask:
                    q==QI(GraphQueue::Compute)?sample.computePassMask:0u;
                const uint32_t extra=GpuBatchTimer::DirectPassQueries(passMask);
                if(!t.calibrationValid)calibrated=false;
                const double qpcMs=t.calibrationValid?1000.0*QpcSeconds(int64_t(t.calibrationQpc)):0.0;
                const auto calibratedMs=[&](UINT64 tick){
                    return qpcMs+1000.0*(double(tick)-double(t.calibrationGpu))/double(t.frequency);
                };
                const D3D12_RANGE range{begin,begin+SIZE_T(sample.counts[q]*2u+extra)*sizeof(UINT64)};
                void* mapped=nullptr;
                if(FAILED(t.readback->Map(0,&range,&mapped))||!mapped){valid=false;continue;}
                const auto* ticks=static_cast<const UINT64*>(mapped)+sample.slot*GpuBatchTimer::QueriesPerSlot;
                UINT64 elapsed=0,peakTicks=0,firstTick=~UINT64(0),lastTick=0;
                for(uint32_t n=0;n<sample.counts[q];++n){
                    if(ticks[n*2u+1]<ticks[n*2u]){valid=false;break;}
                    const UINT64 duration=ticks[n*2u+1]-ticks[n*2u];
                    elapsed+=duration;
                    firstTick=std::min(firstTick,ticks[n*2u]);
                    lastTick=std::max(lastTick,ticks[n*2u+1]);
                    if(t.calibrationValid){
                        const auto beginMs=calibratedMs(ticks[n*2u]),endMs=calibratedMs(ticks[n*2u+1]);
                        intervals[q][n]={beginMs,endMs};
                        firstGlobal=std::min(firstGlobal,beginMs);
                        lastGlobal=std::max(lastGlobal,endMs);
                        if(q==QI(GraphQueue::Direct))lastDirect=std::max(lastDirect,endMs);
                    }
                    if(diagnosticSample){
                        if(duration>peakTicks){
                            peakTicks=duration;
                            peakBatch[q]=n;
                        }
                        if(q==QI(GraphQueue::Direct)&&n==sample.dlssBatch)
                            dlssGpuMs=float(1000.0*double(duration)/double(t.frequency));
                    }
                }
                if(extra){
                    const auto* pass=ticks+sample.counts[q]*2u;
                    for(uint32_t i=0,j=0;i<timings.directPassMs.size();++i){
                        if(!(passMask&(1u<<i)))continue;
                        if(pass[j+1]>=pass[j])timings.directPassMs[i]=
                            float(1000.0*double(pass[j+1]-pass[j])/double(t.frequency));
                        j+=2u;
                    }
                }
                D3D12_RANGE empty{0,0};t.readback->Unmap(0,&empty);
                const double elapsedMs=1000.0*double(elapsed)/double(t.frequency);
                if(valid&&lastTick>=firstTick&&t.frequency){
                    const float span=float(1000.0*double(lastTick-firstTick)/double(t.frequency));
                    if(q==QI(GraphQueue::Direct))timings.directSpanMs=span;
                    if(q==QI(GraphQueue::Compute))timings.computeSpanMs=span;
                }
                gpuMs=std::max(gpuMs,elapsedMs);
                queueMs[q]=float(elapsedMs);
                if(diagnosticSample||sample.directPassMask){
                    peakMs[q]=float(1000.0*double(peakTicks)/double(t.frequency));
                }
            }
            if(valid){
                // Use existing resolved timestamp pairs and queue calibration.
                // No added query, GPU wait, Map or submission.
                if(RtxTimelineEnabled()&&(sample.directPassMask!=0||EmptyCostEnabled())){
                    constexpr const char* queueNames[]={"copy","compute","direct"};
                    for(uint32_t q=0;q<GraphQueueCount;++q){
                        if(!timerQueues[q].calibrationValid||!timerQueues[q].frequency)continue;
                        for(uint32_t n=0;n<sample.counts[q];++n){
                            const auto& span=intervals[q][n];
                            if(!std::isfinite(span.first)||!std::isfinite(span.second)||span.second<span.first)continue;
                            char line[320];
                            std::snprintf(line,sizeof(line),"rtx_gpu_batch queue=%s frame=%llu xr=%llu batch=%u begin_qpc_ms=%.6f end_qpc_ms=%.6f name=%.63s",
                                queueNames[q],static_cast<unsigned long long>(sample.renderFrame),static_cast<unsigned long long>(sample.diagnosticFrame),
                                n,span.first,span.second,sample.batchNames[q][n].data());
                            RtxTimelineRecord(line);
                        }
                    }
                }
                if(calibrated&&std::isfinite(firstGlobal)&&std::isfinite(lastDirect)&&lastDirect>=firstGlobal){
                    timings.gpuFrameSpanMs=float(lastGlobal-firstGlobal);
                    timings.gpuImageSpanMs=float(lastDirect-firstGlobal);
                    const auto dq=QI(GraphQueue::Direct),cq=QI(GraphQueue::Compute);
                    double overlap=0.;
                    for(uint32_t d=0,c=0;d<sample.counts[dq]&&c<sample.counts[cq];){
                        const auto& a=intervals[dq][d];const auto& b=intervals[cq][c];
                        overlap+=std::max(0.0,std::min(a.second,b.second)-std::max(a.first,b.first));
                        if(a.second<=b.second)++d;else ++c;
                    }
                    timings.directComputeOverlapMs=float(overlap);
                }
                if(EmptyCostEnabled()){
                    char line[512];
                    std::snprintf(line,sizeof(line),
                        "empty_cost_gpu frame=%llu xr=%llu cpu_prepare_render_ms=%.6f direct_ms=%.6f compute_ms=%.6f copy_ms=%.6f frame_span_ms=%.6f present_pass_ms=%.6f direct_batches=%u compute_batches=%u copy_batches=%u calibrated=%u",
                        static_cast<unsigned long long>(sample.renderFrame),static_cast<unsigned long long>(sample.diagnosticFrame),
                        sample.cpuMs,sample.counts[QI(GraphQueue::Direct)]?queueMs[QI(GraphQueue::Direct)]:0.f,
                        sample.counts[QI(GraphQueue::Compute)]?queueMs[QI(GraphQueue::Compute)]:0.f,
                        sample.counts[QI(GraphQueue::Copy)]?queueMs[QI(GraphQueue::Copy)]:0.f,
                        timings.gpuFrameSpanMs,timings.PassMs(DirectGpuPass::Present),
                        sample.counts[QI(GraphQueue::Direct)],sample.counts[QI(GraphQueue::Compute)],sample.counts[QI(GraphQueue::Copy)],unsigned(calibrated));
                    RtxTimelineRecord(line);
                }
                if(diagnosticSample){
                    dlssDiagnostic.gpuFrame=sample.diagnosticFrame;
                    dlssDiagnostic.gpuScale=sample.dlssScale;
                    const auto graphicsQueue=QI(GraphQueue::Direct),computeQueue=QI(GraphQueue::Compute);
                    dlssDiagnostic.directMs=queueMs[graphicsQueue];
                    dlssDiagnostic.computeMs=queueMs[computeQueue];
                    dlssDiagnostic.directPeakMs=peakMs[graphicsQueue];
                    dlssDiagnostic.computePeakMs=peakMs[computeQueue];
                    dlssDiagnostic.directPeakBatch=sample.counts[graphicsQueue]?
                        sample.batchNames[graphicsQueue][peakBatch[graphicsQueue]]:std::array<char,64>{};
                    dlssDiagnostic.computePeakBatch=sample.counts[computeQueue]?
                        sample.batchNames[computeQueue][peakBatch[computeQueue]]:std::array<char,64>{};
                    dlssDiagnostic.dlssGpuMs=dlssGpuMs;
                    dlssDiagnostic.dlssCpuMs=sample.dlssCpuMs;
                }
                if(sample.basaltTiming){
                    char line[512];std::snprintf(line,sizeof(line),
                        "basalt_gpu_timing frame=%llu phase=%u cpu_ms=%.3f direct_ms=%.3f compute_ms=%.3f image_ms=%.3f cut_ms=%.3f snapshot_ms=%.3f dust_update_ms=%.3f dust_draw_ms=%.3f solar_ms=%.3f opaque_ms=%.3f tail_ms=%.3f depth_cut_ms=%.3f\r\n",
                        static_cast<unsigned long long>(sample.renderFrame),sample.basaltPhase,sample.cpuMs,
                        queueMs[QI(GraphQueue::Direct)],queueMs[QI(GraphQueue::Compute)],timings.gpuImageSpanMs,
                        timings.PassMs(DirectGpuPass::CutLocal),timings.PassMs(DirectGpuPass::CutSnapshot),
                        timings.PassMs(DirectGpuPass::DebrisUpdate),timings.PassMs(DirectGpuPass::DebrisDraw),
                        timings.PassMs(DirectGpuPass::SolarVisibility),timings.PassMs(DirectGpuPass::Opaque),
                        timings.PassMs(DirectGpuPass::OpaqueTail),timings.PassMs(DirectGpuPass::DepthCut));
                    DiagnosticLine(line);
                }
                if(sample.smokeTiming){
                    // Only the mask dispatch is isolated. Draw and present
                    // include the rest of the scene and must not be summed
                    // as the cost of smoke.
                    char line[512];
                    std::snprintf(line,sizeof(line),
                        "smoke_perf frame=%llu distance_m=%.2f cpu_index_ms=%.3f bytes=%u "
                        "reprojected=%u reused=%u direct_shift=%u jobs=%u solar_jobs=%u "
                        "gpu_masks_ms=%.4f whole_opaque_ms=%.3f whole_resident_ms=%.3f "
                        "whole_tail_ms=%.3f whole_present_ms=%.3f whole_direct_ms=%.3f\r\n",
                        static_cast<unsigned long long>(sample.renderFrame),sample.smokeDistance,
                        sample.smokeIndexMs,sample.smokeBytes,sample.smokeBuilt,sample.smokeReused,
                        sample.smokeCellShift,sample.smokeJobs,sample.smokeSolarJobs,
                        sample.smokeJobs?timings.PassMs(DirectGpuPass::SmokeVisibility):0.f,
                        timings.PassMs(DirectGpuPass::Opaque),timings.PassMs(DirectGpuPass::OpaqueResident),
                        timings.PassMs(DirectGpuPass::OpaqueTail),timings.PassMs(DirectGpuPass::Present),
                        queueMs[QI(GraphQueue::Direct)]);
                    DiagnosticLine(line);
                }
                if(sample.directPassMask&&sphereGpuTimingCount<sphereGpuTimings.size()){
                    timings.frame=sample.diagnosticFrame;
                    timings.directMs=queueMs[QI(GraphQueue::Direct)];
                    timings.computeMs=queueMs[QI(GraphQueue::Compute)];
                    sphereGpuTimings[sphereGpuTimingCount++]=timings;
                }
                if(sample.renderFrame>orbitGpuMetrics.frame){
                    const auto dq=QI(GraphQueue::Direct),cq=QI(GraphQueue::Compute);
                    orbitGpuMetrics={sample.renderFrame,float(gpuMs),
                        sample.counts[dq]?queueMs[dq]:-1.f,sample.counts[cq]?queueMs[cq]:-1.f,
                        timings.gpuFrameSpanMs};
                }
                const float ms=std::max(sample.cpuMs,float(gpuMs));
                auto& cost=frameCosts[size_t(sample.path)];
                if(sample.renderFrame>cost.frame&&ms>0&&std::isfinite(ms)){
                    cost.ms=cost.ms>0.f?cost.ms*.8f+ms*.2f:ms;
                    cost.frame=sample.renderFrame;
                }
            }
            sample.pending=false;
        }
    }

}
