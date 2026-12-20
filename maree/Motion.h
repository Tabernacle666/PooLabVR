#pragma once
#include "World.h"

namespace OASIS::Maree {
struct Motion {
    struct Sample {
        double due{};
        V p{};
        float spin{};
        int order = -1;
    };
    std::vector<Sample> samples;
    static float frequency(V relative, V forward, float speed, float scale, float causal) {
        const float d = std::max(.05f, relative.len());
        const float f = smooth((dot(forward, relative) * (1 / d) + .12f) / .7f);
        const float proximity = 1 / (1 + d / (10 * scale));
        const float angular = sat(speed * 3 / d);
        float need = 1 - (1 - proximity) * (1 - angular) * (1 - sat(causal));
        return f * (24 + 48 * need) + (1 - f) * (1 + 23 * sat(causal));
    }
    const Sample& pose(const Unit& u, V eye, V forward, float scale, double clock, double time) {
        if (samples.size() <= size_t(u.id)) samples.resize(u.id + 1);
        auto& s = samples[u.id];
        const auto p = u.pos(time);
        float dt = float(u.arrival - u.start);
        float speed = u.moving && dt > 0 ? dist(u.from, u.leg) / dt : 0;
        float causal = u.selected ? 1.f : u.target >= 0 ? .7f : 0.f;
        float rate = frequency(p - eye, forward, speed, scale, causal);
        if (!u.moving || s.order != u.order || clock >= s.due || rate > 55 || dist(s.p, p) > .45f) {
            s = {clock + 1. / rate, p, (u.travel + (u.moving ? dist(u.from, p) : 0.f)) / .67f, u.order};
        }
        return s;
    }
};
}
