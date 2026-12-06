#pragma once
#include "Core.h"
#include <optional>

namespace OASIS::BasaltYard {
inline constexpr float BeamReach=2.f;

struct Target {
    const wchar_t* file;
    XMFLOAT3 position;
};
inline constexpr std::array<Target,2> Targets{{
    {L"lampadaire_ambre01.glb",{-1.45f,0.f,3.25f}},
    {L"borne_fontaine_rouge01.glb",{1.45f,0.f,3.25f}}
}};

inline std::optional<Pose> EquippedPose(const PoseActionState& grip,const PoseActionState& aim){
    if(!grip.tracked)return std::nullopt;
    auto aligned=aim.tracked?aim.pose:FromMatrix(XMMatrixRotationX(XM_PIDIV2)*Matrix(grip.pose));
    aligned.p=grip.pose.p;
    const auto exit=TransformPoint({0.f,.052f,.182f},Matrix(aligned));
    if(!aim.tracked)return Pose{exit,aligned.q};
    const auto direction=TransformDirection({0,0,1},Matrix(aim.pose));
    const float reach=std::max(0.f,Dot(Sub(exit,aim.pose.p),direction));
    return Pose{Add(aim.pose.p,Scale(direction,reach)),aim.pose.q};
}
}
