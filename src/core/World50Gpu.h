#pragma once
#include <cstddef>
#include <cstdint>
namespace OASIS {
inline constexpr unsigned WorldBlock=128;
struct WorldPixels {
    int16_t height[WorldBlock*WorldBlock];
    uint8_t cover[WorldBlock*WorldBlock];
};
// 255 denotes the original independent scanline deltas. Z3 stores a mode
// byte at the beginning of the height stream (covered by the block CRC).
inline constexpr unsigned WorldLegacy=255;
void DecodeWorldGPU(const uint8_t* data,unsigned heights,unsigned labels,
                    unsigned width,unsigned rows,WorldPixels& result,unsigned tag=WorldLegacy);
#ifdef OASIS_NVCOMP
struct WorldDecodeStats {
    uint64_t batches{},blocks{};
    unsigned peakBatch{},peakPending{};
};
WorldDecodeStats TakeWorldDecodeStats();
struct WorldGpuBlock {
    const uint8_t* bytes;
    unsigned z,c,tag,w,h;
    WorldPixels* out;
};
void DecodeWorldBatchGPU(const WorldGpuBlock* blocks,size_t count);
// Separate lowest-priority lane for the offline Prisme builder only.
void DecodeWorldBackgroundGPU(const WorldGpuBlock* blocks,size_t count);
// Build-only entries. Raw input has cover first, then little-endian heights.
// An existing Z2 index + payload can instead be decoded directly to VRAM.
size_t EncodeWorldGPU(const uint8_t* source,size_t bytes,bool legacy,unsigned w,unsigned h,
                      uint8_t* output,size_t capacity,int forceMode=-1);
#endif
}
#if !defined(OASIS_NVCOMP) && !defined(OASIS_WORLD50_TEST)
#include <stdexcept>
namespace OASIS {
inline void DecodeWorldGPU(const uint8_t*,unsigned,unsigned,unsigned,unsigned,WorldPixels&,unsigned){
    throw std::runtime_error("World50 needs the CUDA-enabled build");
}
}
#endif
