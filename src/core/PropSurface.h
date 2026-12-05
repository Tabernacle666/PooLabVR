#pragma once
#include <cgltf.h>

namespace OASIS {
// The bake and loader assign layers in asset and material order.
inline bool HasEmbeddedBaseColor(const cgltf_material& material) {
    if(!material.has_pbr_metallic_roughness)return false;
    const auto* texture=material.pbr_metallic_roughness.base_color_texture.texture;
    return texture&&texture->image&&texture->image->buffer_view;
}
}
