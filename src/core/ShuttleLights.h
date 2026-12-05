#pragma once
#include "Core.h"

namespace OASIS {
struct ShuttleLights {
    std::array<XMFLOAT4,2> lamps{},axes{};
    XMFLOAT4 optics{};
};
static_assert(sizeof(ShuttleLights)==80);
}
