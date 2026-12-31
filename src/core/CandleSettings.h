#pragma once
#include <atomic>
#include <cstdint>

namespace OASIS::Social {
// The preview saves the two scene controls with the character preferences.
struct CandleSettings {
    enum Balance : uint8_t { Ballet, Portrait, Rim, Still, Count };
    static constexpr const char* labels[]={"BALLET","PORTRAIT","CONTOUR","FIXE"};
    // Match the panel's photographic thirds of a stop, +/- two stops.
    static constexpr int thirds=3,neutral=2*thirds;
    uint8_t mode=Ballet,level=neutral;
};
inline std::atomic<CandleSettings> candleSettings{CandleSettings{}};
}
