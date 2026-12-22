#pragma once
#include "Core.h"
namespace OASIS::VehicleLab {
// Read-only ground contact sample; not a force or collision on the vehicle.
struct GrassWheel {XMFLOAT3 center{};float halfWidth{};bool touching{};XMFLOAT3 heading{0,0,1};uint32_t relocation{};WorldPoint low{};uint32_t vehicle{};
    WorldPoint Position()const{return WorldPoint{center.x,center.y,center.z}+low;}
};
}
