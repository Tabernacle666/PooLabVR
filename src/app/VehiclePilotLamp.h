#pragma once

#include "Assets.h"
#include <algorithm>

namespace OASIS::VehicleLab {

// Retain the authored lens and its rig motion. The powered material lights
// the lens itself, so the signal reads even through the instrument cover.
class VehiclePilotLamp {
    RenderObject lens_{};
    uint32_t litMaterial_{Invalid};

public:
    void Prepare(SceneData& scene, uint32_t node, XMFLOAT3 emission) {
        const auto source = std::find_if(scene.objects.begin(), scene.objects.end(),
            [&](const RenderObject& object) { return scene.meshes.motions.at(object.mesh).node == node; });
        if (source == scene.objects.end()) Fail("Vehicle pilot lamp lens missing");
        lens_ = *source;
        lens_.id |= 0x60000000u;
        lens_.flags |= NoRayTracing|NoShadow;
        auto material = scene.materials.at(lens_.material);
        material.emissionMetallic = {emission.x,emission.y,emission.z,0.f};
        material.emissive = Invalid;
        material.alphaMode = 0;
        material.alpha = 1.f;
        litMaterial_ = uint32_t(scene.materials.size());
        scene.materials.push_back(material);
        scene.materialNames.emplace_back("Vehicle pilot lamp lit");
        scene.objects.erase(source);
    }

    void Append(RenderScene& scene, bool on) const {
        auto lens = lens_;
        if (on) lens.material = litMaterial_;
        scene.objects.push_back(lens);
        scene.count = uint32_t(scene.objects.size());
    }
};

} // namespace OASIS::VehicleLab
