# OASIS — Nsight hardware metrics baseline

Run nsight.bat on the normal desktop. OASIS launches exactly as in the regular benchmark, not under nsys. Only the independent sentinel is elevated and targeted by Nsight. No changes to engine, shaders, assets, drivers, TDR, Meta or benchmark. No automatic push.

## Why this change

Nice-run restored binary SHA256 45AA1686CDF58267C7EBEE87E8AD96BC9AB4C319B18E4F7727E088F6649368A2 ran successfully without Nsight. Session 20261128-182544-327-lod-8412 had the same executable, 119.175 s application lifetime, 119.869 s WDDM capture, zero lost events, but DEVICE_HUNG and Meta RuntimeIPCServiceClient_64.dll fail-fast. No LOD segment completed. WDDM trace is not qualified on this workload; causality is not proven. Do not repair MG2 to accommodate instrumentation.

The new capture disables API, WDDM, CPU sampling and CPU context-switch tracing. GPU metrics are sampled using the hardware counters documented by NVIDIA for Windows and Blackwell. Select the supported RTX 5060 Ti from the installed CLI's own device list; prefer gb20x-top, otherwise gb20x only if listed. Sample at 100 Hz (10 ms macro-level view, not a per-pass or sub-frame profiler). The capture is device-wide and includes Meta/compositor workloads; it cannot attribute samples to individual processes.

## Duration and qualification

The LOD benchmark is 86 s (6 s warmup plus five blocks of 16 s), historical whole session approximately 184–187 s. Collector ready handshake precedes application launch. Stop at actual process exit, with the existing 300 s collector-only safety limit. No application timeout added. Real elapsed counter, no invented progress percentage. Require coverage, clean exit, all 20 segments and lod_result=complete, with actual hardware metric data to qualify the new instrumentation.

No whole-report SQLite export. Only GPU_METRICS and TARGET_INFO_GPU_METRICS are exported after OASIS exits, if the installed CLI advertises --tables. A read-only Python 3 summary writes per-metric counts and min/mean/max by 5-second window as nsight-metrics.log. The local report, selected SQLite and collector output remain available; the session commit includes compact logs only. No rerun automatically. Compare with the already-qualified normal runs, not a new required uninstrumented run.

References: https://docs.nvidia.com/nsight-systems/UserGuide/ (GPU Metrics; CLI switches; selective export), https://docs.nvidia.com/nsight-systems/AnalysisGuide/ (GPU_METRICS schema). The Blackwell counter path is not yet qualified on the user's Windows installation. If the GPU metric permissions or device discovery fail, record the reason rather than substitute WDDM. GPU hardware counters are not guaranteed zero overhead.
