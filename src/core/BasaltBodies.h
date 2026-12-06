#pragma once
#include "Core.h"
#include <optional>
#include <span>
#include <unordered_map>

namespace OASIS {
// Poses and convex contact proxies are CPU-side. No cut triangles cross
// this interface. ID is the persistent fragment ID, not the PTLAS slot.
class BasaltBodies {
public:
    struct Fragment {
        uint64_t id{};
        Pose pose;
        XMFLOAT3 center{}, halfExtent{};
        float mass{};
        bool anchored{};
    };
    struct Movement {
        uint64_t id{};
        Pose pose;
        bool awake{};
    };

    bool Insert(const Fragment&);
    void Step(double timestamp, uint64_t trackingRevision, std::optional<XMFLOAT3> palm);
    std::span<const Movement> Movements() const { return movements_; }
    size_t Count() const { return bodies_.size(); }
    size_t AwakeCount() const { return awake_.size(); }

private:
    struct Cell {
        int x{}, z{};
        bool operator==(const Cell&) const = default;
    };
    struct CellHash {
        size_t operator()(Cell cell) const {
            return size_t(uint32_t(cell.x)) * size_t(0x9e3779b1u) ^ uint32_t(cell.z);
        }
    };
    struct Body {
        Fragment fragment;
        XMFLOAT3 linear{}, angular{}, inverseInertia{};
        float radius{}, quietTime{};
        uint32_t awakeIndex{Invalid};
        Cell low{}, high{};
        bool dirty{}, supported{};
    };
    struct Contact {
        XMFLOAT3 position, normal;
        float fraction{};
    };
    std::vector<Body> bodies_;
    std::vector<uint32_t> awake_, dirty_, nearby_;
    std::vector<Movement> movements_;
    std::unordered_map<uint64_t,uint32_t> ids_;
    std::unordered_map<Cell,std::vector<uint32_t>,CellHash> cells_;
    std::optional<XMFLOAT3> previousPalm_;
    double previousTime_{}, accumulator_{};
    uint64_t trackingRevision_{};

    static Cell CellAt(XMFLOAT3);
    void Index(uint32_t,bool initial);
    void Query(XMFLOAT3 low,XMFLOAT3 high);
    void Activate(uint32_t);
    void MarkChanged(uint32_t);
    void Integrate(float);
    void SolveContacts();
    void Settle(float);
    void Push(XMFLOAT3 from,XMFLOAT3 to,float dt);
    static std::optional<Contact> Sweep(const Fragment&,XMFLOAT3 from,XMFLOAT3 to,float radius);
    static float Response(const Body&,XMFLOAT3 arm,XMFLOAT3 normal);
    static void ApplyImpulse(Body&,XMFLOAT3 arm,XMFLOAT3 impulse);
};
}
