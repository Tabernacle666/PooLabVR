#pragma once
#include "Core.h"
#include <optional>
namespace OASIS {
inline std::optional<Pose> VrGlovePose(const PoseActionState& grip,uint32_t hand){
    if(!grip.tracked)return std::nullopt;
    // The GLBs use +Z along the fingers and +Y on the back of the hand.
    // In the engine's OpenXR grip frame, +Z points from pinky to thumb.
    const float side=hand==0u?1.f:-1.f;
    const auto gloveToGrip=XMMatrixSet(0.f,0.f,side,0.f,
                                     -side,0.f,0.f,0.f,
                                     0.f,-1.f,0.f,0.f,
                                     0.f,0.f,0.f,1.f);
    return FromMatrix(gloveToGrip*Matrix(grip.pose));
}

inline XMMATRIX PhosphorOrbitModel(const Pose& leftGlove,float unitsPerMeter=1.f){
    const float scale=.034f*unitsPerMeter;
    // Turn counterclockwise in the face plane, then mount on the glove.
    // Translation follows both rotations so the wrist anchor stays fixed.
    return XMMatrixScaling(scale,scale,scale)*XMMatrixRotationZ(XM_PIDIV2)*
        XMMatrixRotationX(XM_PIDIV2)*XMMatrixTranslation(0.f,.049f*unitsPerMeter,-.072f*unitsPerMeter)*Matrix(leftGlove);
}
}
