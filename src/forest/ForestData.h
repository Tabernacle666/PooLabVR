#pragma once
#include <cstdint>
#include <bit>
#include <type_traits>
#include <cmath>

namespace OASIS::Forest {
// Little-endian binary payload, shared with the future Vulkan storage buffers.
// No pointers or host-dependent size_t. Each group has an independently
// addressable, contiguous cluster range, suitable for residency by group.
inline constexpr uint32_t Magic=0x444c4346u,Version=10,Invalid=0xffffffffu;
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
// Stand height is positive. Its sign bit carries the low-grass habitat
// independently of the botanical handle and the PTLAS instance index.
inline constexpr uint32_t LowGrassBit=0x80000000u;
inline constexpr uint32_t GrassAttribute(float height,bool low,uint32_t crop=0u){
    // In crop-only populations the lowest five mantissa bits carry the
    // survey ID. The maximum height error below 2 m is 3.7 micrometres.
    const uint32_t bits=std::bit_cast<uint32_t>(height);
    return (crop?((bits&~31u)|(crop&31u)):bits)|(low?LowGrassBit:0u);
}
// Fauna dry pigment uses the next byte above the cover code. Round to
// nearest before packing, with less than 0.05% relative height error.
inline constexpr uint32_t MeadowAttribute(float h,uint32_t cover,float dry){
    const auto pigment=(uint32_t(dry*255.f+.5f)<<5)|(cover&31u);
    return ((std::bit_cast<uint32_t>(h)+(1u<<12)-pigment)&~8191u)|pigment;
}
inline constexpr float GrassHeight(uint32_t attribute){
    return std::bit_cast<float>(attribute&~LowGrassBit);
}
struct Instance {
    float x{},z{},scale{},yaw{};
    uint32_t species{},id{},partition{},attribute{};
    float y{},pitch{},roll{};
};
struct Orientation {float yaw{},pitch{},roll{};};
inline uint32_t InstancePartition(const Instance& i) noexcept {return i.partition;}
inline Orientation InstanceOrientation(const Instance& i) noexcept {return {i.yaw,i.pitch,i.roll};}
static_assert(sizeof(Header)==64 && sizeof(Geometry)==80 && sizeof(Group)==32 && sizeof(Cluster)==48);
static_assert(sizeof(Node)==32 && sizeof(Vertex)==32 && sizeof(Instance)==44);
static_assert(std::is_trivially_copyable_v<Header>);
}
