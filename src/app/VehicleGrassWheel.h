#pragma once
#include "Core.h"
namespace OASIS::VehicleLab {
// Read-only ground contact sample; not a force or collision on the vehicle.
struct GrassWheel {XMFLOAT3 center{};float halfWidth{};bool touching{};};
}
