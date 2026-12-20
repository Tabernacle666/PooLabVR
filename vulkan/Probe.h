#pragma once
#include <vulkan/vulkan_core.h>
#include <iostream>
#include "../maree/Stage.h"

namespace OASIS::Raster {
using namespace Maree;
// Immutable indexed cuts. Merged variants need DXR hit feedback and are excluded.
// One material index per catalog vertex, one instance stream per frame.
struct Pack {
    const MG2::Catalog& catalog;
    std::vector<uint32_t> indices, material;
    std::vector<VkDrawIndexedIndirectCommand> ranges;
    Pack(const MG2::Catalog& c, const MG2::Cuts& cuts)
        : catalog(c), material(c.vertices.size(), MG2::Invalid), ranges(cuts.variants.size()) {
        for (size_t k = 0; k < ranges.size(); ++k) {
            auto& v = cuts.variants[k];
            if (v.merged) continue;
            auto& r = ranges[k];
            r.firstIndex = uint32_t(indices.size());
            for (auto id : v.clusters) {
                auto& cl = c.clusters.at(id);
                auto geo = cuts.groupGeometry.at(cl.group);
                if (c.geometry.at(geo).species != v.species) throw std::logic_error("material");
                for (uint32_t j = 0; j < cl.indexCount; ++j) {
                    auto local = c.indices.at(cl.firstIndex + j);
                    if (local >= cl.vertexCount) throw std::logic_error("index");
                    material.at(cl.firstVertex + local) = geo;
                    indices.push_back(cl.firstVertex + local);
                }
            }
            if (indices.size() > UINT32_MAX) throw std::overflow_error("index buffer");
            r.indexCount = uint32_t(indices.size()) - r.firstIndex;
            if (!r.indexCount || r.indexCount % 3) throw std::logic_error("triangle list");
        }
        std::cout << "VK vertex+material+index bytes "
                  << material.size() * (sizeof(MG2::Vertex) + 4) + indices.size() * 4 << "\n";
    }
};
struct Frame {
    std::vector<MG2::Instance> instances;
    std::vector<VkDrawIndexedIndirectCommand> draws;
    // Append this stream after Pack::indices in the bound index buffer.
    std::vector<uint32_t> ground;
    // Caller binds multiview pipeline, uint32 index buffer, vertex and instance buffers.
    // Direct draws avoid requiring multiDrawIndirect and drawIndirectFirstInstance.
    void record(VkCommandBuffer cmd, PFN_vkCmdDrawIndexed draw) const {
        for (auto& d : draws)
            draw(cmd, d.indexCount, d.instanceCount, d.firstIndex, 0, d.firstInstance);
    }
};
// Synthetic 90 degree symmetric frusta, IPD 64 mm, 1680x1760.
// Conservative sphere about anchor includes off-centre meshes and tagged scales.
inline Frame sample(const Game& g, const MG2::Population& pop, const MG2::Cuts& cuts,
                    const Pack& pack, float pixels, bool report = true) {
    V right = g.rig.turn({1,0,0}), top = g.rig.turn(up), forward = g.rig.turn({0,0,-1});
    std::vector<std::vector<MG2::Instance>> bins(pack.ranges.size());
    Frame out;
    std::vector<uint64_t> byKind(cuts.models.size());
    uint64_t full = 0, tris = 0, terrain = 0;
    for (auto& [key,page] : pop.pages) for (auto i : page.objects) {
        auto& m = cuts.models.at(i.species);
        auto s = m.sphere;
        float radius = (V{s[0],s[1],s[2]}.len()+s[3])*i.scale;
        V delta = V{i.x,i.y,i.z} - g.camera;
        float z = dot(delta,forward), margin = radius * std::sqrt(2.f);
        if (z + radius <= 0 || std::abs(dot(delta,top)) > z + margin) continue;
        float nearest = INFINITY;
        for (float offset : {-.032f,.032f}) {
            V eye = delta - right*(offset*g.scale);
            if (std::abs(dot(eye,right)) <= z + margin)
                nearest = std::min(nearest, std::max(0.f, eye.len()-radius));
        }
        if (!std::isfinite(nearest)) continue;
        auto last = m.first + m.count - 1, k = m.first;
        while (k < last && cuts.variants[k].error*i.scale*880 > pixels*nearest) ++k;
        full += pack.ranges[last].indexCount/3;
        auto n = pack.ranges[k].indexCount/3;
        tris += n;
        if (i.species == Terrain) {
            // Stage emits a single axis-aligned terrain with only Y scaled.
            if (!out.ground.empty() || i.yaw || i.pitch || i.roll || i.scale != 1)
                throw std::logic_error("unexpected terrain pose");
            auto& c = pack.catalog;
            float height = float((i.attribute >> 19) & 2047u)/2047;
            auto center = [&](const auto& b) {
                return delta + V{b.center[0], b.center[1]*height, b.center[2]};
            };
            // Finer groups precede their parents. Propagate refinement to every
            // parent before emitting clusters so adjacent cuts stay compatible.
            std::vector<bool> open(c.groups.size());
            for (auto id : m.groups) {
                auto& b = c.groups[id];
                float d = std::max(0.f, center(b).len()-b.radius-.032f*g.scale);
                bool refine = b.error*880 > pixels*d;
                for (uint32_t j=0; j<b.clusterCount; ++j) {
                    auto child = c.clusters[b.firstCluster+j].refinedGroup;
                    if (child == MG2::Invalid) continue;
                    if (child >= id) throw std::logic_error("DAG order");
                    refine |= open[child];
                }
                open[id] = refine;
            }
            for (auto id : m.groups) if (open[id]) {
                auto& b = c.groups[id];
                for (uint32_t j=0; j<b.clusterCount; ++j) {
                    auto& cl = c.clusters[b.firstCluster+j];
                    if (cl.refinedGroup != MG2::Invalid && open[cl.refinedGroup]) continue;
                    V p = center(cl);
                    float depth = dot(p,forward), edge = depth + cl.radius*std::sqrt(2.f);
                    if (depth+cl.radius <= 0 || std::abs(dot(p,top)) > edge ||
                        std::abs(dot(p,right)) > edge+.032f*g.scale) continue;
                    for (uint32_t t=0; t<cl.indexCount; ++t)
                        out.ground.push_back(cl.firstVertex + c.indices[cl.firstIndex+t]);
                }
            }
            terrain = out.ground.size()/3;
            tris = tris - n + terrain;
            if (terrain) {
                out.instances.push_back(i);
                out.draws.push_back({uint32_t(out.ground.size()),1,uint32_t(pack.indices.size()),0,0});
            }
            continue;
        }
        byKind[i.species] += n;
        auto pose = pop.OrientationOf(i);
        i.yaw = pose.yaw;
        i.pitch = pose.pitch;
        i.roll = pose.roll;
        bins[k].push_back(i);
    }
    for (size_t k=0; k<bins.size(); ++k) {
        if (bins[k].empty()) continue;
        auto d = pack.ranges[k];
        d.firstInstance = uint32_t(out.instances.size());
        d.instanceCount = uint32_t(bins[k].size());
        out.instances.insert(out.instances.end(), bins[k].begin(), bins[k].end());
        out.draws.push_back(d);
    }
    uint64_t submitted = 0;
    for (auto d : out.draws) {
        if (size_t(d.firstInstance)+d.instanceCount > out.instances.size() ||
            size_t(d.firstIndex)+d.indexCount > pack.indices.size()+out.ground.size())
            throw std::logic_error("draw range");
        submitted += uint64_t(d.indexCount)*d.instanceCount;
    }
    if (submitted != tris*3) throw std::logic_error("triangle count");
    if (!report) return out;
    std::cout << "VK px=" << pixels << " instances=" << out.instances.size()
              << " draws=" << out.draws.size() << " full=" << full
              << " triangles=" << tris << " terrain=" << terrain << "\n";
    if (pixels == 1.1f) {
        std::cout << "Triangles by Kind (World.h)";
        byKind[Terrain] = terrain;
        for (size_t i=0; i<byKind.size(); ++i)
            if (byKind[i]) std::cout << " " << i << "=" << byKind[i];
        std::cout << "\n";
    }
    return out;
}
}
