#pragma once
#include "World.h"

namespace OASIS::Maree {
struct Seat {
    V point{}, offset{};
    Q inverse{}, relative{};
    bool initialized{}, ready{}, held{}, pending{};
    double due{}, flash{};
    int cue{};
    static Q middle(Q a, Q b) {
        float sign = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w < 0 ? -1.f : 1.f;
        Q q{a.x + b.x * sign, a.y + b.y * sign, a.z + b.z * sign, a.w + b.w * sign};
        float r = 1 / std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
        return {q.x * r, q.y * r, q.z * r, q.w * r};
    }
    V position(V raw) const { return inverse.turn(raw - point); }
    void suspend() {
        if (due) pending = true;
        due = flash = 0;
        cue = 0;
    }
    bool track(double now, bool active, bool press, V center, Q pose) {
        if (!initialized) {
            point = center;
            inverse = pose.inv();
            initialized = true;
        }
        bool snap = false;
        if (!active) {
            suspend();
        } else {
            if (!ready || pending || (press && !held)) {
                pending = false;
                due = now + 3.;
                flash = 0;
                ready = true;
            }
            if (due && now >= due) {
                point = center;
                inverse = pose.inv();
                snap = true;
                due = 0;
                flash = now + .65;
            }
            cue = due ? std::clamp(int(std::ceil(due - now)), 1, 3) : now < flash ? 4 : 0;
        }
        held = press;
        offset = position(center);
        relative = inverse * pose;
        return snap;
    }
};
}
