# CHOKEPOINT — TERR-06.A

Run `benchmark_chokepoint.bat` with Quest Link active, headset on a stationary support; do not wear it during the locked-camera test. ESC aborts. Push the normal session-log commit afterwards.

Ground and architectural campus stay active throughout; broadleaf and fruit producers remain disabled. Same X and ground eye height as COOLPRIT, +Z, fixed head orientation, OpenXR VIEW-space stereo, fixed solar time 8. Warmup 10 s at 300 m; then 295 m at 5 km/h over 212.4 s, ending at 5 m. Wall-clock motion independent of cadence; no teleportation after spawn, no phase switches. Physical controllers and head cannot drive camera.

Join `bench_image` (interval, CPU prepare/render, MG2 geometry, head position), `chokepoint_image` (distance and residence), `chokepoint_gpu` (asynchronous GPU times, -1 unavailable) by frame ID. `bench_sample`: PTLAS slots/VRAM at 1 Hz. Analyze P50/P95 by metre and derivative across adjacent bins; keep missing GPU joins missing. GPU timing intentionally enabled; compare future runs in same mode. No changes to COOLPRIT or MG2 precision.
