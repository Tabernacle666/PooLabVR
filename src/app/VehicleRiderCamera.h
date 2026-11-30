#pragma once

#include "VrInputMapping.h"
#include <cmath>

namespace OASIS::VehicleLab {

class RiderCamera {
    XMFLOAT3 origin_{};
    float originYaw_{};
    XMFLOAT3 parked_{};
    float parkedYaw_{};
    float forward_{}, lean_{};
    bool anchored_{};
    uint64_t revision_{};

public:
    void Anchor(const Pose& raw) {
        origin_ = raw.p;
        const auto forward = TransformDirection({0,0,1}, Matrix(raw));
        if (std::hypot(forward.x,forward.z) > .01f)
            originYaw_ = std::atan2(forward.x,forward.z);
        anchored_ = true;
        ++revision_;
    }

    void Park(float x, float z, float yaw) {
        parked_ = {x,0,z};
        parkedYaw_ = yaw;
    }

    void UpdateAnchor(const Pose* raw, bool recenter) {
        if (raw && (!anchored_ || recenter)) Anchor(*raw);
    }

    void ResetTracking(TrackingEvent event) {
        if (event != TrackingEvent::ReferenceSpaceRebased) anchored_ = false;
    }

    XMMATRIX Local(float eyeHeight, float eyeZ) const {
        return XMMatrixTranslation(-origin_.x,-origin_.y,-origin_.z) *
               XMMatrixRotationY(-originYaw_) * XMMatrixTranslation(0,eyeHeight,eyeZ);
    }

    XMMATRIX Beside(float groundY) const {
        return Local(1.55f,0.f) * XMMatrixTranslation(-1.0f,0.f,0.f) *
               XMMatrixRotationY(parkedYaw_) *
               XMMatrixTranslation(parked_.x,groundY,parked_.z);
    }

    bool Near(const Pose& raw, float x, float groundY, float z) const {
        const auto head = FromMatrix(Matrix(raw) * Beside(groundY)).p;
        return std::hypot(head.x-x,head.z-z) < 1.8f;
    }

    XMMATRIX Body(XMFLOAT2 stick, float seatHeight, double dt, bool reset) {
        if (reset) forward_ = lean_ = 0.f;
        const float blend = float(1. - std::exp(-12. * dt));
        forward_ += (-stick.x * .11f - forward_) * blend;
        lean_ += (stick.y * .07f - lean_) * blend;
        return XMMatrixTranslation(0,-seatHeight,0) * XMMatrixRotationZ(-lean_) *
               XMMatrixTranslation(0,seatHeight,forward_);
    }

    uint64_t Revision() const { return revision_; }
};

} // namespace OASIS::VehicleLab
