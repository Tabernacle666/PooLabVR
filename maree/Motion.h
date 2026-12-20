#pragma once
#include "World.h"

namespace OASIS::Maree {
struct Motion {
    struct Sample {
        double due{};
        V p{};
        float spin{};
        int order = -1;
        double start{};
        int rate{};
        bool selected{}, moving{};
    };
    std::vector<Sample> samples;
    static float frequency(V relative, V forward, float speed, float scale, float causal, float ceiling = 72) {
        const float d = std::max(.05f, relative.len());
        const float f = smooth((dot(forward, relative) * (1 / d) + .12f) / .7f);
        const float proximity = 1 / (1 + d / (10 * scale));
        const float angular = sat(speed * 3 / d);
        float need = 1 - (1 - proximity) * (1 - angular) * (1 - sat(causal));
        return f * (24 + (ceiling - 24) * need) + (1 - f) * (1 + 23 * sat(causal));
    }
    const Sample& pose(const Unit& u, V eye, V forward, float scale, double clock, double time, int ceiling = 72) {
        if (samples.size() <= size_t(u.id)) samples.resize(u.id + 1);
        auto& s = samples[u.id];
        if (!u.moving) {
            s = {clock, u.p, u.travel / .67f, u.order};
            return s;
        }
        // Re-evaluate the projected rate on a new leg, selection or knob change.
        // Limit off-screen pose age so turning the head never reveals a long stale leg.
        if (s.moving && s.order == u.order && s.start == u.start && s.selected == u.selected &&
            s.rate == ceiling && clock + .00001 < s.due && time < u.arrival) return s;
        const auto p = u.pos(time);
        float dt = float(u.arrival - u.start);
        float speed = u.moving && dt > 0 ? dist(u.from, u.leg) / dt : 0;
        float causal = u.selected ? 1.f : u.target >= 0 ? .7f : 0.f;
        float rate = frequency(p - eye, forward, speed, scale, causal, float(ceiling));
        rate = std::clamp(std::max(rate, speed / .45f), 12.f, float(ceiling));
        double period = 1. / rate;
        double next = s.rate == ceiling && s.moving && s.start == u.start && s.order == u.order &&
                      s.selected == u.selected ? std::clamp(s.due, clock - .5 * period, clock) : clock;
        s = {next + period, p, (u.travel + dist(u.from, p)) / .67f, u.order, u.start, ceiling, u.selected, true};
        return s;
    }
};
}
