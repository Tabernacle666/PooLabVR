#pragma once
// Linux tests only. Production uses core/Assets.h and DirectXMath.
namespace OASIS {
struct XMFLOAT3 {float x,y,z;};
struct XMFLOAT2 {float x,y;};
constexpr uint32_t Invalid=0xffffffffu;
inline XMFLOAT3 Add(XMFLOAT3 a,XMFLOAT3 b){return {a.x+b.x,a.y+b.y,a.z+b.z};}
inline XMFLOAT3 Sub(XMFLOAT3 a,XMFLOAT3 b){return {a.x-b.x,a.y-b.y,a.z-b.z};}
inline XMFLOAT3 Scale(XMFLOAT3 a,float b){return {a.x*b,a.y*b,a.z*b};}
inline float Dot(XMFLOAT3 a,XMFLOAT3 b){return a.x*b.x+a.y*b.y+a.z*b.z;}
inline float Length(XMFLOAT3 a){return std::sqrt(Dot(a,a));}
inline XMFLOAT3 Unit(XMFLOAT3 a){return Scale(a,1.0f/(std::max)(Length(a),1e-6f));}
struct Vertex { XMFLOAT3 position,normal; XMFLOAT2 uv,uv1{}; };
enum class CanopyPartKind : uint8_t { Trunk, Root, Branch, Twig, Needles, Leaves };
struct CanopyPart {
    CanopyPartKind kind{};
    uint32_t sides{};
    // The final ring sample is at 2*pi, not a wrapped copy of sample zero.
    std::vector<XMFLOAT2> ring;
};
struct CanopyPartPlacement {
    uint32_t part{};
    XMFLOAT3 root{},tip{},transverse{};
    float radius0{},radius1{};
    // The placement ordinal is its stable assembly-local identity.
    // Parent ordinals precede children and never depend on GPU LOD routes.
    uint32_t parent{Invalid};
};
struct CanopyAssembly {
    uint32_t species{},variation{},seed{};
    float rigidity{1.f};
    std::vector<CanopyPartPlacement> placements;
    std::array<uint32_t,2> meshes{Invalid,Invalid};
    std::array<uint32_t,2> materials{Invalid,Invalid};
};
struct CanopySpecies {
    std::vector<uint32_t> assemblies;
};
struct CanopyLibrary {
    std::vector<CanopyPart> parts;
    std::array<CanopySpecies,3> species;
    std::vector<CanopyAssembly> assemblies;
};
}
