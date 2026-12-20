#include "GamepadInput.h"

#include <Windows.h>
#include <Xinput.h>

#include <algorithm>
#include <cmath>

#pragma comment(lib, "xinput.lib")

namespace fairlady {
namespace {
float NormalizeTrigger(BYTE v) {
    constexpr float dead = 8.0f;
    return std::clamp((static_cast<float>(v) - dead) / (255.0f - dead), 0.0f, 1.0f);
}

float NormalizeStick(SHORT v, SHORT deadzone) {
    const float f = static_cast<float>(v);
    const float sign = f < 0.0f ? -1.0f : 1.0f;
    const float mag = std::abs(f);
    if (mag <= deadzone) return 0.0f;
    return sign * std::clamp((mag - deadzone) / (32767.0f - deadzone), 0.0f, 1.0f);
}
}

void GamepadInput::Update() {
    int firstConnected = -1;
    for (DWORD i = 0; i < pads_.size(); ++i) {
        XINPUT_STATE state{};
        const DWORD result = XInputGetState(i, &state);
        auto& out = pads_[i];
        out.connected = result == ERROR_SUCCESS;
        if (!out.connected) {
            out = {};
            continue;
        }
        if (firstConnected < 0) firstConnected = static_cast<int>(i);
        out.packet = state.dwPacketNumber;
        out.leftTrigger = NormalizeTrigger(state.Gamepad.bLeftTrigger);
        out.rightTrigger = NormalizeTrigger(state.Gamepad.bRightTrigger);
        out.leftX = NormalizeStick(state.Gamepad.sThumbLX, XINPUT_GAMEPAD_LEFT_THUMB_DEADZONE);
        out.leftY = NormalizeStick(state.Gamepad.sThumbLY, XINPUT_GAMEPAD_LEFT_THUMB_DEADZONE);
        out.buttons = state.Gamepad.wButtons;
    }
    if (firstConnected >= 0) primaryIndex_ = firstConnected;
}

int GamepadInput::ConnectedCount() const {
    int count = 0;
    for (const auto& p : pads_) if (p.connected) ++count;
    return count;
}

std::wstring GamepadInput::StatusText() const {
    if (ConnectedCount() == 0) return L"AUCUN XINPUT — CLAVIER W/S ACTIF";
    return L"XINPUT " + std::to_wstring(primaryIndex_ + 1) + L" — LT: BRAKE / RT: THROTTLE";
}

} // namespace fairlady
