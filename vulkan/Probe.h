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
    uint64_t triangles{};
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
// Plane tests and projection share one camera per eye. The fourth component
// of each axis carries the asymmetric projection offset or near distance.
struct Eye {
    V origin; float focal;
    V x; float cx;
    V y; float cy;
    V forward; float nearZ;
    V planes[4];
    void set(V p,Q q,float l,float r,float b,float t,float w,float h,float nearPlane){
        origin=p;
        focal=std::max(w/(r-l),h/(t-b));
        auto right=q.turn({1,0,0}), top=q.turn(up);
        forward=q.turn({0,0,-1});
        x=right*(2/(r-l)); cx=-(r+l)/(r-l);
        y=top*(-2/(t-b)); cy=(t+b)/(t-b);
        nearZ=nearPlane;
        planes[0]=(right-forward*l).unit();
        planes[1]=(forward*r-right).unit();
        planes[2]=(top-forward*b).unit();
        planes[3]=(forward*t-top).unit();
    }
    bool sees(V center,float radius) const {
        auto d=center-origin;
        if(dot(d,forward)+radius<nearZ) return false;
        for(auto n:planes) if(dot(d,n)<-radius) return false;
        return true;
    }
};
static_assert(offsetof(Eye,planes)==64);
struct Eyes {
    Eye eye[2];
    bool sees(V center,float radius) const {
        return eye[0].sees(center,radius)||eye[1].sees(center,radius);
    }
};
// Valid only for the single immutable terrain mesh and the last submitted index tail.
// Expand every culling plane by translation + |point-eye| * change in unit normal.
// The same translation margin tightens projected error for both eyes.
struct TerrainCache {
    Eyes old{};
    double next{};
    float error{}, translation{};
    static constexpr float turn=.022f;
    uint32_t tag{},seed{},count{};
    int hz{};
    bool reuse(const Game& g,const Eyes& eyes,float px,uint32_t attribute) const {
        if(!count || hz==72 || hz!=g.setting(TerrainHz) || g.last+.00001>=next ||
           g.w.seed!=seed || tag!=attribute || px!=error) return false;
        for(int k=0;k<2;k++){
            auto& a=old.eye[k]; auto& b=eyes.eye[k];
            if(a.focal!=b.focal || a.nearZ!=b.nearZ || (a.origin-b.origin).len()>translation ||
               (a.forward-b.forward).len()>turn) return false;
            for(int j=0;j<4;j++) if((a.planes[j]-b.planes[j]).len()>turn) return false;
        }
        return true;
    }
    void remember(const Game& g,const Eyes& eyes,float px,uint32_t attribute,uint32_t n,float margin){
        int rate=g.setting(TerrainHz);
        next=(hz==rate?std::clamp(next,g.last-.5/rate,g.last):g.last)+1./rate;
        old=eyes; hz=rate; tag=attribute; count=n; error=px; seed=g.w.seed; translation=margin;
    }
};
inline unsigned selectCut(const MG2::Cuts& cuts,const MG2::Model& m,float scale,float focal,float pixels,float nearest){
    auto last=m.first+m.count-1,k=m.first;
    while(k<last && cuts.variants[k].error*scale*focal>pixels*nearest)++k;
    return k;
}
// Synthetic 90 degree symmetric frusta, IPD 64 mm, 1680x1760.
// Conservative sphere about anchor includes off-centre meshes and tagged scales.
inline Frame sample(const Game& g, const MG2::Population& pop, const MG2::Cuts& cuts,
                    const Pack& pack, float pixels, bool report = true, const Eyes* xr = nullptr, TerrainCache* cache = nullptr) {
    V right = g.rig.turn({1,0,0}), top = g.rig.turn(up), forward = g.rig.turn({0,0,-1});
    std::vector<std::vector<MG2::Instance>> bins(pack.ranges.size()*(xr?2:1));
    const float focal=xr?std::max(xr->eye[0].focal,xr->eye[1].focal):880.f;
    const float eyeRadius=xr?std::max((xr->eye[0].origin-g.camera).len(),(xr->eye[1].origin-g.camera).len()):.032f*g.scale;
    Frame out;
    std::vector<uint64_t> byKind(cuts.models.size());
    uint64_t full = 0, tris = 0, terrain = 0;
    for (auto& [key,page] : pop.pages) for (auto i : page.objects) {
        auto& m = cuts.models.at(i.species);
        auto s = m.sphere;
        float radius = (V{s[0],s[1],s[2]}.len()+s[3])*i.scale;
        V anchor{i.x,i.y,i.z}, delta=anchor-g.camera;
        float nearest = INFINITY;
        if(xr){
            for(const auto& eye:xr->eye)
                if(eye.sees(anchor,radius))
                    nearest=std::min(nearest,std::max(0.f,(anchor-eye.origin).len()-radius));
        } else {
            float z = dot(delta,forward), margin = radius * std::sqrt(2.f);
            if (z + radius <= 0 || std::abs(dot(delta,top)) > z + margin) continue;
            for (float offset : {-.032f,.032f}) {
                V eye = delta - right*(offset*g.scale);
                if (std::abs(dot(eye,right)) <= z + margin)
                    nearest = std::min(nearest, std::max(0.f, eye.len()-radius));
            }
        }
        if (!std::isfinite(nearest)) continue;
        auto last = m.first + m.count - 1, k = selectCut(cuts,m,i.scale,focal,pixels,nearest);
        full += pack.ranges[last].indexCount/3;
        auto n = pack.ranges[k].indexCount/3;
        tris += n;
        if (i.species == Terrain) {
            // Stage emits a single axis-aligned terrain with only Y scaled.
            if (!out.ground.empty() || i.yaw || i.pitch || i.roll || i.scale != 1)
                throw std::logic_error("unexpected terrain pose");
            if(xr && cache && cache->reuse(g,*xr,pixels,i.attribute)){
                terrain=cache->count/3;
                tris=tris-n+terrain;
                out.instances.push_back(i);
                out.draws.push_back({cache->count,1,uint32_t(pack.indices.size()),0,0});
                continue;
            }
            const float margin=xr && cache && g.setting(TerrainHz)<72 ? .018f*g.scale : 0.f;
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
                float d = std::max(0.f, center(b).len()-b.radius-eyeRadius-margin);
                bool refine = b.error*focal > pixels*d;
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
                    if(xr){
                        float guard=margin>0 ? margin+TerrainCache::turn*(p.len()+eyeRadius) : 0.f;
                        if(!xr->sees(p+g.camera,cl.radius+guard)) continue;
                    } else if (depth+cl.radius <= 0 || std::abs(dot(p,top)) > edge ||
                        std::abs(dot(p,right)) > edge+.032f*g.scale) continue;
                    for (uint32_t t=0; t<cl.indexCount; ++t)
                        out.ground.push_back(cl.firstVertex + c.indices[cl.firstIndex+t]);
                }
            }
            if(xr && cache) cache->remember(g,*xr,pixels,i.attribute,uint32_t(out.ground.size()),margin);
            terrain = out.ground.size()/3;
            tris = tris - n + terrain;
            if (terrain) {
                out.instances.push_back(i);
                out.draws.push_back({uint32_t(out.ground.size()),1,uint32_t(pack.indices.size()),0,0});
            }
            continue;
        }
        byKind[i.species] += n;
        auto pose = pop.orientations.empty()?MG2::InstanceOrientation(i):pop.OrientationOf(i);
        i.yaw = pose.yaw;
        i.pitch = pose.pitch;
        i.roll = pose.roll;
        auto tag=i.attribute&255u;
        if(xr && tag>=Ghost && tag<=BluePrint) k+=uint32_t(pack.ranges.size());
        bins[k].push_back(i);
    }
    for (size_t k=0; k<bins.size(); ++k) {
        if (bins[k].empty()) continue;
        auto d = pack.ranges[k%pack.ranges.size()];
        d.firstInstance = uint32_t(out.instances.size());
        d.instanceCount = uint32_t(bins[k].size());
        out.instances.insert(out.instances.end(), bins[k].begin(), bins[k].end());
        out.draws.push_back(d);
    }
    uint64_t submitted = 0;
    for (auto d : out.draws) {
        if (size_t(d.firstInstance)+d.instanceCount > out.instances.size() ||
            size_t(d.firstIndex)+d.indexCount > pack.indices.size()+terrain*3)
            throw std::logic_error("draw range");
        submitted += uint64_t(d.indexCount)*d.instanceCount;
    }
    if (submitted != tris*3) throw std::logic_error("triangle count");
    out.triangles=tris;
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
