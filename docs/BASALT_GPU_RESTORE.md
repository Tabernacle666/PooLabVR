# BASALT — native GPU restoration (partial integration)

BETA uses one metre reach and no one-object arbitration between static native GPU geometry and the existing structural wall Saw route. Lamp source is installed as ordinary static source geometry; the historical Cut.LocalBlocks pass clips its triangles and generates ordinary matte walls. Existing GPU debris event path uses dust instead of hot metal/soil for this BETA source. No Matrix material is evaluated by the laser. Tasses and non-BETA behavior are unchanged.

The previously authored BSP prototype remains in BetaStreetLamp.h, but is no longer called by the live laser. It is a candidate for localized impact research, NOT a measured real-time impact implementation. Moving it to GPU or proving a measured <=13.89 ms end-to-end budget is still required.

**Incomplete:** GPU cut-cache snapshots still need to be transferred into connected components and runtime bodies, including recuts of moving fragments. This commit does not deliver falling lamp pieces, delayed Matrix patching, or universal damage to registry-backed vegetation/vehicles. It restores the first live GPU cut path, not the completed feature. No Windows/DXR/VR validation was performed. The real GLB's independently closed shells must be checked for the legacy section classifier. Do not mark the user acceptance test complete.


## GPU snapshot handoff

A release of a BETA BASALT stroke schedules `Cut.LampSnapshot` on Direct after the cache transaction and copies the compact triangle soup into a fence-protected readback. Only native lamp source blocks and shared wall cells are visited; provenance excludes unrelated faces. The snapshot retains materials, source IDs, and cap geometry. Overflow rejects the entire snapshot and retries with larger storage, not a truncated mesh. `Graphics::TakeNativeLampCutSnapshot()` is nonblocking. A `basalt_gpu_snapshot` diagnostic reports generation/count/capacity/overflow. This handoff is not yet a connectivity, physics, or moving recut implementation; the source remains visible and authoritative. Windows shader compilation, barriers and VR acceptance remain unverified.
