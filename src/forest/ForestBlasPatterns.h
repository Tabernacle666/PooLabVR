#pragma once
#include <cstdint>
#include <algorithm>
namespace OASIS::Forest::BlasPatterns {
// Number of distinct binary patterns to build; no overflowing 2^N shift.
// This is an experiment size, not a limit on interactive plants.
inline constexpr uint32_t Count(unsigned refs,uint32_t requested){
    return refs>=32?requested:std::min(requested,uint32_t(1u)<<refs);
}
inline constexpr unsigned State(unsigned refs,uint32_t pattern,unsigned j){
    // Enumerate the full binary space when small. For wider aggregates,
    // distribute 12 variable bits over the entire aggregate, including far
    // edges, rather than only modifying the first 12 tufts.
    if(j>=refs||refs==0)return 0;
    const unsigned bit=refs<=12?j:unsigned(uint64_t(j)*12/refs);
    return (pattern>>bit)&1u;
}
}
