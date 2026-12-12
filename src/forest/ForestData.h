#pragma once
#include <cstdint>
#include <type_traits>
#include <cmath>

namespace OASIS::Forest {
// Little-endian binary payload, shared with the future Vulkan storage buffers.
// No pointers or host-dependent size_t. Each group has an independently
// addressable, contiguous cluster range, suitable for residency by group.
inline constexpr uint32_t Magic=0x444c4346u,Version=9,Invalid=0xffffffffu;
struct Header {
    uint32_t magic=Magic,version=Version,geometryCount{},groupCount{},clusterCount{},nodeCount{},vertexCount{},indexCount{},instanceCount{},speciesCount{},textureSize{},mipCount{},textureLayers{},reserved[3]{};
};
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
struct Instance {float x{},z{},scale{},yaw{};uint32_t species{},id{},pad[2]{};};
// Runtime partition word: low 14 bits identify the original partition;
// upper two 9-bit signed angles encode world pitch/roll. The producer
// catalogue still has zero pad[0]. No larger continental instance stride.
// With <2^24 instances and 1024 target instances per spatial partition,
// BuildPartitions has at most 128*128 partitions. Keep this contract checked.
inline constexpr uint32_t PartitionBits=14u,PartitionMask=(1u<<PartitionBits)-1u;
inline constexpr uint32_t TiltMask=511u;
inline constexpr float TiltStep=6.2831853071795864769f/512.f;
struct Orientation {float yaw{},pitch{},roll{};};
inline uint32_t EncodeTilt(float angle) noexcept {
    return uint32_t(std::lround(std::remainder(angle,6.2831853071795864769f)/TiltStep))&TiltMask;
}
inline float DecodeTilt(uint32_t field) noexcept {
    const int n=int(field&TiltMask);
    return float(n>=256?n-512:n)*TiltStep;
}
inline uint32_t InstancePartition(const Instance& i) noexcept {return i.pad[0]&PartitionMask;}
inline uint32_t PartitionAndTilt(uint32_t partition,float pitch,float roll) noexcept {
    return (partition&PartitionMask)|(EncodeTilt(pitch)<<14u)|(EncodeTilt(roll)<<23u);
}
inline Orientation InstanceOrientation(const Instance& i) noexcept {
    return {i.yaw,DecodeTilt(i.pad[0]>>14u),DecodeTilt(i.pad[0]>>23u)};
}
static_assert(sizeof(Header)==64 && sizeof(Geometry)==80 && sizeof(Group)==32 && sizeof(Cluster)==48);
static_assert(sizeof(Node)==32 && sizeof(Vertex)==32 && sizeof(Instance)==32);
static_assert(std::is_trivially_copyable_v<Header>);
}
