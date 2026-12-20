#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <deque>
#include <limits>
#include <map>
#include <numbers>
#include <string>
#include <vector>

namespace OASIS::Maree {
constexpr float pi = std::numbers::pi_v<float>, tau = pi * 2;
inline float sat(float x) {
    return std::clamp(x, 0.f, 1.f);
}
inline float smooth(float x) {
    x = sat(x);
    return x * x * (3 - 2 * x);
}
inline uint32_t hash(uint32_t n) {
    n ^= n >> 16;
    n *= 0x7feb352du;
    n ^= n >> 15;
    n *= 0x846ca68bu;
    return n ^ (n >> 16);
}
inline float rnd(uint32_t n) {
    return (hash(n) >> 8) * (1.f / 16777216);
}
struct V {
    float x{}, y{}, z{};
    V operator+(V a) const { return {x + a.x, y + a.y, z + a.z}; }
    V operator-(V a) const { return {x - a.x, y - a.y, z - a.z}; }
    V operator*(float f) const { return {x * f, y * f, z * f}; }
    V flat() const { return {x, 0, z}; }
    float sq() const { return x * x + y * y + z * z; }
    float len() const { return std::sqrt(sq()); }
    V unit() const { return *this * (1 / std::max(len(), 1.e-7f)); }
};
constexpr V up{0, 1, 0};
inline float dot(V a, V b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
inline V cross(V a, V b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
inline float dist(V a, V b) {
    return (a - b).flat().len();
}
inline V mix(V a, V b, float t) {
    return a + (b - a) * t;
}
inline V polar(float a, float r = 1) {
    return {r * std::sin(a), 0, r * std::cos(a)};
}
struct Q {
    float x{}, y{}, z{}, w = 1;
    V turn(V v) const {
        V u{x, y, z};
        return v + cross(u, cross(u, v) + v * w) * 2;
    }
    Q inv() const { return {-x, -y, -z, w}; }
    Q operator*(Q b) const {
        return {w * b.x + x * b.w + y * b.z - z * b.y, w * b.y + y * b.w + z * b.x - x * b.z,
                w * b.z + z * b.w + x * b.y - y * b.x, w * b.w - x * b.x - y * b.y - z * b.z};
    }
};
inline Q axis(V v, float a) {
    v = v * std::sin(a * .5f);
    return {v.x, v.y, v.z, std::cos(a * .5f)};
}
inline Q view(float yaw, float pitch = 0, float bank = 0) {
    return axis(up, yaw) * axis({1, 0, 0}, pitch) * axis({0, 0, 1}, bank);
}
constexpr int edge = 220, width = edge * 2 + 1, area = width * width;
constexpr float step = 6, extent = edge * step;
inline int tile(int x, int z) {
    return (z + edge) * width + x + edge;
}
inline int tile(V p) {
    return tile(std::clamp(int(std::round(p.x / step)), -edge, edge),
                std::clamp(int(std::round(p.z / step)), -edge, edge));
}
inline V center(int c) {
    return {(c % width - edge) * step, 0, (c / width - edge) * step};
}
inline bool inside(V p) {
    return std::max(std::abs(p.x), std::abs(p.z)) <= extent;
}
enum Mode { Strategy, Walk, Flight, Tactics };
enum Kind {
    Base,
    Reactor,
    Refinery,
    Barracks,
    Works,
    Turret,
    Shield,
    Hangar,
    Battery,
    Truck,
    Guard,
    Tank,
    Howitzer,
    Drone,
    Ore,
    Relic,
    Wreck,
    Crab,
    Terrain,
    Rock,
    Arch,
    Fan,
    Wheel,
    Orb,
    Ring,
    Beam,
    Shell,
    Fish,
    Rotor,
    Ship,
    Wall,
    Tube
};
struct Spec {
    const char* name;
    int cost, hp, watts;
    float range, damage, period;
};
constexpr Spec spec[]{{"QG", 0, 1350, 45, 24, 11, 1.1f},
                      {"CENTRALE", 160, 390, 65},
                      {"RAFFINERIE", 220, 550, -14},
                      {"CASERNE", 125, 330, -6},
                      {"USINE", 245, 570, -12},
                      {"TOUR", 120, 300, -9, 38, 22, .94f},
                      {"DOME", 180, 270, -18},
                      {"HANGAR", 290, 450, -14},
                      {"ACCU", 95, 230, 0},
                      {"BENNE", 95, 170, 0},
                      {"GARDE", 45, 70, 0, 18, 10, .64f},
                      {"BLINDE", 155, 255, 0, 26, 34, 1.55f},
                      {"MORTIER", 185, 115, 0, 53, 68, 3.6f},
                      {"DRONE", 130, 90, 0, 26, 9, .4f},
                      {"FILON", 0, 2000},
                      {"TEMPLE", 0, 800},
                      {"EPAVE", 0, 110},
                      {"FAUCHEUR", 0, 105, 0, 9, 15, 1}};
inline Kind producer(Kind k) {
    return k == Guard ? Barracks : k == Drone ? Hangar : k == Truck ? Refinery : Works;
}
struct Unit {
    Kind k{};
    int side{}, id{};
    V p{}, goal{}, leg{}, from{};
    float hp{}, yaw{}, travel{}, load{}, charge{}, progress = 1;
    double start{}, arrival{}, ready{}, think{}, finish{};
    int target = -1, order = -1, link = -1, group{};
    bool active = true, selected{}, moving{}, attackMove{}, hold{};
    std::deque<Kind> queue;
    bool alive() const { return hp > 0; }
    bool building() const { return k < Truck; }
    bool mobile() const { return (k >= Truck && k <= Drone) || k == Crab; }
    bool weapon() const { return spec[k].range > 0; }
    V pos(double time) const {
        if (!moving || arrival <= start) return p;
        return mix(from, leg, sat(float((time - start) / (arrival - start))));
    }
};
struct Effect {
    V a, b;
    double born;
    float life;
    int type, side;
    float age(double t) const { return sat(float((t - born) / life)); }
};
struct Shot {
    V from, to;
    int side;
    float damage;
    double launch, impact;
    Kind k;
};
struct Grid {
    int credits = 850, supply{}, load{};
    float reserve{};
};
struct World {
    uint32_t seed, geology;
    float relief;
    std::deque<Unit> units;
    std::vector<Shot> shots;
    std::vector<Effect> effects;
    std::vector<int> occupied = std::vector<int>(area, -1);
    std::vector<float> bed;
    float altitude(int c) const { return bed[c] * relief; }
    struct Flood {
        std::vector<int8_t> direction = std::vector<int8_t>(area, -1);
        std::deque<int> frontier;
        float low = -1e6f, high = 1e6f;
    };
    mutable std::map<int, Flood> routes;
    void invalidate() { routes.clear(); }
    void animate(double dt) {
        visual += dt;
        std::erase_if(effects, [&](auto& e) { return e.age(visual) >= 1; });
    }
    Grid grid[2];
    int hq[2]{}, win = -1, raid = 0;
    double visual{}, sky{}, time{}, nextRaid = 75, nextIndustry = 5, forced = -1;
    std::string message;
    double expiry{};
    float phase() const { return float(std::fmod(sky + 45., 180.) / 180.); }
    float eclipse() const { return sky < forced ? 1 : smooth((.19f - std::abs(phase() - .5f)) / .115f); }
    float sea() const { return -.48f - 5.5f * eclipse(); }
    float river(float z) const { return 12 * std::sin(z * .047f + float(geology % 701)); }
    V beach() const { return ground({river(32) + 15.3f, 0, 32}); }
    float height(float x, float z) const { return relief * bedrock(x, z); }
    float bedrock(float x, float z) const {
        float s = float(geology % 701);
        float d = std::hypot(x, z);
        float swell = std::sin(.052f * x + s) * std::cos(.071f * z - s);
        float ridge = std::abs(x - river(z));
        float trench = 5 * smooth((16 - ridge) / 10) * smooth((std::abs(z) - 11) / 9) * smooth((115 - std::abs(z)) / 20);
        trench *= smooth((std::abs(x) - 11) / 5) + smooth((55 - std::abs(z)) / 12) * (1 - smooth((std::abs(x) - 11) / 5));
        trench *= smooth((std::hypot(std::abs(x) - 36.f, std::abs(z) - 60.f) - 27.f) / 9.f);
        float coast = smooth((d - 112 + 8 * swell) / 36);
        float basin = .25f + .34f * swell + .15f * std::sin(.085f * z + .074f * x) - trench;
        if (d <= 104) return basin;
        float links = smooth((15 - std::min(std::abs(x), std::abs(z))) / 10);
        float rift = std::sin(x * .0061f + s) + std::cos(z * .009f + s * .21f) + .45f * std::sin((x - z) * .013f);
        float fold = std::abs(std::sin(x * .021f + .75f * std::cos(z * .012f)) * std::cos(.017f * z + s));
        float shelf = smooth((d - 150) / 114);
        float peaks = smooth((rift - .22f) * .66f);
        float high = 5.5f + 11 * rift + peaks * (19 + 32 * fold) + 3.4f * fold;
        float shore = smooth((std::max(std::abs(x), std::abs(z)) - extent) / 85);
        float land = basin + coast * (1 - links) * (-8 + 8 * shelf) + shelf * (high + links * std::max(0.f, 3 - high));
        return land - (land + 20) * shore;
    }
    V ground(V p) const { return {p.x, height(p.x, p.z), p.z}; }
    V site(int c) const { return ground(center(c)); }
    void note(std::string s) {
        message = std::move(s);
        expiry = visual + 3;
    }
    bool live(int id) const { return id >= 0 && id < int(units.size()) && units[id].alive(); }
    int spawn(Kind k, int side, V p) {
        Unit u;
        u.id = int(units.size());
        u.k = k;
        u.side = side;
        u.p = ground(p);
        u.goal = u.p;
        u.hp = float(spec[k].hp);
        u.charge = k == Shield ? 260 : 0;
        u.yaw = side == 0 ? pi : 0;
        if (k == Drone) u.p.y += 7;
        if (u.building() || k == Ore || k == Relic) {
            occupied[tile(p)] = u.id;
            invalidate();
        }
        units.push_back(u);
        return u.id;
    }
    explicit World(uint32_t value = 1993) : World(value, value) {}
    World(uint32_t value, uint32_t root, std::vector<float> base = {})
        : seed(value), geology(root), relief(value == root ? 1.f : .54f + .46f * rnd(value + 182)), bed(std::move(base)) {

        if (bed.empty()) {
            bed.reserve(area);
            for (int c = 0; c < area; c++) {
                V p = center(c);
                bed.push_back(bedrock(p.x, p.z));
            }
        }
        for (int side : {0, 1}) {
            float sign = side ? -1.f : 1.f;
            auto add = [&](Kind k, int x, int z) { return spawn(k, side, {sign * x * step, 0, sign * z * step}); };
            hq[side] = add(Base, -6, 10);
            add(Reactor, -9, 10);
            add(Refinery, -3, 10);
            add(Barracks, -8, 12);
            add(Turret, -5, 7);
            add(Truck, -3, 9);
            add(Guard, -7, 8);
            add(Guard, -6, 8);
            add(Tank, -8, 8);
            if (side) {
                add(Works, -9, 12);
                add(Shield, -6, 12);
            }
            spawn(Ore, 2, center(tile({-4 * step * sign, 0, 14 * step * sign})));
            spawn(Ore, 2, center(tile({-10 * step * sign, 0, 6 * step * sign})));
        }
        for (int i = 0; i < 50; i++) {
            int old = int(rnd(seed + 2 * i) * 2025);
            int c = tile(old % 45 - 22, old / 45 - 22);
            if (occupied[c] < 0 && site(c).y > -.2f && dist(center(c), units[hq[0]].p) > 30 &&
                dist(center(c), units[hq[1]].p) > 30)
                spawn(Ore, 2, center(c));
        }
        for (auto p : {V{-84, 0, 0}, V{84, 0, 0}, V{0, 0, 0}}) {
            if (int id = occupied[tile(p)]; id >= 0) units[id].hp = 0;
            spawn(Relic, 2, p);
        }
        archipelago();
        power(0);
        invalidate();
    }
    void reset(uint32_t value) { *this = World(value, geology, std::move(bed)); }
    void archipelago() {
        for (int sector = 0; sector < 24; sector++) {
            for (int trial = 0; trial < 80 + area; trial++) {
                unsigned key = seed + 331 * sector + trial;
                int c = trial < 80 ? tile(polar((sector % 8 + .22f + .56f * rnd(key)) * tau / 8,
                                                310 + 343 * (sector / 8) + 255 * rnd(key + 9111)))
                                   : (trial - 80 + int(hash(seed + sector) % area)) % area;
                if (trial >= 80 && (center(c).flat().sq() < 300 * 300 || center(c).flat().sq() > 1250 * 1250)) continue;
                if (altitude(c) < 2 || occupied[c] >= 0 ||
                    nearest(center(c), 98, [](auto& a) { return a.k == Relic; }) >= 0)
                    continue;
                spawn(Relic, 2, center(c));
                for (int j = 0; j < 7; j++) {
                    int t = tile(center(c) + polar(2.4f * j + sector, 24 + 30 * rnd(key + 17 * j)));
                    if (altitude(t) > 0 && occupied[t] < 0) spawn(Ore, 2, center(t));
                }
                break;
            }
        }
    }
    static bool relay(const Unit& u) { return u.k == Relic && u.p.flat().sq() > 200 * 200; }
    template <class Test> int nearest(V p, float range, Test test) const {
        int id = -1;
        for (auto& u : units)
            if (u.alive() && test(u)) {
                float d = (p - u.p).flat().sq();
                if (d < range * range) {
                    range = std::sqrt(d);
                    id = u.id;
                }
            }
        return id;
    }
    bool freeCell(int c) const { return occupied[c] < 0 && altitude(c) >= sea(); }
    int route(const Unit& u, V goal) const {
        int a = tile(u.p), b = tile(goal);
        if (a == b || u.k == Drone) return b;
        if (routes.size() >= 96 && !routes.contains(b)) routes.erase(routes.begin());
        float water = sea();
        auto& flow = routes[b];
        if (water <= flow.low || water > flow.high) flow = Flood{};
        auto& next = flow.direction;
        auto& q = flow.frontier;
        if (next[b] < 0) {
            q.push_back(b);
            next[b] = 4;
        }
        constexpr int delta[] = {-width, 1, width, -1};
        while (next[a] < 0 && !q.empty()) {
            int p = q.front();
            q.pop_front();
            for (int i = 0; i < 4; i++) {
                int c = p + delta[i];
                if (c < 0 || c >= area || next[c] >= 0 || std::abs(c % width - p % width) > 1) continue;
                next[c] = int8_t(i);
                if (occupied[c] >= 0) continue;
                if (altitude(c) >= water) {
                    flow.high = std::min(flow.high, altitude(c));
                    q.push_back(c);
                } else
                    flow.low = std::max(flow.low, altitude(c));
            }
        }
        if (next[a] < 0) return a;
        int n = a - delta[next[a]];
        return n == b && !freeCell(n) ? a : n;
    }
    void power(float dt) {
        for (auto& u : units)
            if (u.building()) {
                u.active = false;
                u.link = -1;
            }
        for (int side : {0, 1}) {
            auto& g = grid[side];
            g.load = g.supply = 0;
            auto& root = units[hq[side]];
            if (!root.alive()) continue;
            root.active = true;
            std::vector<int> network{root.id};
            if (!side)
                for (auto& r : units)
                    if (relay(r) && r.alive() && r.charge > 0) {
                        g.supply += 25;
                        network.push_back(r.id);
                    }
            for (size_t i = 0; i < network.size(); i++) {
                auto& a = units[network[i]];
                g.supply += std::max(0, spec[a.k].watts);
                g.load -= std::min(0, spec[a.k].watts);
                for (auto& b : units)
                    if (b.alive() && b.side == side && b.building() && !b.active && b.progress >= 1 &&
                        dist(a.p, b.p) <= 27) {
                        b.link = a.id;
                        b.active = true;
                        network.push_back(b.id);
                    }
            }
            float available = float(g.supply - g.load);
            for (int id : network) {
                auto& b = units[id];
                if (b.k == Battery) {
                    float flow = std::clamp(available, -30.f, 30.f);
                    float next = std::clamp(b.charge + flow * dt, 0.f, 1500.f);
                    if (dt > 0) available -= (next - b.charge) / dt;
                    b.charge = next;
                }
            }
            g.reserve = 0;
            for (auto it = network.rbegin(); it != network.rend(); ++it) {
                auto& b = units[*it];
                if (b.k == Battery) g.reserve += b.charge;
                if (available < -.01f && spec[b.k].watts < 0) {
                    b.active = false;
                    available -= spec[b.k].watts;
                }
                if (b.k == Shield && b.active) b.charge = std::min(260.f, b.charge + dt * 8);
            }
        }
    }
    bool canBuild(Kind k, V p, int side = 0) const {
        int c = tile(p);
        return k > Base && k < Truck && inside(p) && grid[side].credits >= spec[k].cost && freeCell(c) &&
               site(c).y > -.28f &&
               nearest(center(c), 27.01f,
                       [&](auto& u) {
                           return (u.building() && u.active && u.side == side) || (!side && relay(u) && u.charge > 0);
                       }) >= 0 &&
               nearest(center(c), 3, [](auto& u) { return u.mobile(); }) < 0;
    }
    bool build(Kind k, V p, int side = 0) {
        if (!canBuild(k, p, side)) {
            if (!side) note("SITE BLOQUE / HORS RESEAU / COUT");
            return false;
        }
        grid[side].credits -= spec[k].cost;
        auto& u = units[spawn(k, side, center(tile(p)))];
        u.progress = 0;
        u.active = false;
        u.finish = time + 6;
        effects.push_back({u.p, u.p + up * 6, visual, 6, 3, side});
        return true;
    }
    bool train(Kind k, int side = 0) {
        int best = -1;
        for (auto& b : units)
            if (b.alive() && b.side == side && b.k == producer(k) && b.active &&
                (best < 0 || b.queue.size() < units[best].queue.size()))
                best = b.id;
        if (best < 0 || grid[side].credits < spec[k].cost) {
            if (!side) note(best < 0 ? std::string("REQUIS ") + spec[producer(k)].name : "MINERAI INSUFFISANT");
            return false;
        }
        auto& b = units[best];
        grid[side].credits -= spec[k].cost;
        b.queue.push_back(k);
        if (b.queue.size() == 1) b.finish = time + spec[k].cost * .045 + 1;
        return true;
    }
    void command(Unit& u, V p, int id = -1, bool attack = true) {
        if (u.moving) u.travel += dist(u.from, u.pos(time));
        u.p = u.pos(time);
        u.moving = false;
        u.order = id;
        u.goal = p;
        u.hold = false;
        u.attackMove = attack;
        u.think = time;
    }
    void damage(int id, float amount, int attacker) {
        if (!live(id)) return;
        auto& u = units[id];
        if (u.side != attacker && u.side < 2) {
            int s =
                nearest(u.p, 16, [&](auto& b) { return b.side == u.side && b.k == Shield && b.active && b.charge > 0; });
            if (s >= 0) {
                float absorbed = std::min(units[s].charge, amount);
                amount -= absorbed;
                units[s].charge -= absorbed;
                effects.push_back({units[s].p, u.p, visual, .47f, 4, u.side});
            }
        }
        u.hp -= amount;
        if (u.hp > 0) return;
        if (occupied[tile(u.p)] == id) {
            occupied[tile(u.p)] = -1;
            invalidate();
        }
        effects.push_back({u.p, u.p + up * 4, visual, 1.8f, 1, u.side});
        if (u.k == Base) win = 1 - u.side;
        if (u.side < 2 && u.k != Guard && u.k != Ore) spawn(Wreck, 2, u.p);
        u.selected = false;
    }
    void shoot(Unit& u, int target) {
        auto& s = spec[u.k];
        auto p = u.p + up * (u.building() ? 4.f : 1.45f);
        V dest = units[target].pos(time) + up * 1.25f;
        u.yaw = std::atan2(dest.x - p.x, dest.z - p.z);
        double travel = dist(p, dest) / (u.k == Howitzer ? 22 : 88);
        shots.push_back({p, dest, u.side, s.damage, time, time + travel, u.k});
        u.ready = time + s.period;
        effects.push_back({p, dest, visual, .13f, 0, u.side});
    }
    void harvest(Unit& u) {
        bool full = u.load >= 100;
        int dest = u.order;
        if (!live(dest) || (full ? units[dest].k != Refinery : units[dest].k != Ore && units[dest].k != Wreck) ||
            (full && !units[dest].active))
            dest = nearest(u.p, 500, [&](auto& b) {
                return full ? (b.k == Refinery && b.side == u.side && b.active)
                            : (b.k == Ore || b.k == Wreck) && b.p.y >= sea();
            });
        if (dest < 0 && u.load > 0 && !full) {
            u.load = 100;
            return;
        }
        if (dest < 0) {
            u.think = time + 1;
            return;
        }
        auto& b = units[dest];
        u.order = dest;
        u.goal = b.p;
        if (dist(u.p, b.p) > step * 1.1f) return;
        if (full) {
            grid[u.side].credits += int(u.charge);
            u.load = u.charge = 0;
            u.order = -1;
            u.think = time + 1;
            effects.push_back({u.p + up * 2, b.p + up * 3, visual, 1, 3, u.side});
        } else {
            float n = std::min({20.f, 100 - u.load, b.hp});
            b.hp -= n;
            u.load += n;
            u.charge += n;
            if (!b.alive() && occupied[tile(b.p)] == dest) {
                occupied[tile(b.p)] = -1;
                invalidate();
            }
            if (!b.alive() || u.load >= 100) u.order = -1;
            u.think = time + .48;
            effects.push_back({b.p + up * 2, u.p + up * 2, visual, .48f, 3, u.side});
        }
        u.goal = u.p;
    }
    void decide(Unit& u) {
        if (u.building() && !u.active) return;
        u.think = time + .22;
        if (u.hold && !u.weapon()) return;
        if (u.k == Truck && (u.order != -2 || dist(u.p, u.goal) < .4f)) harvest(u);
        if (u.weapon()) {
            int target = live(u.order) && units[u.order].side < 2 && units[u.order].side != u.side ? u.order : -1;
            float r = spec[u.k].range;
            if (target >= 0) u.goal = units[target].p;
            if (target < 0 || dist(u.p, units[target].p) > r)
                target = nearest(u.p, r, [&](auto& b) { return b.side < 2 && b.side != u.side && b.k != Ore; });
            u.target = target;
            if (target >= 0) {
                if (time >= u.ready) shoot(u, target);
                if (u.attackMove || u.hold || !u.mobile()) return;
            }
        }
        if (u.hold || !u.mobile() || dist(u.p, u.goal) < .3f) return;
        int c = route(u, u.goal);
        V next = c == tile(u.goal) ? ground(u.goal) : site(c);
        if (u.k == Drone) next.y += 7;
        if ((c == tile(u.p) && c != tile(u.goal)) || (u.k != Drone && !freeCell(c))) {
            u.think = time + 1;
            return;
        }
        float speed = u.k == Drone ? 16 : u.k == Guard ? 4.7f : u.k == Truck ? 8 : 6;
        if (u.k == Drone && dist(next, u.p) > step) next = u.p + (next - u.p).unit() * step;
        u.start = time;
        u.from = u.p;
        u.leg = next;
        u.arrival = time + dist(next, u.p) / speed;
        u.moving = true;
        u.yaw = std::atan2(next.x - u.p.x, next.z - u.p.z);
    }
    void tick(float dt) {
        if (win >= 0) return;
        time += dt;
        sky += dt;
        power(dt);
        for (size_t i = 0; i < shots.size();) {
            auto s = shots[i];
            if (s.impact > time) {
                ++i;
                continue;
            }
            shots[i] = shots.back();
            shots.pop_back();
            effects.push_back({s.to, s.from, visual, .6f, 1, s.side});
            float radius = s.k == Howitzer ? 8.f : 3.8f;
            for (size_t j = 0, n = units.size(); j < n; j++) {
                auto& a = units[j];
                if (!a.alive() || a.side == s.side || a.side > 1 || a.k == Ore) continue;
                float d = (a.pos(time) + up * 1.25f - s.to).len();
                if (d < radius) damage(a.id, s.damage * (1 - .65f * d / radius), s.side);
            }
        }
        if (win >= 0) return;
        if (time >= nextIndustry) {
            nextIndustry = time + 8;
            train(raid % 3 == 0 ? Howitzer : Tank, 1);
            train(Guard, 1);
            if (nearest({}, 500, [](auto& a) { return a.side == 1 && a.k == Truck; }) < 0) train(Truck, 1);
        }
        if (time >= nextRaid) {
            nextRaid = time + 57;
            raid++;
            for (auto& a : units)
                if (a.side == 1 && a.alive() && a.mobile() && a.weapon()) command(a, units[hq[0]].p, hq[0]);
            note("ALERTE / OFFENSIVE ENNEMIE");
        }
        for (size_t i = 0, n = units.size(); i < n; i++) {
            auto& u = units[i];
            if (!u.alive() || u.k >= Ore) continue;
            if (u.building()) {
                if (u.progress < 1) {
                    u.progress = sat(1 - float(u.finish - time) / 6);
                    continue;
                }
                if (!u.active) {
                    if (!u.queue.empty()) u.finish += dt;
                    continue;
                }
                if (!u.queue.empty() && u.finish <= time) {
                    for (int d : {-width, 1, width, -1, width + 1, -width - 1}) {
                        int c = tile(u.p) + d;
                        if (c < 0 || c >= area || std::abs(c % width - tile(u.p) % width) > 1 || !freeCell(c)) continue;
                        int id = spawn(u.queue.front(), u.side, center(c));
                        u.queue.pop_front();
                        if (dist(u.goal, u.p) > 1) command(units[id], u.goal);
                        if (!u.queue.empty()) u.finish = time + spec[u.queue.front()].cost * .045 + 1;
                        break;
                    }
                }
            }
            if (u.moving) {
                u.p = u.pos(time);
                if (time < u.arrival) continue;
                u.moving = false;
                u.travel += dist(u.from, u.p);
                u.think = time;
            }
            if ((u.mobile() || u.weapon()) && u.think <= time) decide(u);
        }
    }
};
}
