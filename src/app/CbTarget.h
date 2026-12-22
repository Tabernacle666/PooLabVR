#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace OASIS::VehicleLab {
// One coherent audio command. Speaker in head space (metres), absolute
// tip speed in the truck frame (m/s). No engine or road inputs.
struct CbTarget {
    enum Mode {Off, Listen, Keyed};
    float x{},y{},z{},whip{};
    Mode mode{};
    std::uint64_t Pack()const{
        auto mm=[](float v){return std::uint64_t(std::clamp(v,-8.f,8.f)*1000.f+8192.5f);};
        return mm(x)|(mm(y)<<16)|(mm(z)<<32)|
            (std::uint64_t(std::clamp(whip,0.f,16.f)*512.f)<<48)|(std::uint64_t(mode)<<62);
    }
    static CbTarget Unpack(std::uint64_t bits){
        auto m=[](std::uint64_t n){return (int(n&65535)-8192)*.001f;};
        return {m(bits),m(bits>>16),m(bits>>32),float((bits>>48)&16383)/512.f,Mode(bits>>62)};
    }
};
}
