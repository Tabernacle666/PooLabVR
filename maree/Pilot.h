#pragma once
#include "Encounter.h"

namespace OASIS::Maree {
struct Input {
    V aim{}, dir{0, 0, -1}, head{}, look{0, 0, -1};
    float lx{}, ly{}, rx{}, ry{}, grip{}, lift{}, bank{};
    bool trigger{}, a{}, b{}, x{}, y{}, focus{};
    float gas{};
};
struct Pilot {
    V feet{}, ship{}, velocity{}, surface{}, depth{0, -20, 0};
    bool below{}, landing{};
    V port() const { return below ? surface : ship; }
    static V gate(const World& w) { return w.ground({-24, 0, 12}) + up * 9; }
    bool atGate(const World& w) const { return (ship - gate(w)).len() < 10; }
    bool nearShip() const { return (eye() - port()).len() <= 6; }
    static float floorAt(const World& w, V p) { return std::max(w.sea(), w.height(p.x, p.z)) + 1.6f; }
    static bool clearPad(const World& w, V p) {
        if (!inside(p) || w.height(p.x, p.z) < -.35f) return false;
        for (int i = 0; i < 8; i++) {
            auto q = p + polar(i * pi * .25f, 2.2f);
            if (std::abs(w.height(q.x, q.z) - w.height(p.x, p.z)) > 1.4f) return false;
        }
        return w.nearest(p, 4, [](auto& a) { return a.building() || a.k == Relic || a.k == Ore; }) < 0;
    }
    static V landingSite(const World& w, V pos) {
        for (int i = 0; i < 320; i++) {
            auto a = pos + polar(2.4f * i, 1.95f * std::sqrt(float(i)));
            if (clearPad(w, a)) return w.ground(a) + up * 1.6f;
        }
        return {};
    }
    void stop() {
        velocity = {};
        roll = pitch = 0;
        landing = false;
    }
    void liftGate(World& w) {
        if (below) {
            depth = ship;
            ship = surface;
        } else {
            surface = ship;
            ship = depth;
        }
        below = !below;
        stop();
        yaw = 0;
        w.effects.clear();
        w.effects.push_back({ship, {}, w.visual, .7f, 2, 0});
    }
    void park(World& w) {
        if (below) liftGate(w);
        auto pad = landingSite(w, ship.flat());
        if (pad.sq() == 0) pad = landingSite(w, {-24, 0, 48});
        if (pad.sq() > 0) ship = pad;
        stop();
    }
    void dismount(const World& w) {
        for (int i = 0; i < 16; i++) {
            auto spot = ship + polar(yaw + (i + 2) * pi / 8, 5.1f);
            if (inside(spot) && w.occupied[tile(spot)] < 0 && w.height(spot.x, spot.z) >= w.sea() &&
                std::abs(ship.y - w.height(spot.x, spot.z) - 1.62f) < 2.7f) {
                feet = w.ground(spot);
                walkYaw = yaw + (i + 2) * pi / 8;
                return;
            }
        }
        feet = w.ground(ship);
        walkYaw = yaw;
    }
    bool requestLanding(World& w) {
        if (below || atGate(w)) {
            liftGate(w);
            return false;
        }
        if (landing) {
            landing = false;
            return false;
        }
        auto pad = landingSite(w, ship.flat());
        if (pad.sq() == 0) {
            w.note("PAS DE SOL STABLE / REJOINDRE LA COTE");
            return false;
        }
        targetPad = pad;
        landing = true;
        return true;
    }
    V targetPad{};
    bool descend(World& w, float dt) {
        auto dir = targetPad - ship;
        if (!clearPad(w, targetPad)) {
            landing = false;
            velocity = {};
            return false;
        }
        if (dir.len() < .21f) {
            ship = targetPad;
            stop();
            dismount(w);
            return true;
        }
        float k = std::min(1.f, dt * 4);
        pitch *= 1 - k;
        roll *= 1 - k;
        velocity = dir.unit() * std::min(28.f, dir.len() * 3);
        ship = ship + velocity * dt;
        ship.y = std::max(ship.y, floorAt(w, ship));
        return false;
    }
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
        ship = landingSite(w, {-24, 0, 48});
        dismount(w);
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
        if (!inside(next)) {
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
            if (b.alive() && b.k == Relic && dist(feet, b.p) < 8 && in.trigger && b.charge < 1) {
                b.charge = 1;
                if (w.relay(b)) {
                    w.grid[0].credits += 180;
                    w.power(0);
                    w.note("RELAIS / 25 MW / 180 MIN");
                } else
                    fragments++;
                w.effects.push_back({b.p, b.p + up * 60, w.visual, 4, 3, 0});
                if (!w.relay(b) && fragments == 3) w.forced = std::max(w.forced, w.sky + 180);
            }
    }
    V position(int i, double time) const {
        auto& m = mine[i];
        float t = float(time) + i;
        return m.turbine ? m.p : m.p + V{3 * std::sin(t), 2 * std::sin(t * 1.7f), 3 * std::cos(.5f * t)};
    }
    void pulse(World& w, V start, V dir) {
        V end = start + dir * 210;
        for (float t = 1; t < 210; t += 1) {
            V v = start + dir * t;
            if (v.y < w.height(v.x, v.z)) {
                end = v;
                break;
            }
        }
        int id = -1;
        for (auto& a : w.units)
            if (a.alive() && (a.side == 1 || a.k == Ore || a.k == Wreck || a.side == 0)) {
                V p = a.pos(w.time) + up * (a.building() ? 2.5f : 1.1f);
                float t = dot(p - start, dir);
                if (t > 0 && t < (end - start).len() && (start + dir * t - p).len() < (a.building() ? 3.2f : 1.9f)) {
                    id = a.id;
                    end = start + dir * t;
                }
            }
        heat += 18;
        nextShot = w.sky + .15;
        w.effects.push_back({start, end, w.visual, .11f, 0, 0});
        if (id < 0 || w.units[id].side == 0) return;
        auto& a = w.units[id];
        if (a.side == 2) w.grid[0].credits += int(std::min(a.hp, 15.f));
        w.damage(id, a.side == 2 ? 15.f : 27.f, 0);
        if (!a.alive() && a.side == 1) kills++;
        w.effects.push_back({end, {}, w.visual, .56f, 1, 1});
    }
    void fly(World& w, const Input& in, float dt) {
        if (in.bank > .45f) {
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
        if (!below) {
            wall(next.x, velocity.x, -extent, extent);
            wall(next.z, velocity.z, -extent, extent);
            float floor = floorAt(w, next);
            if (next.y < floor) {
                contact |= velocity.y < -9;
                next.y = floor;
                velocity.y = std::max(velocity.y, 0.f);
            }
            wall(next.y, velocity.y, floor, 650);
            int block = w.occupied[tile(next)];
            if (w.live(block)) {
                auto& a = w.units[block];
                if (next.y < a.p.y + (a.k == Ore ? 3 : 7) && dist(next, a.p) < (a.k == Ore ? 2 : 3)) {
                    next = ship;
                    velocity = velocity * (-.36f);
                    contact = true;
                }
            }
            if (w.sky >= nextHit) {
                int threat = w.nearest(ship, 65, [&](auto& a) {
                    return a.side == 1 && a.active && a.weapon() && (a.p - ship).len() < spec[a.k].range * 1.5f;
                });
                if (threat >= 0 || contact) {
                    hull -= contact ? 8 : 5;
                    nextHit = w.sky + 1.2;
                    if (threat >= 0)
                        w.effects.push_back({w.units[threat].p + up * 2, ship + up * .25f, w.visual, .28f, 0, 1});
                }
            }
            if (in.trigger && w.sky >= nextShot && heat < 90)
                pulse(w, ship + attitude().turn({.33f, -.26f, -1.2f}), attitude().turn(in.dir));
            heat = std::max(0.f, heat - 42 * dt);
            ship = next;
            if (hull <= 0) {
                ship = landingSite(w, {-24, 0, 48});
                stop();
                yaw = 0;
                hull = 100;
            }
            return;
        }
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
