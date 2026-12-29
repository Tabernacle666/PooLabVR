// Test fixture only. Each reusable record describes a constant height and cover.
// Placements can live in the planetary stream or in the tile payload.
#pragma once
namespace OASIS::OASW50T9 {
inline void Decode(const WorldBlockContext& ctx,const uint8_t* data,unsigned a,unsigned b,
                   unsigned width,unsigned height,WorldPixels& result){
    if(ctx.blockX*WorldBlock>=ctx.tileWidth||ctx.blockY*WorldBlock>=ctx.tileHeight||
       (ctx.globalPlacements?(data||a||b):(!data||a!=1||b)))
        throw std::runtime_error("Incorrect block context");
    auto dict=ctx.dictionary;
    const uint64_t records=dict.Slice(0,1)[0];
    const unsigned id=ctx.globalPlacements?dict.Slice(1+3*records+ctx.blockIndex,1)[0]:data[0];
    if(id>=records)throw std::runtime_error("Invalid motif ID");
    auto motif=dict.Slice(1+3ull*id,3);
    int16_t z;
    std::memcpy(&z,motif.data(),2);
    std::fill_n(result.height,width*height,z);
    std::fill_n(result.cover,width*height,motif[2]);
}
}
