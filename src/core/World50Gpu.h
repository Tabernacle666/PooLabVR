#pragma once
#include <cstdint>
namespace OASIS {
// Same independently indexed 128 x 128 blocks as the lossless storage trial.
inline constexpr unsigned WorldBlock=128;
struct WorldPixels {
    int16_t height[WorldBlock*WorldBlock];
    uint8_t cover[WorldBlock*WorldBlock];
};
void DecodeWorldGPU(const uint8_t* data,unsigned heights,unsigned labels,
                    unsigned width,unsigned rows,WorldPixels& result);
}
#if !defined(OASIS_NVCOMP) && !defined(OASIS_WORLD50_TEST)
#include <stdexcept>
namespace OASIS {
inline void DecodeWorldGPU(const uint8_t*,unsigned,unsigned,unsigned,unsigned,WorldPixels&){
    throw std::runtime_error("World50 needs the CUDA-enabled build");
}
}
#endif
