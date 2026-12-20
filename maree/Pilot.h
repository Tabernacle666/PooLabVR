#pragma once
#include "Encounter.h"

namespace OASIS::Maree {
struct Input {
    V aim{}, dir{0, 0, -1}, head{}, look{0, 0, -1};
    float lx{}, ly{}, rx{}, ry{}, grip{}, lift{};
    bool trigger{}, a{}, b{}, x{}, y{}, focus{};
};
struct Pilot {
    V feet{}, ship{0, -20, 0}, velocity{};
    float pitch{}, yaw{}, roll{}, walkYaw{}, energy = 100, hull = 100, heat{}, oxygen = 100;
    bool assist = true, level = true;
    int fragments{}, kills{};
    double nextShot{}, nextHit{};
    static constexpr float rail = 11;
    struct Machine {
        V p;
        int hp;
        bool turbine;
    };
    std::vector<Machine> mine;
    static constexpr float spacing = 54;
    static constexpr int stations = 2048;
    static constexpr float length = spacing * stations;
    static V tunnel(float z) {
        float h = smooth(-z / 120);
        return {h * (13 * std::sin(z * .007f) + 4 * std::sin(z * .018f)),
                -20 - h * (17 + 16 * std::sin(z * .006f) + 3 * std::cos(z * .014f)), z};
    }
    explicit Pilot(World& w) {
        feet = w.beach();
        walkYaw = 1.25f;
        for (int i = 0; i < stations; i++) {
            float z = -spacing * (i + .5f);
            auto o = tunnel(z);
            auto axis = polar(i * 2.4f + pi * .5f, 5 + 2 * rnd(w.seed + i));
            mine.push_back({o + V{axis.x, axis.z, 0}, 100, true});
            mine.push_back({tunnel(z + 12) + V{-6 + 9 * rnd(w.seed + i), -2 + 6 * rnd(w.seed + 17 * i), 0}, 55, false});
        }
    }
    Q attitude() const { return view(yaw, pitch, roll); }
    V eye() const { return feet + up * 1.62f; }
    void walk(World& w, const Input& in, float dt) {
        walkYaw -= in.rx * 1.5f * dt;
        V forward = view(walkYaw).turn(in.look).flat().unit();
        V next = feet + (forward * in.ly + cross(forward, up) * in.lx) * (dt * (in.a ? 7 : 3.3f));
        float floor = w.height(next.x, next.z);
        bool diving = floor + 1.9f < w.sea();
        float target = diving && in.grip < .4f ? w.sea() - 1 : floor;
        if (std::hypot(next.x, next.z) > 174) {
            next = feet;
            target = feet.y;
        }
        int id = w.occupied[tile(next)];
        if (w.live(id)) {
            auto& b = w.units[id];
            float d = dist(next, b.p);
            if (d < (b.k == Ore ? 1.5f : 2.65f)) {
                if (in.lift > .4f || feet.y > b.p.y + 4)
                    target = b.p.y + 5.5f;
                else
                    next = feet;
            }
        }
        next.y = feet.y + std::clamp(target - feet.y, -dt * 6, dt * (in.lift > .4f ? 4 : 2));
        feet = next;
        oxygen = std::clamp(oxygen + dt * (eye().y < w.sea() ? -4.f : 14.f), 0.f, 100.f);
        if (oxygen <= 0) {
            feet.y = w.sea() - .65f;
            oxygen = 20;
        }
        for (auto& b : w.units)
            if (b.k == Relic && dist(feet, b.p) < 8 && in.trigger && b.charge < 1) {
                b.charge = 1;
                fragments++;
                w.effects.push_back({b.p, b.p + up * 60, w.visual, 4, 3, 0});
                if (fragments == 3) w.forced = w.sky + 180;
            }
    }
    V position(int i, double time) const {
        auto& m = mine[i];
        float t = float(time) + i;
        return m.turbine ? m.p : m.p + V{3 * std::sin(t), 2 * std::sin(t * 1.7f), 3 * std::cos(.5f * t)};
    }
    void fly(World& w, const Input& in, float dt) {
        if (in.b) {
            roll -= dt * in.rx * 1.9f;
        } else {
            yaw -= dt * in.rx * 1.65f;
            pitch += dt * in.ry * 1.3f;
            if (level) roll *= std::exp(-dt * 2);
        }
        V drive = attitude().turn({in.lx, in.lift - in.grip, -in.ly});
        float boost = in.a && energy > 5 ? 3.f : 1.f;
        energy = std::clamp(energy + dt * (boost > 1 ? -18.f : 7.f), 0.f, 100.f);
        velocity = velocity * std::exp(-dt * (assist ? 1.75f : .16f)) + drive * (dt * 39 * boost);
        if (velocity.len() > 92) velocity = velocity.unit() * 92;
        V next = ship + velocity * dt;
        bool contact = false;
        auto wall = [&](float& coord, float& v, float a, float b) {
            if (coord < a || coord > b) {
                coord = std::clamp(coord, a, b);
                v *= -.36f;
                contact = true;
            }
        };
        wall(next.z, velocity.z, -length, 15);
        auto o = tunnel(next.z);
        wall(next.x, velocity.x, o.x - rail, o.x + rail);
        wall(next.y, velocity.y, o.y - rail, o.y + rail);
        bool fire = in.trigger && w.sky >= nextShot && heat < 90;
        V start = ship + attitude().turn({.33f, -.26f, -1.2f}), dir = attitude().turn(in.dir);
        V end = start + dir * 160;
        int hit = -1;
        int station = int(-ship.z / spacing);
        for (int i = std::max(0, (station - 4) * 2); i < std::min(int(mine.size()), (station + 5) * 2); i++) {
            auto& m = mine[i];
            if (m.hp <= 0) continue;
            V p = position(i, w.sky);
            float r = m.turbine ? 6.f : 1.35f;
            if (m.turbine && std::abs(next.z - p.z) < 1.8f && (V{next.x, next.y, p.z} - p).len() < r + .7f) {
                next = ship;
                velocity = velocity * (-.35f);
                contact = true;
            }
            if (!m.turbine && (p - ship).len() < 38 && w.sky >= nextHit) {
                hull -= 5;
                nextHit = w.sky + 1.6;
                w.effects.push_back({p, ship + up * .38f, w.visual, .25f, 0, 1});
            }
            if (fire) {
                float t = dot(p - start, dir);
                if (t > 0 && t < (end - start).len() && (start + dir * t - p).len() < r) {
                    hit = i;
                    end = start + dir * t;
                }
            }
        }
        if (contact && w.sky >= nextHit) {
            hull -= 8;
            nextHit = w.sky + 1;
        }
        if (fire) {
            heat += 18;
            nextShot = w.sky + .15;
            w.effects.push_back({start, end, w.visual, .11f, 0, 0});
            if (hit >= 0) {
                auto& m = mine[hit];
                m.hp -= 30;
                w.effects.push_back({end, {}, w.visual, .66f, 1, 1});
                if (m.hp <= 0) {
                    kills++;
                    hull = std::min(100.f, hull + 9);
                    w.grid[0].credits += 20;
                    w.effects.push_back({m.p, m.p + up * 8, w.visual, 5, 5, 1});
                }
            }
        }
        heat = std::max(0.f, heat - 42 * dt);
        ship = next;
        if (hull <= 0) {
            ship = tunnel(-std::floor(std::abs(ship.z) / 1080) * 1080);
            velocity = {};
            pitch = yaw = roll = 0;
            hull = 100;
        }
    }
};
}
