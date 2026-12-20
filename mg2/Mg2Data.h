#pragma once
#include <cstdint>
#include <bit>
#include <type_traits>
#include <cmath>

namespace OASIS::MG2 {

inline constexpr uint32_t Invalid=0xffffffffu;
struct Geometry {
    uint32_t species{},material{},firstGroup{},groupCount{};
    uint32_t firstNode{},rootCount{},nodeCount{},foliage{};
    float center[3]{},radius{};
    float baseColor[4]{1,1,1,1};
    float alphaCutoff{};uint32_t alphaMask{},pad[2]{};
};
struct Group {
    float center[3]{},radius{};
    float error{};uint32_t firstCluster{},clusterCount{},depth{};
};
struct Cluster {
    float center[3]{},radius{};
    uint32_t refinedGroup=Invalid,firstVertex{},vertexCount{},firstIndex{};
    uint32_t indexCount{},group{},pad[2]{};
};
struct Node {
    float center[3]{},radius{};
    float error{};uint32_t group=Invalid,firstChild{},escape{};
};
struct Vertex {float position[3]{},normal[3]{},uv[2]{};};

struct Instance {
    float x{},z{},scale{},yaw{};
    uint32_t species{},id{},partition{},attribute{};
    float y{},pitch{},roll{};
};
struct Orientation {float yaw{},pitch{},roll{};};
inline uint32_t InstancePartition(const Instance& i) noexcept {return i.partition;}
inline Orientation InstanceOrientation(const Instance& i) noexcept {return {i.yaw,i.pitch,i.roll};}
static_assert(sizeof(Geometry)==80 && sizeof(Group)==32 && sizeof(Cluster)==48);
static_assert(sizeof(Node)==32 && sizeof(Vertex)==32 && sizeof(Instance)==44);

}
