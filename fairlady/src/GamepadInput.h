#pragma once

#include <array>
#include <cstdint>
#include <string>

namespace fairlady {

struct ControllerSnapshot {
    bool connected = false;
    std::uint32_t packet = 0;
    float leftTrigger = 0.0f;
    float rightTrigger = 0.0f;
    float leftX = 0.0f;
    float leftY = 0.0f;
    std::uint16_t buttons = 0;
};

class GamepadInput {
public:
    void Update();
    [[nodiscard]] const ControllerSnapshot& Primary() const { return pads_[primaryIndex_]; }
    [[nodiscard]] int ConnectedCount() const;
    [[nodiscard]] int PrimaryIndex() const { return primaryIndex_; }
    [[nodiscard]] std::wstring StatusText() const;

private:
    std::array<ControllerSnapshot, 4> pads_{};
    int primaryIndex_ = 0;
};

} // namespace fairlady
